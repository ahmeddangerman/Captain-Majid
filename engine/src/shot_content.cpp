#include "captain/shot_content.hpp"
#include "captain/classic_fixture_content.hpp"
#include <algorithm>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

namespace captain {
namespace {
class Reader {
public:
    explicit Reader(std::istream& source) : input(source) {}
    std::uint8_t byte() {
        const auto value = input.get();
        if (value == std::char_traits<char>::eof())
            throw std::invalid_argument("Truncated shot content pack");
        return static_cast<std::uint8_t>(value);
    }
    template<std::size_t N> void bytes(std::array<std::uint8_t, N>& values) {
        for (auto& value : values) value = byte();
    }
    std::uint16_t word() {
        const auto low = byte();
        return static_cast<std::uint16_t>(unsigned(low) | (unsigned(byte()) << 8));
    }
    std::size_t count(std::size_t minimum, std::size_t maximum) {
        const auto low = byte();
        const auto value = unsigned(low) | (unsigned(byte()) << 8);
        if (value < minimum || value > maximum)
            throw std::invalid_argument("Shot content section count outside supported bounds");
        return value;
    }
    std::vector<std::uint8_t> vector(std::size_t minimum, std::size_t maximum) {
        std::vector<std::uint8_t> values(count(minimum, maximum));
        for (auto& value : values) value = byte();
        return values;
    }
    std::vector<FieldDefenseMove> moves() {
        const auto size = byte();
        if (size > 64) throw std::invalid_argument("Too many moves in shot content");
        std::vector<FieldDefenseMove> values;
        values.reserve(size);
        for (unsigned i = 0; i < size; ++i)
            values.push_back({byte(), byte(), byte(), byte()});
        return values;
    }
    void end() {
        if (input.peek() != std::char_traits<char>::eof())
            throw std::invalid_argument("Trailing data in shot content pack");
        if (input.bad()) throw std::invalid_argument("Unable to read shot content pack");
    }
private:
    std::istream& input;
};
void field_content(Reader& reader, FieldDefenseContent& content) {
    for (auto& selectors : content.skill_selectors) reader.bytes(selectors);
    for (auto& moves : content.moves) moves = reader.moves();
    reader.bytes(content.strength_curve);
}
void read_extended_shot_content(Reader& reader,std::istream& input,std::uint8_t version,ShotContent& content) {
    if(version>='x') {
        auto& initial=content.initial_area_actions.emplace();
        reader.bytes(initial.attack_groups);reader.bytes(initial.empty_elapsed);
        validate_initial_area_action_content(initial);
        if(!content.field_encounter_flow ||
            !std::equal(content.field_comparison.attack_groups.begin(),content.field_comparison.attack_groups.end(),initial.attack_groups.begin()) ||
            !std::equal(content.field_encounter_flow->empty_elapsed.begin(),content.field_encounter_flow->empty_elapsed.end(),initial.empty_elapsed.begin()))
            throw std::invalid_argument("Initial-area tables disagree with their existing owning prefixes");
    }
    if(version>='y') {
        if(!content.direct_keeper_challenge)
            throw std::invalid_argument("Direct-keeper flow requires its existing comparison thresholds");
        if(version>'z') {
            std::string flow_bytes(15,'\0');
            for(auto& ch:flow_bytes)ch=static_cast<char>(reader.byte());
            std::istringstream flow_stream(flow_bytes,std::ios::binary);
            content.direct_keeper_flow=read_classic_direct_keeper_flow_content(flow_stream,
                content.direct_keeper_challenge->shot_comparisons[0].thresholds,true);
        } else {
            content.direct_keeper_flow=read_classic_direct_keeper_flow_content(input,
                content.direct_keeper_challenge->shot_comparisons[0].thresholds,version>='z');
        }
    }
    if(version>='{') {
        auto& script=content.direct_keeper_shot_script.emplace();
        for(auto& row:script) {
            reader.bytes(row);
            if(row[4]!=0)
                throw std::invalid_argument("Direct script12 table row must terminate with threshold 0");
        }
    }
    if(version>='|') {
        if(!content.ai_pass_defense || !content.ai_goal_area_choice || !content.home_area_defense_profile_rows ||
           !content.restart_formations)
            throw std::invalid_argument("All-stage generic AI extension requires base pass/goal/home-area/restart tables");
        constexpr std::size_t kExtraTypes=83; // Valid bank28 player table types 121..203 ($9662..$9E4E).
        for(std::size_t i=0;i<kExtraTypes;++i) {
            const auto row=reader.byte();
            if(row>=content.ai_pass_defense->rows.size())
                throw std::invalid_argument("Extended pass-defense AI profile row out of bounds");
            content.ai_pass_defense->profile_rows.push_back(row);
        }
        for(std::size_t i=0;i<kExtraTypes;++i) {
            const auto row=reader.byte();
            if(row>=content.ai_goal_area_choice->rows.size())
                throw std::invalid_argument("Extended goal-area AI profile row out of bounds");
            content.ai_goal_area_choice->profile_rows.push_back(row);
        }
        for(std::size_t i=0;i<kExtraTypes;++i) {
            const auto row=reader.byte();
            if(row>=content.ai_pass_defense->rows.size())
                throw std::invalid_argument("Extended home-area defense AI profile row out of bounds");
            content.home_area_defense_profile_rows->push_back(row);
        }
        // Extended corner formations 8..9 (26:$9FF0 + 2*8..9, 26:$A100..$A101) for teams with TEAM+6 bit 0 set.
        std::array<std::array<std::uint8_t,22>,2> ext_cells{};
        for(auto& row:ext_cells) {
            reader.bytes(row);
            if(row[0]!=255 || row[11]!=255)
                throw std::invalid_argument("Extended corner formation must preserve keeper slots");
            for(auto cell:row)
                if(cell>=240 && cell!=255)
                    throw std::invalid_argument("Invalid extended corner formation cell");
        }
        std::array<std::uint8_t,2> ext_takers{};
        reader.bytes(ext_takers);
        for(auto cell:ext_takers)
            if(cell>=240)
                throw std::invalid_argument("Invalid extended corner taker cell");
        content.restart_formations->extended_corner_cells=ext_cells;
        content.restart_formations->extended_corner_taker_cells=ext_takers;
    }
}
void apply_selected_classic_fixture(std::unique_ptr<ShotContent>& content_ptr,std::uint8_t stage) {
    content_ptr=std::make_unique<ShotContent>(select_classic_fixture_content(*content_ptr,stage));
}
void read_shot_content_o_to_q(Reader& reader,std::uint8_t version,ShotContent& content) {
    if(version>='O') {
        auto race=std::make_shared<ClearanceRaceContent>();
        for(auto& pair:race->speeds)for(auto& speed:pair)speed=reader.word();
        content.pass_race=std::move(race);
    }
    if(version>='P') {
        auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=reader.byte();
        if(keeper->team_id<3 || keeper->team_id>36 || content.goalkeepers.team_types.empty())throw std::invalid_argument("Keeper AI needs an explicit supported team");
        for(auto& row:keeper->profile_rows)reader.bytes(row);
        for(auto& row:keeper->rows)reader.bytes(row);
        for(auto& row:keeper->special_options)reader.bytes(row);
        content.ai_keeper_choice=std::move(keeper);
    }
    if(version>='Q') {
        auto kickoff=std::make_shared<RuntimeKickoffContent>();reader.bytes(kickoff->formation.on_ball);reader.bytes(kickoff->formation.off_ball);reader.bytes(kickoff->receivers);
        for(auto cell:kickoff->formation.on_ball)if(cell>=240)throw std::invalid_argument("Invalid kickoff formation cell");
        for(auto cell:kickoff->formation.off_ball)if(cell>=240)throw std::invalid_argument("Invalid kickoff formation cell");
        for(auto id:kickoff->receivers)if(id<1 || id>10)throw std::invalid_argument("Invalid kickoff receiver");
        content.kickoff=std::move(kickoff);
    }
    if(version>='R') {
        auto& ai=*content.ai_field_choice;ai.empty_action2_options=std::array<std::uint8_t,118>{};reader.bytes(*ai.empty_action2_options);
        for(auto value:*ai.empty_action2_options)if(value>1)throw std::invalid_argument("Invalid field AI action2-option gate");
    }
    if(version>='S') {
        auto& ai=*content.ai_field_choice;ai.no_variant_zero_shot_options=std::array<std::uint8_t,118>{};reader.bytes(*ai.no_variant_zero_shot_options);
        for(auto value:*ai.no_variant_zero_shot_options)if(value>1)throw std::invalid_argument("Invalid field AI shot-option gate");
    }
    if(version>='T') {
        auto& menu=*content.action_menu;menu.keeper_directions=std::array<std::uint8_t,4>{};menu.keeper_icons=std::array<std::uint8_t,2>{};
        reader.bytes(*menu.keeper_directions);reader.bytes(*menu.keeper_icons);
        for(auto value:*menu.keeper_directions)if(value>2 && value!=255)throw std::invalid_argument("Invalid home goalkeeper menu action");
    }
    if(version>='U') {
        content.ai_pass_defense=AiPassDefenseContent{};auto& ai=*content.ai_pass_defense;
        for(auto& pair:ai.cells)reader.bytes(pair);ai.profile_rows=reader.vector(117,117);
        ai.rows.resize(reader.count(1,64));for(auto& row:ai.rows)reader.bytes(row);
        for(auto row:ai.profile_rows)if(row>=ai.rows.size())throw std::invalid_argument("Invalid pass-defense AI profile row");
    }
    if(version>='V') {
        auto& ai=*content.ai_pass_defense;
        ai.tackle_options.resize(reader.count(118,118));for(auto& rule:ai.tackle_options){const auto present=reader.byte();
            if(present>1)throw std::invalid_argument("Invalid pass-defense special-option flag");
            if(present){AiPassDefenseSpecial option{};option.subtype=reader.byte();const auto conditional=reader.byte(),teammate=reader.byte();
                if(option.subtype>127 || conditional>1)throw std::invalid_argument("Invalid pass-defense special option");
                if(conditional)option.teammate_type=teammate;rule=option;}
        }
    }
    if(version>='W') {
        FieldComparisonSelection choice{};choice.table_index=5;choice.range=reader.byte();choice.offset=reader.byte();
        const auto eligible=reader.byte();if(!choice.range || eligible>1)throw std::invalid_argument("Invalid ordinary pass defender comparison");
        choice.eligible=eligible!=0;reader.bytes(choice.thresholds);classify_score(0,choice.thresholds);
        content.ordinary_pass_defender_comparison=choice;
    }
    if(version>='X') {
        auto& rules=content.ai_pass_defense->block_options;
        rules.resize(reader.count(118,118));
        for(auto& rule:rules) {
            const auto present=reader.byte();if(present>1)throw std::invalid_argument("Invalid pass-defense block-option flag");
            if(present) {AiPassDefenseSpecial option{};option.subtype=reader.byte();const auto conditional=reader.byte(),teammate=reader.byte();
                if(option.subtype>127 || conditional>1)throw std::invalid_argument("Invalid pass-defense block option");
                if(conditional)option.teammate_type=teammate;rule=option;}
        }
        FieldComparisonSelection choice{};choice.table_index=4;choice.range=reader.byte();choice.offset=reader.byte();
        const auto eligible=reader.byte();if(!choice.range || eligible>1)throw std::invalid_argument("Invalid ordinary pass block comparison");
        choice.eligible=eligible!=0;reader.bytes(choice.thresholds);classify_score(0,choice.thresholds);
        content.ordinary_pass_block_comparison=choice;
    }
    if(version>='Y') {
        content.first_match_lineup=std::array<std::uint8_t,11>{};reader.bytes(*content.first_match_lineup);
        for(auto type:*content.first_match_lineup)if(!type || type>=35)throw std::invalid_argument("Invalid first-match lineup type");
    }
    if(version>='Z') {
        auto& ai=*content.ai_pass_defense;
        for(unsigned i=0;i<3;++i){const auto row=reader.byte();if(row>=ai.rows.size())throw std::invalid_argument("Invalid generic pass-defense profile row");ai.profile_rows.push_back(row);}
    }
    if(version>='a') {
        FieldComparisonSelection choice{};choice.table_index=6;choice.range=reader.byte();choice.offset=reader.byte();
        const auto eligible=reader.byte();if(!choice.range || eligible>1)throw std::invalid_argument("Invalid ordinary pass action2 comparison");
        choice.eligible=eligible!=0;reader.bytes(choice.thresholds);classify_score(0,choice.thresholds);
        content.ordinary_pass_intercept_comparison=choice;
    }
    if(version>='b') {
        content.ai_goal_area_choice=AiGoalAreaChoiceContent{};auto& ai=*content.ai_goal_area_choice;
        ai.profile_rows.resize(121);for(auto& value:ai.profile_rows)value=reader.byte();
        ai.rows.resize(reader.count(1,64));for(auto& row:ai.rows)reader.bytes(row);
        for(auto row:ai.profile_rows)if(row>=ai.rows.size())throw std::invalid_argument("Invalid goal-area AI profile row");
    }
    if(version>='c') {
        FieldComparisonSelection choice{};choice.table_index=10;choice.range=reader.byte();choice.offset=reader.byte();
        const auto eligible=reader.byte();if(!choice.range || eligible>1)throw std::invalid_argument("Invalid area shot goalkeeper comparison");
        choice.eligible=eligible!=0;reader.bytes(choice.thresholds);classify_score(0,choice.thresholds);
        content.area_shot_keeper_comparison=choice;
    }
    if(version>='d') {
        std::array<FieldComparisonSelection,2> choices{};
        for(unsigned i=0;i<choices.size();++i){auto& choice=choices[i];choice.table_index=static_cast<std::uint8_t>(8+i);choice.range=reader.byte();choice.offset=reader.byte();const auto eligible=reader.byte();if(!choice.range || eligible>1)throw std::invalid_argument("Invalid area shot field comparison");choice.eligible=eligible!=0;reader.bytes(choice.thresholds);classify_score(0,choice.thresholds);}
        content.area_shot_field_comparisons=choices;
    }
    if(version>='e') {
        RestartFormationContent formations{};
        for(auto& cells:formations.cells){reader.bytes(cells);if(cells[0]!=255 || cells[11]!=255)throw std::invalid_argument("Invalid restart keeper cells");for(auto cell:cells)if(cell>=240 && cell!=255)throw std::invalid_argument("Invalid restart formation cell");}
        reader.bytes(formations.taker_cells);for(auto cell:formations.taker_cells)if(cell>=240)throw std::invalid_argument("Invalid restart taker cell");
        content.restart_formations=formations;
    }
    if(version>='f') {
        auto& menu=*content.area_defense_menu;
        menu.home_keeper_directions=std::array<std::uint8_t,4>{};reader.bytes(*menu.home_keeper_directions);
        for(auto action:*menu.home_keeper_directions)if(action!=255 && action>6)throw std::invalid_argument("Invalid goalkeeper defensive direction");
        menu.home_keeper_icons=std::array<std::uint8_t,7>{};reader.bytes(*menu.home_keeper_icons);
    }
    if(version>='g') {
        PassFlightComparisonContent comparison{};
        comparison.range=reader.byte();comparison.offset=reader.byte();comparison.eligibility=reader.byte();reader.bytes(comparison.thresholds);
        if(!comparison.range)throw std::invalid_argument("Invalid one-two flight comparison range");
        classify_score(0,comparison.thresholds);content.one_two_flight_comparison=comparison;
    }
    if(version>='h') {
        DirectKeeperChallengeContent direct{};
        reader.bytes(direct.moves.skill_selectors);
        for(auto selector:direct.moves.skill_selectors)if(selector<23 || selector>30)throw std::invalid_argument("Invalid direct goalkeeper skill selector");
        for(auto& move:direct.moves.ordinary_moves)move={reader.byte(),reader.byte(),reader.byte(),reader.byte()};
        for(unsigned i=0;i<direct.shot_comparisons.size();++i){
            auto& choice=direct.shot_comparisons[i];choice.table_index=static_cast<std::uint8_t>(i);choice.range=reader.byte();choice.offset=reader.byte();
            const auto eligible=reader.byte();if(!choice.range || eligible>1)throw std::invalid_argument("Invalid direct goalkeeper comparison");choice.eligible=eligible!=0;
        }
        std::array<std::uint8_t,4> thresholds{};reader.bytes(thresholds);classify_score(0,thresholds);
        for(auto& choice:direct.shot_comparisons)choice.thresholds=thresholds;
        content.direct_keeper_challenge=direct;
    }
    if(version>='i') {
        content.area_attack5=FieldDefenseContent{};auto& attack=*content.area_attack5;
        reader.bytes(attack.skill_selectors[0]);attack.moves[0]=reader.moves();
        if(attack.moves[0].size()!=1)throw std::invalid_argument("Unsupported area attack5 move count");
        for(auto skill:attack.skill_selectors[0])if(skill!=255 && (skill<1 || skill>30))throw std::invalid_argument("Unsupported area attack5 selector");
        attack.strength_curve=content.attack.strength_curve;
    }
    if(version>='j') {
        content.goal_kick_formation=std::array<std::uint8_t,22>{};reader.bytes(*content.goal_kick_formation);
        const auto& cells=*content.goal_kick_formation;
        if(cells[0]!=255 || cells[11]!=255)throw std::invalid_argument("Invalid goalkeeper restart keeper cells");
        for(auto cell:cells)if(cell>=240 && cell!=255)throw std::invalid_argument("Invalid goalkeeper restart formation cell");
    }
    if(version>='k') content.approach->inner_distance_next=reader.byte();
    if(version>='l') {
        content.goal_area_keeper_cells.emplace();
        reader.bytes(*content.goal_area_keeper_cells);
        for(auto cell:*content.goal_area_keeper_cells)
            if(cell>=240)throw std::invalid_argument("Invalid goal-area keeper cell");
    }
    if(version>='m') {
        auto& comparison = content.field_encounter_comparison.emplace();
        for(auto& pair : comparison.variation) reader.bytes(pair);
        reader.bytes(comparison.eligibility);
        for(auto& thresholds : comparison.thresholds) reader.bytes(thresholds);
        for(std::uint8_t attack = 0; attack < 4; ++attack) {
            for(std::uint8_t defense = 0; defense < 3; ++defense)
                select_field_encounter_comparison(attack, defense, comparison);
            const auto unused = 4u * attack + 3u;
            if(comparison.variation[unused] != std::array<std::uint8_t,2>{0,0} || comparison.eligibility[unused])
                throw std::invalid_argument("Unreachable ordinary field defense content");
        }
        auto& flow = content.field_encounter_flow.emplace();
        reader.bytes(flow.attack_scripts); reader.bytes(flow.empty_elapsed);
        auto& options = content.field_encounter_one_two_options.emplace();
        reader.bytes(options);
        for(auto empty : options)
            if(empty > 1) throw std::invalid_argument("Invalid ordinary one-two option fact");
    }
    if(version>='n') {
        auto& restart=content.boundary_restart.emplace();
        reader.bytes(restart.throw_in_takers);
        for(auto& row:restart.taker_navigation)reader.bytes(row);
        restart.corner_team_flags=reader.byte();
        restart.corner_action_row=reader.byte();
        restart.corner_recipient_row=reader.byte();
        reader.bytes(restart.corner_action_choices);
        validate_boundary_restart_content(restart);
        if(!content.ai_area_choice || restart.corner_recipient_row>=content.ai_area_choice->recipient_rows.size())
            throw std::invalid_argument("Missing owning corner recipient row");
    }
    if(version>='o') {
        std::array<std::uint8_t,5> lengths{};
        reader.bytes(lengths);
        auto& regions=content.boundary_foul_regions.emplace();
        for(unsigned index=0;index<lengths.size();++index) {
            if(lengths[index]>240)throw std::invalid_argument("Oversized foul region list");
            auto& cells=regions.cells[index];cells.reserve(lengths[index]);
            for(unsigned count=0;count<lengths[index];++count)cells.push_back(reader.byte());
        }
        validate_boundary_foul_regions_content(regions);
    }
    if(version>='p') {
        auto& foul=content.goal_foul.emplace();
        for(auto& row:foul.opponent_thresholds)reader.bytes(row);
        for(auto& row:foul.attack_skill_selectors)reader.bytes(row);
        for(auto& move:foul.attack_moves)
            move={reader.byte(),reader.byte(),reader.byte(),reader.byte()};
        reader.bytes(foul.keeper_skill_selectors);
        for(auto& move:foul.keeper_moves)
            move={reader.byte(),reader.byte(),reader.byte(),reader.byte()};
        reader.bytes(foul.comparison_variation);
        validate_goal_foul_content(foul);
    }
    if(version>='q') {
        auto& wall=content.boundary_foul_wall.emplace();
        reader.bytes(wall.comparison_variation);reader.bytes(wall.thresholds);
        validate_boundary_foul_wall_content(wall);
        content.goal_foul_menu=GoalFoulMenuContent{reader.byte(),reader.byte()};
    }
}
void read_shot_content_r_to_w(Reader& reader,std::istream& input,std::uint8_t version,std::unique_ptr<ShotContent>& content_ptr) {
    auto& content=*content_ptr;
    if(version>='r') {
        auto special=std::make_unique<SpecialMoveContent>();
        read_special_move_content(input, *special);
        const auto binds=[](std::uint8_t subtype,const std::vector<FieldDefenseMove>& moves) {
            if(subtype>=moves.size())
                throw std::invalid_argument("Special move subtype has no owning move record");
        };
        for(const auto& type:special->types) {
            if(type.first_slot_kind==SpecialMoveFirstSlotKind::keeper_scalar)
                binds(type.keeper_subtype,content.keeper.moves[special->dispatch.scalar_keeper_action]);
            for(unsigned action=0;action<special->dispatch.attack_slots.size();++action)
                for(const auto& rule:type.slots[special->dispatch.attack_slots[action]])
                    binds(rule.subtype,content.attack.moves[action]);
            for(unsigned action=0;action<special->dispatch.field_defense_slots.size();++action)
                for(const auto& rule:type.slots[special->dispatch.field_defense_slots[action]])
                    binds(rule.subtype,content.defense.moves[action]);
        }
        for(const auto eligible:special->home_keeper.eligible)
            if(eligible)binds(special->home_keeper.raw_subtype,content.keeper.moves[special->home_keeper.action]);
        content.special_moves=std::shared_ptr<const SpecialMoveContent>(std::move(special));
    }
    if(version>='s') {
        if(!content.ai_pass_defense)throw std::invalid_argument("Home area profile rows require their shared candidate rows");
        content.home_area_defense_profile_rows=std::vector<std::uint8_t>(120,0);
        for(auto& value:*content.home_area_defense_profile_rows)value=reader.byte();
        for(const auto row:*content.home_area_defense_profile_rows)
            if(row>=content.ai_pass_defense->rows.size())
                throw std::invalid_argument("Home area profile references a missing candidate row");
    }
    if(version>='t') {
        content.capture_clearance=CaptureClearanceContent{};
        for(auto& destination:content.capture_clearance->destinations)reader.bytes(destination);
        content.capture_clearance->distance_adjustment=reader.byte();
        for(unsigned row=0;row<8;++row)for(const unsigned x_sign:{0u,128u})for(const unsigned y_sign:{0u,128u}) {
            FieldPhaseState field{};field.random_first=static_cast<std::uint8_t>(row);
            field.ball_x=static_cast<std::uint8_t>(x_sign);field.ball_y=static_cast<std::uint8_t>(y_sign);
            apply_capture_clearance_placement(field,*content.capture_clearance);
        }
    }
    if(version>='u') {
        content.stunned_keeper_thresholds=std::array<std::uint8_t,2>{};
        reader.bytes(*content.stunned_keeper_thresholds);
        if((*content.stunned_keeper_thresholds)[1])
            throw std::invalid_argument("Stunned keeper thresholds must terminate at zero");
    }
    if(version>='v')content.classic_progression=std::make_shared<const ClassicProgressionContent>(
        read_classic_progression_content(input));
    if(version>='w') {
        content.classic_fixtures=std::make_shared<const ClassicFixtureCatalog>(read_classic_fixture_catalog(input));
        content.classic_result_routes=std::make_shared<const ClassicOriginalResultRoutes>(read_classic_original_result_routes(input));
        content.classic_fixture_restarts=std::make_shared<const ClassicFixtureRestartRows>(read_classic_fixture_restart_rows(input));
        if(!content.ai_keeper_choice || content.ai_keeper_choice->team_id<3)
            throw std::invalid_argument("Fixture catalog needs the selected base team");
        apply_selected_classic_fixture(content_ptr,static_cast<std::uint8_t>(content.ai_keeper_choice->team_id-3u));
    }
}
void read_shot_content_base_to_n(Reader& reader, std::uint8_t version, ShotContent& content) {
    reader.bytes(content.source_payload_sha256);
    PlayerProfileMappings mappings{};
    reader.bytes(mappings.ordinary);
    mappings.alternate = reader.vector(0, 221);
    reader.bytes(mappings.generic_slot_offsets);
    mappings.team_types = reader.vector(0, 256);
    static_cast<PlayerProfileMappings&>(content.field_players) = mappings;
    static_cast<PlayerProfileMappings&>(content.goalkeepers) = mappings;
    content.field_players.skills.resize(reader.count(1, 256));
    for (auto& skills : content.field_players.skills) reader.bytes(skills);
    content.goalkeepers.skills.resize(reader.count(1, 256));
    for (auto& skills : content.goalkeepers.skills) reader.bytes(skills);
    field_content(reader, content.attack);
    field_content(reader, content.defense);
    reader.bytes(content.keeper.skill_selectors);
    for (auto& moves : content.keeper.moves) moves = reader.moves();
    reader.bytes(content.keeper.strength_curve);
    reader.bytes(content.field_comparison.attack_groups);
    reader.bytes(content.field_comparison.defense_groups);
    content.field_comparison.eligibility = reader.vector(1, 256);
    content.field_comparison.variation.resize(reader.count(1, 128));
    for (auto& pair : content.field_comparison.variation) reader.bytes(pair);
    reader.bytes(content.field_comparison.thresholds);
    content.keeper_range = reader.byte();
    content.keeper_offset = reader.byte();
    reader.bytes(content.keeper_thresholds);
    reader.bytes(content.punch_intervals);
    if (version >= '2') {
        content.approach = ShotApproachContent{};
        reader.bytes(content.approach->outer_distance);
        reader.bytes(content.approach->inner_distance);
    }
    if (version >= '3') {
        content.flight = FlightContactContent{};
        reader.bytes(content.flight->defense_actions);
        reader.bytes(content.flight->eligibility);
        for (auto& pair : content.flight->variation) reader.bytes(pair);
        for (auto& row : content.flight->thresholds) reader.bytes(row);
    }
    if (version >= '4') {
        content.movement = FieldPhaseContent{};
        auto& movement = *content.movement;
        for (auto& threshold : movement.geometry.direction_thresholds) threshold = reader.word();
        reader.bytes(movement.geometry.axis_signs);
        const auto profile_entry = [&reader]() {
            return MovementProfileEntry{reader.byte(), reader.byte(), reader.byte()};
        };
        for (auto& entry : movement.profiles.ordinary) entry = profile_entry();
        movement.profiles.alternate.resize(reader.count(0, 221));
        for (auto& entry : movement.profiles.alternate) entry = profile_entry();
        movement.profiles.speeds.resize(reader.count(1, 256));
        for (auto& row : movement.profiles.speeds)
            for (auto& speed : row) speed = reader.word();
        reader.bytes(movement.targets.region_mirror);
        for (auto& formation : movement.targets.on_ball) reader.bytes(formation);
        for (auto& formation : movement.targets.off_ball) reader.bytes(formation);
    }
    if (version >= '5') {
        content.contact = ContactPreludeContent{};
        reader.bytes(content.contact->field_elapsed);
        reader.bytes(content.contact->keeper_elapsed);
        reader.bytes(content.contact->defender_status);
    }
    if (version >= '6') {
        content.experience = ExperienceContent{};
        reader.bytes(content.experience->campaign_offsets);
        reader.bytes(content.experience->player_mappings);
        reader.bytes(content.experience->reward_factors);
        for (auto& base : content.experience->stage_bases) base = reader.word();
    }
    if (version >= '7') {
        content.control_movement = ControlMovementContent{};
        for (auto& speed : content.control_movement->carrier_speeds) speed = reader.word();
    }
    if (version >= '8') {
        content.world_step = WorldStepContent{};
        for (auto& speed : content.world_step->chase_speeds) speed = reader.word();
        for (auto& maximum : content.world_step->stamina_curve) maximum = reader.word();
    }
    if (version >= '9') {
        content.action_menu = ActionMenuContent{};
        for (auto& row : content.action_menu->directions) reader.bytes(row);
        reader.bytes(content.action_menu->icons);
        reader.bytes(content.action_menu->titles);
        reader.bytes(content.action_menu->backgrounds);
    }
    if(version>='A') {
        content.area_defense_menu=AreaDefenseMenuContent{};
        reader.bytes(content.area_defense_menu->titles);
        for(auto& row:content.area_defense_menu->directions) {
            reader.bytes(row);
            for(auto action:row)if(action>6 && action!=255)
                throw std::invalid_argument("Unsupported defensive menu action");
        }
    }
    if(version>='B') {
        content.area_defense_menu->field_icons=std::array<std::uint8_t,7>{};
        reader.bytes(*content.area_defense_menu->field_icons);
    }
    if(version>='C') {
        content.area_defense_menu->special_options=AreaDefenseSpecialOptions{};
        auto& rules=content.area_defense_menu->special_options->field_action2;
        rules.resize(reader.count(1,256));
        for(auto& rule:rules) {
            const auto present=reader.byte();
            if(present>1)throw std::invalid_argument("Invalid defensive special-option presence");
            if(present) {
                const auto subtype=reader.byte(),conditional=reader.byte(),required=reader.byte();
                if(subtype>127 || conditional>1 || (!conditional && required))
                    throw std::invalid_argument("Invalid defensive special-option rule");
                rule=AreaDefenseSpecialOption{subtype,conditional ? std::optional<std::uint8_t>{required} : std::nullopt};
            }
        }
    }
    if(version>='D') {
        content.area_defense_menu->special_cursor=std::array<std::uint8_t,2>{};
        reader.bytes(*content.area_defense_menu->special_cursor);
    }
    if(version>='E')content.area_defense_menu->special_cursor_y_base=reader.byte();
    if(version>='F')content.area_defense_menu->action2_special_icon=reader.byte();
    if(version>='G') {
        content.ai_area_choice=AiAreaChoiceContent{};auto& ai=*content.ai_area_choice;
        ai.profile_rows=reader.vector(1,221);
        for(auto& cell:ai.cells){reader.bytes(cell);if(cell[1]>32)throw std::invalid_argument("Invalid AI cell category");}
        ai.rows.resize(reader.count(1,64));
        for(auto& row:ai.rows)reader.bytes(row);
        for(auto row:ai.profile_rows)if(row>=ai.rows.size())throw std::invalid_argument("Invalid AI profile row");
    }
    if(version>='H') {
        auto& ai=*content.ai_area_choice;
        ai.recipient_profile_rows=reader.vector(1,221);
        ai.recipient_rows.resize(reader.count(1,64));
        for(auto& row:ai.recipient_rows) {
            reader.bytes(row);
            for(auto entry:row)if((entry>>2)!=15 && ((entry>>2)<2 || (entry>>2)>11))
                throw std::invalid_argument("Unsupported AI recipient target");
        }
        for(auto row:ai.recipient_profile_rows)if(row>=ai.recipient_rows.size())throw std::invalid_argument("Missing AI recipient row");
    }
    if(version>='I') {
        content.area_attack6=FieldDefenseContent{};auto& attack=*content.area_attack6;
        reader.bytes(attack.skill_selectors[0]);attack.moves[0]=reader.moves();
        if(attack.moves[0].size()!=2)throw std::invalid_argument("Unsupported area attack6 move count");
        for(auto skill:attack.skill_selectors[0])if(skill!=255 && (skill<1 || skill>30))throw std::invalid_argument("Unsupported area attack6 selector");
        attack.strength_curve=content.attack.strength_curve;
    }
    if(version>='J') {
        content.area_comparison=AreaComparisonContent{};auto& area=*content.area_comparison;
        reader.bytes(area.attack_groups);reader.bytes(area.defense_groups);
        for(auto& pair:area.variation)reader.bytes(pair);
        reader.bytes(area.thresholds);
        for(std::uint8_t attack:std::array<std::uint8_t,3>{1,4,6})for(std::uint8_t defense:std::array<std::uint8_t,2>{2,4})
            select_area_comparison(attack,defense,area,content.field_comparison.eligibility);
    }
    if(version>='K') {content.area_prefix_elapsed=std::array<std::uint8_t,7>{};reader.bytes(*content.area_prefix_elapsed);}
    if(version>='L') {
        content.ai_field_choice=AiFieldChoiceContent{};auto& ai=*content.ai_field_choice;
        reader.bytes(ai.profile_rows);
        reader.bytes(ai.recipient_profile_rows);
        for(auto& cell:ai.low_x_categories)reader.bytes(cell);
        ai.rows.resize(reader.count(1,64));
        for(auto& row:ai.rows)reader.bytes(row);
    }
    if(version>='M') {
        auto& ai=*content.ai_field_choice;ai.empty_pass_options=std::array<std::uint8_t,118>{};
        reader.bytes(*ai.empty_pass_options);
        for(auto value:*ai.empty_pass_options)if(value>1)throw std::invalid_argument("Invalid field AI pass-option gate");
    }
    if(version>='N') {
        content.pass_flight_comparison=PassFlightComparisonContent{};auto& pass=*content.pass_flight_comparison;
        pass.range=reader.byte();pass.offset=reader.byte();pass.eligibility=reader.byte();reader.bytes(pass.thresholds);
        if(!pass.range)throw std::invalid_argument("Invalid pass-flight comparison range");
        classify_score(0,pass.thresholds);
    }
}
}

ShotContent load_shot_content(std::istream& input) {
    Reader reader(input);
    const std::string magic = "CMJSHOT";
    for (const auto expected : magic)
        if (reader.byte() != static_cast<std::uint8_t>(expected))
            throw std::invalid_argument("Unsupported shot content pack format/version");
    const auto version = reader.byte();
    if ((version<'1' || version>'9') && (version<'A' || version>'Z') && (version<'a' || version>'z') && version!='{' && version!='|')
        throw std::invalid_argument("Unsupported shot content pack format/version");
    auto content_ptr = std::make_unique<ShotContent>();
    read_shot_content_base_to_n(reader, version, *content_ptr);
    read_shot_content_o_to_q(reader, version, *content_ptr);
    read_shot_content_r_to_w(reader, input, version, content_ptr);
    read_extended_shot_content(reader, input, version, *content_ptr);
    reader.end();
    return std::move(*content_ptr);
}
}
