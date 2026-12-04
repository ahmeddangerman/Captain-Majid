#include "captain/classic_fixture_content.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
ClassicFixtureRestartRows read_classic_fixture_restart_rows(std::istream& input) {
    const auto byte=[&]() {
        const auto value=input.get();
        if(value==std::char_traits<char>::eof())throw std::invalid_argument("Truncated fixture restart rows");
        return static_cast<std::uint8_t>(value);
    };
    ClassicFixtureRestartRows rows{};
    for(auto& row:rows.action_rows)for(auto& value:row)value=byte();
    for(auto& row:rows.recipient_rows)for(auto& value:row)value=byte();
    return rows;
}
ShotContent select_classic_fixture_content(const ShotContent& data,std::uint8_t stage) {
    if(!data.classic_fixtures || !data.ai_keeper_choice || !data.boundary_restart ||
        !data.ai_field_choice || !data.ai_area_choice || !data.classic_fixture_restarts)
        throw std::invalid_argument("Fixture selection requires all selected profile/AI/restart providers");
    const auto& record=select_classic_fixture_record(*data.classic_fixtures,stage);
    for(const auto& offsets:{data.field_players.generic_slot_offsets,data.goalkeepers.generic_slot_offsets})
        for(const auto offset:offsets)if(offset>=record.size())
            throw std::invalid_argument("Fixture generic profile offset leaves its selected record");
    const auto& restart=*data.classic_fixture_restarts;
    if(record[7]>=restart.action_rows.size() || record[8]>=restart.recipient_rows.size())
        throw std::invalid_argument("Fixture corner metadata has no exported global row");
    for(std::size_t row=0;row<std::min(data.ai_area_choice->recipient_rows.size(),restart.recipient_rows.size());++row)
        if(data.ai_area_choice->recipient_rows[row]!=restart.recipient_rows[row])
            throw std::invalid_argument("Fixture recipient pool contradicts an existing global row");
    auto selected=data;selected.field_players.team_types=record;selected.goalkeepers.team_types=record;
    auto keeper=std::make_shared<AiKeeperContent>(*data.ai_keeper_choice);
    keeper->team_id=static_cast<std::uint8_t>(stage+3u);selected.ai_keeper_choice=std::move(keeper);
    auto& corner=*selected.boundary_restart;
    corner.corner_team_flags=record[6];corner.corner_action_row=record[7];corner.corner_recipient_row=record[8];
    // Profile-bounded fieldAI vectors can omit rows selected by TEAM+7/+8.
    // Use the full corner pools, never the previous fixture's four choices.
    corner.corner_action_choices=restart.action_rows[record[7]];
    selected.ai_area_choice->recipient_rows.resize(std::max(selected.ai_area_choice->recipient_rows.size(),restart.recipient_rows.size()));
    std::copy(restart.recipient_rows.begin(),restart.recipient_rows.end(),selected.ai_area_choice->recipient_rows.begin());
    validate_boundary_restart_content(corner);selected.selected_classic_stage=stage;return selected;
}
}
