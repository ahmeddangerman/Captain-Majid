#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_original_roster_progression.hpp"
#include "captain/shot_content.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
[[noreturn]] void invalid(const char* message) {throw std::invalid_argument(message);}
void selected_stage(const ClassicFixtureRosterState& state,const ShotContent& content) {
    validate_experience_state(state.experience);
    if(!content.selected_classic_stage || *content.selected_classic_stage!=state.experience.opponent_stage)
        invalid("Fixture roster needs content selected for its actual stage");
}
std::uint8_t target_campaign(const ClassicFixtureRosterState& state,const ShotContent& content) {
    if(!content.classic_progression)invalid("Fixture roster has no original campaign metadata");
    const auto campaign=content.classic_progression->campaign_by_stage[state.experience.opponent_stage];
    if(campaign>=3)invalid("Selected fixture campaign leaves the original0..2 domain");
    return campaign;
}
void established_campaign(const ClassicFixtureRosterState& state,const ShotContent& content) {
    if(state.experience.campaign!=target_campaign(state,content))
        invalid("Fixture operation requires the already established new campaign");
}
void restore_player(FieldPlayerState& player,bool keeper,const ShotContent& content,
    std::optional<std::uint8_t> observed44d) {
    if(player.type<1 || player.type>=35)invalid("Fixture stamina needs a named home type1..34");
    std::uint8_t base;
    if(keeper) {
        const auto profile=content.goalkeepers.ordinary[player.type];
        if(profile>=content.goalkeepers.skills.size())invalid("Missing home keeper stamina profile");
        base=content.goalkeepers.skills[profile][0];
    } else {
        const auto profile=content.field_players.ordinary[player.type];
        if(profile>=content.field_players.skills.size())invalid("Missing home or reserve field stamina profile");
        base=content.field_players.skills[profile][0];
    }
    const auto index=static_cast<std::uint8_t>(unsigned(base)+player.level);
    player.stamina=content.world_step->stamina_curve[std::min<unsigned>(index,95u)];
    // CE08 really runs before this guard, even when DB62 then stores word0.
    if(player.type==32) {
        if(!observed44d)invalid("Consumed raw32 stamina needs the actual44D byte");
        if(*observed44d!=0)player.stamina=0;
    }
}
}
ClassicFixtureRosterState setup_classic_original_fixture_roster(
    const ClassicFixtureRosterState& state,const ShotContent& content,std::optional<std::uint8_t> actual_highestE4) {
    selected_stage(state,content);
    if(!content.classic_fixtures)invalid("Fixture roster has no explicit catalog");
    const auto stage=state.experience.opponent_stage;
    const auto& record=select_classic_fixture_record(*content.classic_fixtures,stage);
    const auto campaign=target_campaign(state,content);
    if(!actual_highestE4)invalid("A855 fixture setup requires its actual retainedE4 byte");
    const bool resets=*actual_highestE4<stage && (stage==6 || stage==12 || stage==16);
    if(resets && stage>=16 && !state.reserves)
        invalid("Reserve type stores require their existing level/stamina records");
    ClassicFixtureHomeTypes previous{};previous.formation=state.field.teams[0].formation;
    for(unsigned id=0;id<=10;++id)previous.main_types[id]=state.field.roster[id].type;
    if(state.reserves)for(unsigned i=0;i<10;++i)previous.reserve_types[i]=state.reserves->at(i).type;
    const auto home=setup_classic_fixture_home_types(previous,stage,actual_highestE4,*content.classic_fixtures);
    auto out=state;
    for(unsigned id=0;id<=10;++id)out.field.roster[id].type=home.main_types[id];
    out.field.teams[0].formation=home.formation;
    if(out.reserves)for(unsigned i=0;i<10;++i)out.reserves->at(i).type=home.reserve_types[i];
    out.experience.campaign=campaign;
    for(unsigned id=11;id<22;++id) {
        out.field.roster[id].type=0;
        out.field.roster[id].stamina=static_cast<std::uint16_t>(out.field.roster[id].stamina&0xff00u);
    }
    for(std::size_t i=9;i+1<record.size();i+=2)out.field.roster[unsigned(record[i])+10u].type=record[i+1];
    out.field.teams[1].formation=static_cast<std::uint8_t>(record[0]&15u);
    out.field.teams[1].defense_tactic=static_cast<std::uint8_t>(record[0]>>4u);
    if(out.game_mode!=5)out.game_mode=out.field.roster[11].type==38?std::uint8_t{2}:std::uint8_t{0};
    return out;
}
ClassicFixtureRosterState apply_classic_original_fixture_levels(
    const ClassicFixtureRosterState& state,const ShotContent& content) {
    selected_stage(state,content);established_campaign(state,content);
    if(!content.experience)invalid("Fixture level assignment requires the original XP mappings");
    const bool reserves=state.experience.opponent_stage>=16;
    if(reserves && !state.reserves)invalid("Fixture level assignment needs all ten reserve records");
    ClassicOriginalLevelPlayers players{};
    for(unsigned id=0;id<=10;++id)players[id]={state.field.roster[id].type,state.field.roster[id].level};
    if(state.reserves)for(unsigned i=0;i<10;++i)players[i+11]={state.reserves->at(i).type,state.reserves->at(i).level};
    auto assigned=apply_classic_original_roster_levels(players,state.experience,*content.experience,
        content.classic_progression->levels,std::nullopt);
    auto out=state;
    for(unsigned id=0;id<=10;++id)out.field.roster[id].level=assigned.players[id].level;
    if(reserves)for(unsigned i=0;i<10;++i)out.reserves->at(i).level=assigned.players[i+11].level;
    out.changed_types=std::move(assigned.changed_types);return out;
}
ClassicFixtureRosterState restore_classic_original_fixture_stamina(
    const ClassicFixtureRosterState& state,const ShotContent& content,std::optional<std::uint8_t> observed44d) {
    selected_stage(state,content);established_campaign(state,content);
    if(!content.world_step)invalid("Fixture stamina restoration has no CE08 curve");
    if(state.experience.campaign==2 && !state.reserves)
        invalid("Campaign2 stamina restoration needs all ten captured reserve records");
    auto out=state;
    if(state.experience.campaign==2)for(unsigned i=10;i>0;--i)restore_player(out.reserves->at(i-1),false,content,observed44d);
    for(unsigned id=11;id>0;--id)restore_player(out.field.roster[id-1],id==1,content,observed44d);
    return out;
}
}
