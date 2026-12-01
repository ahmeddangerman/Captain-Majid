#include "captain/control_travel.hpp"
#include "captain/shot_content.hpp"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    using captain::advance_control_travel;
    try {
        if (argc == 3 && std::string(argv[1]) == "--speed-batch") {
            std::ifstream stream(argv[2], std::ios::binary);
            const auto content = captain::load_shot_content(stream);
            if (!content.movement || !content.control_movement) return 2;
            unsigned id, type, flags, alternate, level, side;
            while (std::cin >> id >> type >> flags >> alternate >> level >> side) {
                if (id > 21 || type > 255 || flags > 255 || alternate > 255 ||
                    level > 255 || side > 255) return 2;
                const captain::FieldPlayerRecord player{
                    static_cast<std::uint8_t>(id), static_cast<std::uint8_t>(type),
                    static_cast<std::uint8_t>(flags), static_cast<std::uint8_t>(alternate),
                    static_cast<std::uint8_t>(level)};
                std::cout << captain::load_control_travel_speed(
                    player, static_cast<std::uint8_t>(side), content.field_players,
                    *content.movement, *content.control_movement) << '\n';
            }
            return std::cin.eof() ? 0 : 2;
        }
        if (argc == 3 && std::string(argv[1]) == "--profile-batch") {
            std::ifstream stream(argv[2], std::ios::binary);
            const auto content = captain::load_shot_content(stream);
            if (!content.movement || !content.control_movement) return 2;
            unsigned id, type, low, high, level, side, held, facing, travel;
            while (std::cin >> id >> type >> low >> high >> level >> side >> held >> facing >> travel) {
                if (id > 21 || type > 255 || low > 255 || high > 255 || level > 255 ||
                    side > 255 || held > 255 || facing > 255 || travel > 65535) return 2;
                captain::PhaseSessionState state{};
                state.phase = captain::FieldSessionPhase::control_ready;
                state.experience = captain::ExperienceState{};
                state.recovery = captain::RecoveryContext{};
                state.control = captain::ControlContext{};
                state.current.field.side = static_cast<std::uint8_t>(side);
                state.current.field.ball_owner = static_cast<std::uint8_t>(id);
                state.current.field.ball_x = 124; state.current.field.ball_y = 124;
                state.current.field.roster[id].type = static_cast<std::uint8_t>(type);
                state.current.field.roster[id].stamina = static_cast<std::uint16_t>(low | (high << 8));
                state.current.field.roster[id].level = static_cast<std::uint8_t>(level);
                state.control->controlled_player = 1;
                state.control->facing = static_cast<std::uint8_t>(facing);
                state.control->travel_accumulator = static_cast<std::uint16_t>(travel);
                const auto result = captain::advance_profiled_session_control_travel(
                    state, static_cast<std::uint8_t>(held), content.field_players,
                    *content.movement, *content.control_movement);
                std::cout << (result.loaded_speed ? int(*result.loaded_speed) : -1) << ' '
                          << result.state.control->travel_accumulator << '\n';
            }
            return std::cin.eof() ? 0 : 2;
        }
        if (argc == 2 && std::string(argv[1]) == "--batch") {
            unsigned travel, speed, side, held, facing;
            while (std::cin >> travel >> speed >> side >> held >> facing) {
                if (travel > 65535 || speed > 65535 || side > 255 || held > 255 || facing > 255) return 2;
                std::cout << advance_control_travel(travel, speed, side, held, facing) << '\n';
            }
            return std::cin.eof() ? 0 : 2;
        }
        if (advance_control_travel(100, 928, 0, 0, 64) != 100) return 1;
        if (advance_control_travel(100, 928, 0, 1, 64) != 332) return 1;
        if (advance_control_travel(100, 928, 0, 2, 0) != 65403) return 1;
        if (advance_control_travel(65500, 928, 11, 0, 64) != 196) return 1;
        captain::PlayerProfileMappings mappings{};
        captain::FieldPhaseContent movement{};
        captain::ControlMovementContent control{};
        mappings.ordinary[2] = 1;
        movement.profiles.ordinary[2] = {3, 0, 0};
        movement.profiles.speeds.resize(5);
        control.carrier_speeds[3] = 928;
        for (const auto id : {0, 11}) for (const auto side : {0, 11}) {
            const captain::FieldPlayerRecord keeper{static_cast<std::uint8_t>(id), 2, 144, 1, 0};
            if (captain::load_control_travel_speed(keeper, static_cast<std::uint8_t>(side),
                    mappings, movement, control) != 928) return 1;
        }
        captain::PhaseSessionState keeper_session{};
        keeper_session.phase = captain::FieldSessionPhase::control_ready;
        keeper_session.experience = captain::ExperienceState{};
        keeper_session.recovery = captain::RecoveryContext{};
        keeper_session.control = captain::ControlContext{};
        keeper_session.current.field.side = 0;
        keeper_session.current.field.ball_owner = 0;
        keeper_session.current.field.ball_x = 124; keeper_session.current.field.ball_y = 124;
        keeper_session.current.field.roster[0].type = 2;
        keeper_session.current.field.roster[0].stamina = 0x0190;
        keeper_session.control->controlled_player = 1;
        keeper_session.control->facing = 64;
        keeper_session.control->travel_accumulator = 100;
        const auto keeper_step = captain::advance_profiled_session_control_travel(
            keeper_session, 1, mappings, movement, control);
        if (!keeper_step.loaded_speed || *keeper_step.loaded_speed != 928 ||
            keeper_step.state.control->travel_accumulator != 332) return 1;
        const auto idle_keeper = captain::advance_profiled_session_control_travel(
            keeper_session, 0, mappings, movement, control);
        if (idle_keeper.loaded_speed || idle_keeper.state.control->travel_accumulator != 100) return 1;
        mappings.alternate = {0, 1};
        movement.profiles.alternate.resize(2);
        movement.profiles.alternate[1] = {4, 0, 0};
        control.carrier_speeds[4] = 1200;
        const captain::FieldPlayerRecord alternate_keeper{0, 35, 128, 36, 0};
        if (captain::load_control_travel_speed(alternate_keeper, 0, mappings, movement, control) != 1200) return 1;
        bool keeper_rejected_by_field_rule = false;
        try { (void)captain::load_movement_profile(alternate_keeper, 0, mappings, movement.profiles); }
        catch (const std::invalid_argument&) { keeper_rejected_by_field_rule = true; }
        if (!keeper_rejected_by_field_rule) return 1;
        bool invalid_side_rejected = false;
        try { (void)captain::load_control_travel_speed(alternate_keeper, 1, mappings, movement, control); }
        catch (const std::invalid_argument&) { invalid_side_rejected = true; }
        if (!invalid_side_rejected) return 1;
        bool rejected = false;
        try { advance_control_travel(0, 0, 1, 0, 0); }
        catch (const std::invalid_argument&) { rejected = true; }
        return rejected ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
