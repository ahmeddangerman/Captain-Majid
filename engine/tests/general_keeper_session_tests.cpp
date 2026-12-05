#include "captain/keeper_session.hpp"
#include "captain/area_shot_continuation.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <memory>

namespace {
using namespace captain;
using namespace opponent_area_shot_tests;

PhaseSessionState entry(std::uint8_t side, bool area) {
    auto state = area ? fixture() : PhaseSessionState{};
    state.phase = FieldSessionPhase::shot_keeper_entry;
    auto& field = state.current.field;
    field.side = side;
    field.ball_owner = static_cast<std::uint8_t>(side + 2);
    field.ball_x = side == 0 ? 204 : 52;
    field.ball_y = 124;
    field.ball_cell = field_cell_at(field.ball_x, field.ball_y);
    field.selected_defenders = 0;
    field.random_first = 64;
    field.random_second = 64;
    field.roster[0] = {1, 0, 60};
    field.roster[11] = {0, 0, 60};
    state.current.clock.remaining = 177;
    state.experience = ExperienceState{};
    state.recovery = RecoveryContext{};
    state.control = ControlContext{};
    state.control->controlled_player = 1;
    state.scheduling = SchedulingContext{};
    state.action = ActionContext{};
    state.action->power = 4;
    state.shot_flight = ShotFlightContext{18, field.ball_cell, 255, false};
    state.ball_trajectory = BallTrajectoryContext{static_cast<std::uint16_t>(field.ball_x * 256 + 13),
        static_cast<std::uint16_t>(field.ball_y * 256 + 53), 76, 18, 0, 0};
    if (area) {
        state.recovery->attack_subtype = 1;
        state.recovery->ball_variant = 1;
        state.action->cursor = 2;
        state.area_defender_cursor = 2;
    }
    return state;
}

ShotContent content() {
    ShotContent data{};
    data.goalkeepers.team_types = {35};
    data.goalkeepers.alternate = {0};
    data.goalkeepers.skills.resize(1);
    data.goalkeepers.skills.front().fill(20);
    data.keeper.skill_selectors = {25, 26, 25, 28};
    data.keeper.strength_curve.fill(30);
    for (auto& moves : data.keeper.moves) moves = {{0, 7, 20, 0}};
    data.keeper.moves[1][0].cost_low = 40;
    data.keeper_range = 128;
    data.keeper_offset = 128;
    data.keeper_thresholds = {192, 128, 32, 0};
    return data;
}

void rejects_special_keeper_moves() {
    const auto data = content();
    const auto ready = prepare_session_keeper_entry(entry(0, false));
    require(resolve_prepared_session_keeper(ready, 2, 0, 3, data).keeper_decision->defense_action == 2,
        "Ordinary AI side0 keeper action 2 was rejected");
    rejects_unchanged(ready, [&] { resolve_prepared_session_keeper(ready, 1, 1, 3, data); });
    rejects_unchanged(ready, [&] { resolve_prepared_session_keeper(ready, 0, 128, 3, data); });
}

void validates_area_shot_keeper_decisions() {
    const auto data = content();
    auto arrived = entry(11, true);
    arrived.phase = FieldSessionPhase::ball_already_arrived;
    const auto pending = enter_session_opponent_area_shot_keeper(arrived);
    const auto ready = prepare_session_keeper_entry(pending);
    require(ready.area_defender_cursor == 2 && ready.current.field.selected_defenders == 1,
        "Keeper entry must preserve the completed area cursor");
    const auto compared = resolve_prepared_session_keeper(ready, 1, 0, 3, data);
    require(compared.phase == FieldSessionPhase::keeper_decided && !compared.area_defender_cursor &&
        compared.action->cursor == 2 && compared.action->menu_route == 4 &&
        compared.keeper_decision->result_code == 2 && compared.keeper_decision->defense_action == 1 &&
        compared.current.field.roster[0].stamina == 20,
        "Completed home punch lost the area prefix or applied the wrong comparison");
    roundtrip(compared);
    rejects_unchanged(compared, [&] { resolve_prepared_session_keeper(compared, 1, 0, 3, data); });
    for (const auto corrupt : std::array<void(*)(PhaseSessionState&), 6>{{
        [](auto& s) { s.area_defender_cursor = 2; },
        [](auto& s) { s.keeper_decision->defense_subtype = 1; },
        [](auto& s) { s.current.field.keepers[0].stun = 1; },
        [](auto& s) { s.area_defense.reset(); },
        [](auto& s) { s.scheduling->selected_ids[0] = 1; },
        [](auto& s) { s.keeper_area.reset(); },
    }}) {
        auto bad = compared;
        corrupt(bad);
        bool rejected = false;
        try { roundtrip(bad); } catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Malformed area-origin keeper decision roundtripped");
    }
}

void verifies_stunned_side(std::uint8_t side, const ShotContent& data) {
    auto pending = entry(side, false);
    pending.area_defender_cursor = 5;
    auto ready = prepare_session_keeper_entry(pending);
    require(ready.area_defender_cursor == 5, "Normal entry reset the cursor before comparison");
    const auto compared = resolve_prepared_session_keeper(ready, 0, 0, 3, data);
    require(!compared.area_defender_cursor, "Normal keeper comparison retained an earlier cursor");
    roundtrip(compared);
    for (const auto roll : {std::uint8_t{15}, std::uint8_t{16}}) {
        auto stunned = pending;
        stunned.current.field.keepers[side == 0 ? 1 : 0].stun = 7;
        stunned.current.field.random_first = roll;
        auto start = prepare_session_keeper_entry(stunned);
        require(start.area_defender_cursor == 5, "Stunned entry reset the cursor before comparison");
        const auto decided = resolve_session_stunned_keeper(start, {16, 0});
        require(decided.phase == FieldSessionPhase::stunned_keeper_decided &&
            decided.keeper_decision->result_code == (roll == 15) && !decided.area_defender_cursor &&
            decided.current.field.roster[side ^ 11u].stamina == 60,
            "Stunned comparison changed stamina or used the wrong threshold/cursor");
        roundtrip(decided);
        auto stale = decided;
        stale.area_defender_cursor = 1;
        bool rejected = false;
        try { roundtrip(stale); } catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Completed stunned decision retained a pre-comparison cursor in its snapshot");
        rejects_unchanged(decided, [&] { resolve_session_stunned_keeper(decided, {16, 0}); });
    }
}

void verifies_stunned_area() {
    auto area = entry(11, true);
    area.current.field.keepers[0].stun = 9;
    const auto ready = prepare_session_keeper_entry(area);
    const auto decided = resolve_session_stunned_keeper(ready, {16, 0});
    require(decided.area_defender_cursor == 0 && decided.action->cursor == 2 &&
        decided.area_sequence_result == 0, "Stunned comparison discarded the completed area prefix");
    roundtrip(decided);
}

void verifies_cursor_lifetime_and_stunned_decisions() {
    auto data = std::make_unique<ShotContent>(content());
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        verifies_stunned_side(side, *data);
    }
    verifies_stunned_area();
}

