#include "captain/classic_roster_setup.hpp"
#include "captain/classic_special_moves.hpp"
#include "captain/shot_content.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/phase_session_io.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include <string>

namespace {
unsigned value() {
    unsigned v;
    if (!(std::cin >> v)) throw std::invalid_argument("Truncated original comparison input");
    return v;
}
void project(const captain::PhaseSessionState& s) {
    const auto& f = s.current.field;
    std::cout << s.current.clock.remaining << ' ' << unsigned(s.current.clock.extra_time) << ' '
              << unsigned(s.current.clock.ball_mode) << ' ' << unsigned(f.side) << ' ' << unsigned(f.ball_owner)
              << ' ' << unsigned(f.ball_x) << ' ' << unsigned(f.ball_y) << ' ' << unsigned(f.ball_cell)
              << ' ' << unsigned(f.elapsed) << ' ' << unsigned(f.selected_defenders) << ' ' << unsigned(f.movement_region)
              << ' ' << unsigned(s.score->left_goals) << ' ' << unsigned(s.score->right_goals) << ' ' << unsigned(s.score->kickoff)
              << ' ' << unsigned(s.experience->campaign) << ' ' << unsigned(s.experience->opponent_stage);
    for (const auto& t : f.teams) std::cout << ' ' << unsigned(t.formation) << ' ' << unsigned(t.defense_tactic);
    for (const auto& p : f.roster) std::cout << ' ' << unsigned(p.type) << ' ' << unsigned(p.level) << ' ' << p.stamina;
    for (const auto& m : f.motion) std::cout << ' ' << m.x << ' ' << m.y << ' ' << unsigned(m.target_cell) << ' ' << unsigned(m.status);
    for (unsigned i=0; i<2; ++i) {
        const auto& k=f.keepers[i];
        std::cout << ' ' << unsigned(k.timer) << ' ' << unsigned(k.penalty_duration) << ' ' << unsigned(k.penalty)
                  << ' ' << unsigned(k.stun) << ' ' << (s.kickoff_formation ? unsigned(s.kickoff_formation->keeper_y[i]) : 0u);
    }
    std::cout << '\n';
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("Expected private content pack");
        std::ifstream source(argv[1], std::ios::binary);
        const auto content = captain::load_shot_content(source);
        if (!content.world_step) throw std::invalid_argument("Missing world step content");
        std::string mode;
        while (std::cin >> mode) {
            if (mode == "opening") {
                captain::ClassicMatchFixtureSpec fixture{};
                fixture.campaign=static_cast<std::uint8_t>(value());
                fixture.opponent_stage=static_cast<std::uint8_t>(value());
                fixture.half_clock=static_cast<std::uint16_t>(value());
                fixture.initial_kickoff_side=static_cast<std::uint8_t>(value());
                fixture.home_shape={static_cast<std::uint8_t>(value()),static_cast<std::uint8_t>(value())};
                fixture.away_shape={static_cast<std::uint8_t>(value()),static_cast<std::uint8_t>(value())};
                auto field=content.field_players;
                auto keepers=content.goalkeepers;
                field.team_types.resize(value());
                for (auto& type : field.team_types) type=static_cast<std::uint8_t>(value());
                keepers.team_types=field.team_types;
                for (unsigned i=0; i<22; ++i) {
                    auto& p=i<11 ? fixture.home_lineup[i] : fixture.away_lineup[i-11];
                    p.type=static_cast<std::uint8_t>(value());p.level=static_cast<std::uint8_t>(value());
                }
                const auto s=captain::create_classic_match_session(fixture,field,keepers,*content.world_step);
                std::stringstream saved(std::ios::in|std::ios::out|std::ios::binary);
                captain::write_phase_session(saved,s);
                const auto restored=captain::load_phase_session(saved);
                std::ostringstream again(std::ios::binary);captain::write_phase_session(again,restored);
                if (saved.str()!=again.str()) throw std::runtime_error("Opening snapshot changed on roundtrip");
                project(restored);
                if (!content.kickoff) throw std::invalid_argument("Missing kickoff content");
                project(captain::prepare_session_kickoff_formation(restored,fixture.initial_kickoff_side,content.kickoff->formation,true));
            } else if (mode == "cost") {
                const auto low=value(), high=value(), type=value(), side=value(), action=value(), subtype=value(), defense=value(), stamina=value();
                const captain::FieldDefenseMove move{0,0,static_cast<std::uint8_t>(low),static_cast<std::uint8_t>(high)};
                const auto raw=captain::unpack_move_stamina_cost(move);
                const auto effective=captain::effective_move_stamina_cost(raw,static_cast<std::uint8_t>(type),static_cast<std::uint8_t>(side),static_cast<std::uint8_t>(action),static_cast<std::uint8_t>(subtype),defense!=0);
                std::cout << raw << ' ' << effective << ' ' << captain::is_move_stamina_affordable(static_cast<std::uint16_t>(stamina),raw,static_cast<std::uint8_t>(subtype),defense!=0) << '\n';
            } else if (mode == "catalog") {
                const auto type=value(), action=value(), variant=value(), defense=value(), stamina=value(), count=value();
                const auto actor=value();
                captain::FieldPhaseState field{};field.roster[actor]={static_cast<std::uint8_t>(type),0,static_cast<std::uint16_t>(stamina)};
                captain::SpecialMoveCatalog catalog{};
                for (unsigned i=0; i<count; ++i) catalog.rules.push_back({static_cast<std::uint8_t>(type),static_cast<std::uint8_t>(action),static_cast<std::uint8_t>(value()),static_cast<captain::SpecialMoveBallContext>(value()),{},false});
                const auto& table=defense ? content.defense.moves.at(action) : content.attack.moves.at(action);
                const auto entries=captain::collect_available_moves(field,static_cast<std::uint8_t>(actor),static_cast<std::uint8_t>(action),static_cast<std::uint8_t>(variant),defense!=0,table,catalog);
                std::cout << entries.size();
                for (const auto& e : entries) std::cout << ' ' << unsigned(e.subtype) << ' ' << e.raw_cost << ' ' << e.effective_cost << ' ' << e.affordable;
                std::cout << '\n';
            } else throw std::invalid_argument("Unknown comparison mode");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