void resolves_ai_choice_and_preserves_critical_bit() {
    auto data = content();
    auto ai = std::make_shared<AiKeeperContent>();
    ai->team_id = 3;
    ai->rows[0].fill(0x33);
    data.ai_keeper_choice = ai;
    auto source = entry(0, false);
    source.action->menu_route = 1;
    const auto ready = prepare_session_keeper_entry(source);
    auto decided = resolve_session_ai_keeper(ready, data);
    require(decided.keeper_decision->defense_action == 3 &&
        decided.current.field.roster[11].stamina == 60,
        "Ordinary AI action 3 lost its choice or charged away stamina");
    ai->rows[0].fill(0x44);
    rejects_unchanged(ready, [&] { resolve_session_ai_keeper(ready, data); });
    ai->rows[0].fill(0);
    ai->special_options[0][0] = 130;
    rejects_unchanged(ready, [&] { resolve_session_ai_keeper(ready, data); });
    auto home = prepare_session_keeper_entry(entry(11, false));
    home.current.field.random_first = 255;
    home.current.field.random_second = 0;
    decided = resolve_prepared_session_keeper(home, 0, 0, 3, data);
    require(decided.keeper_decision->defense_subtype == 128 &&
        decided.current.field.roster[0].stamina == 40,
        "Human keeper menu context lost its ordinary critical bit or stamina cost");
    roundtrip(decided);
    rejects_unchanged(home, [&] { resolve_prepared_session_keeper(home, 3, 0, 3, data); });
    rejects_unchanged(home, [&] { resolve_session_ai_keeper(home, data); });
}

using Ram = std::array<std::uint8_t, 2048>;

Ram decode_ram(const std::string& hex) {
    if (hex.size() != 4096) throw std::invalid_argument("Expected exactly 2048 original RAM bytes");
    const auto nibble = [](char ch) {
        if (ch >= '0' && ch <= '9') return unsigned(ch - '0');
        if (ch >= 'a' && ch <= 'f') return unsigned(ch - 'a' + 10);
        throw std::invalid_argument("Invalid original RAM hex digit");
    };
    Ram ram{};
    for (unsigned i = 0; i < ram.size(); ++i)
        ram[i] = static_cast<std::uint8_t>(nibble(hex[2 * i]) * 16 + nibble(hex[2 * i + 1]));
    return ram;
}

PhaseSessionState captured_keeper(const Ram& ram, FieldSessionPhase phase, bool area) {
    auto state = captured(ram);
    state.phase = phase;
    auto& field = state.current.field;
    if (field.selected_defenders > 1) throw std::invalid_argument("Expected the keeper prefix");
    for (unsigned i = field.selected_defenders; i < state.scheduling->selected_ids.size(); ++i)
        state.scheduling->selected_ids[i] = 0;
    for (unsigned i = 0; i < field.teams.size(); ++i)
        field.teams[i] = {ram[0x2c + 2 * i], ram[0x2d + 2 * i]};
    state.shot_flight = ShotFlightContext{ram[0x62b], ram[0x638], ram[0x61a], false};
    state.ball_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(word(ram, 0x634)), static_cast<std::uint16_t>(word(ram, 0x636)),
        static_cast<std::uint16_t>(word(ram, 0x639)), static_cast<std::uint16_t>(word(ram, 0x63b)),
        ram[0x62c], ram[0x61b]};
    if (!area) {
        state.area_defense.reset();
        state.keeper_area.reset();
        state.area_ai_target.reset();
    }
    return state;
}

int run_original_driver(const char* pack_path) {
    std::ifstream pack(pack_path, std::ios::binary);
    const auto data = load_shot_content(pack);
    std::string mode, hex;
    unsigned phase, area, choice, subtype, team;
    unsigned count = 0;
    while (std::cin >> mode >> phase >> area >> choice >> subtype >> team >> hex) {
        ++count;
        try {
            if (phase < 52 || phase > 54 || area > 1 || choice > 255 || subtype > 255 || team > 255)
                throw std::invalid_argument("Invalid captured keeper input");
            const auto ram = decode_ram(hex);
            const auto source = captured_keeper(ram, static_cast<FieldSessionPhase>(phase), area != 0);
            roundtrip(source);
            auto state = source;
            if (mode == "entry") state = prepare_session_keeper_entry(source);
            else if (mode == "stun") state = resolve_session_stunned_keeper(source, {16, 0});
            else if (mode == "choice") {
                state = resolve_prepared_session_keeper(source, static_cast<std::uint8_t>(choice),
                    static_cast<std::uint8_t>(subtype), static_cast<std::uint8_t>(team), data);
            } else if (mode == "ai") state = resolve_session_ai_keeper(source, data);
            else if (mode == "ai-unsupported") {
                rejects_unchanged(source, [&] { resolve_session_ai_keeper(source, data); });
            } else throw std::invalid_argument("Unknown keeper operation");
            roundtrip(state);
            const auto emit = [](auto value) { std::cout << +value << ' '; };
            emit(state.current.field.selected_defenders);
            for (auto id : state.scheduling->selected_ids) emit(id);
            emit(state.action->cursor);
            const auto decision = state.keeper_decision.value_or(KeeperDecisionContext{});
            emit(decision.result_code);
            emit(decision.defense_action);
            emit(decision.defense_subtype);
            emit(decision.effect);
            projection(state, -1);
        } catch (const std::exception& e) {
            std::cerr << "Keeper row " << count << " (" << mode << "): " << e.what() << '\n';
            return 1;
        }
    }
    return std::cin.eof() ? 0 : 2;
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 2) return run_original_driver(argv[1]);
        if (argc != 1) throw std::invalid_argument("Usage: general-keeper-session-tests [PACK]");
        rejects_special_keeper_moves();
        validates_area_shot_keeper_decisions();
        verifies_cursor_lifetime_and_stunned_decisions();
        resolves_ai_choice_and_preserves_critical_bit();
        std::cout << "General keeper session checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
