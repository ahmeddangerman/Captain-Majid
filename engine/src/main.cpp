#include "captain/action_strength.hpp"
#include "captain/session.hpp"
#include "research_protocol.hpp"

#include <charconv>
#include <iostream>
#include <sstream>
#include <string>

namespace {
bool number(const std::string& token, std::uint32_t& value) {
    if (token.empty()) return false;
    // from_chars rejects signs/overflow; require consumption of the entire token.
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size();
}

int research_batch(const std::string& command) {
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto output = captain::research::evaluate(command, line);
        if (!output) {
            std::cerr << "Invalid research parameters for " << command
                      << "; see the research interface links in README.md\n";
            return 2;
        }
        std::cout << *output << '\n';
    }
    return std::cin.bad() ? 1 : 0;
}

int strength_batch() {
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::uint32_t power = 0, loss = 0;
        std::string p, l, extra;
        if (!(input >> p >> l) || (input >> extra) || !number(p, power) ||
            !number(l, loss) || power > 65535 || loss > 255) {
            std::cerr << "Expected power 0..65535 and loss 0..255\n";
            return 2;
        }
        std::cout << captain::reduce_action_strength(
            static_cast<std::uint16_t>(power), static_cast<std::uint8_t>(loss)) << '\n';
    }
    return std::cin.bad() ? 1 : 0;
}

int replica() {
    captain::Session session;
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::string command, participant, sequence, extra;
        input >> command;
        if (command == "defender" || command == "skill" || command == "action" || command == "keeper" ||
            command == "energy" || command == "story" || command == "keeperstate" ||
            command == "random" || command == "outcome" || command == "defenderoutcome" ||
            command == "ballrecovery" || command == "defenderselection" || command == "defenderprep" ||
            command == "fieldaxis" || command == "playermove" || command == "clockstep") {
            std::string fields;
            std::getline(input, fields);
            const auto output = captain::research::evaluate(command, fields);
            std::cout << (output ? *output : "error malformed") << std::endl;
            continue;
        }
        if (command == "quit" && !(input >> extra)) return 0;
        if (command == "state" && !(input >> extra)) {
            std::cout << session.snapshot() << std::endl;
            continue;
        }
        std::uint32_t id = 0, serial = 0;
        if (command != "contact" || !(input >> participant >> sequence) ||
            (input >> extra) || !number(participant, id) || !number(sequence, serial)) {
            std::cout << "error malformed" << std::endl;
            continue;
        }
        const auto result = session.apply_contact(id, serial);
        if (result != captain::ContactReply::accepted) std::cout << "rejected ";
        std::cout << captain::reply_name(result) << std::endl;
    }
    return std::cin.bad() ? 1 : 0;
}
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--strength-batch") return strength_batch();
    if (argc == 2 && std::string(argv[1]) == "--replica") return replica();
    if (argc == 2 && std::string(argv[1]) == "--defender-batch") return research_batch("defender");
    if (argc == 2 && std::string(argv[1]) == "--skill-index-batch") return research_batch("skill");
    if (argc == 2 && std::string(argv[1]) == "--action-power-batch") return research_batch("action");
    if (argc == 2 && std::string(argv[1]) == "--keeper-batch") return research_batch("keeper");
    if (argc == 2 && std::string(argv[1]) == "--energy-batch") return research_batch("energy");
    if (argc == 2 && std::string(argv[1]) == "--keeper-story-batch") return research_batch("story");
    if (argc == 2 && std::string(argv[1]) == "--keeper-state-batch") return research_batch("keeperstate");
    if (argc == 2 && std::string(argv[1]) == "--random-step-batch") return research_batch("random");
    if (argc == 2 && std::string(argv[1]) == "--outcome-batch") return research_batch("outcome");
    if (argc == 2 && std::string(argv[1]) == "--defender-outcome-batch") return research_batch("defenderoutcome");
    if (argc == 2 && std::string(argv[1]) == "--field-interruption-batch") return research_batch("fieldinterruption");
    if (argc == 2 && std::string(argv[1]) == "--rebound-boundary-batch") return research_batch("reboundboundary");
    if (argc == 2 && std::string(argv[1]) == "--sub-eligibility-batch") return research_batch("subeligibility");
    if (argc == 2 && std::string(argv[1]) == "--period-dispatch-batch") return research_batch("perioddispatch");
    if (argc == 2 && std::string(argv[1]) == "--penalty-round-batch") return research_batch("penaltyround");
    if (argc == 2 && std::string(argv[1]) == "--penalty-order-batch") return research_batch("penaltyorder");
    if (argc == 2 && std::string(argv[1]) == "--special-menu-batch") return research_batch("specialmenu");
    if (argc == 2 && std::string(argv[1]) == "--contact-prelude-batch") return research_batch("contactprelude");
    if (argc == 2 && std::string(argv[1]) == "--restart-formation-batch") return research_batch("restartformation");
    if (argc == 2 && std::string(argv[1]) == "--keeper-recovery-batch") return research_batch("keeperrecovery");
    if (argc == 2 && std::string(argv[1]) == "--misugi-fatigue-batch") return research_batch("misugifatigue");
    if (argc == 3 && std::string(argv[1]) == "--fixture-select-batch") {
        return captain::research::run_foul_and_clock_pack_batch("fixtureselect", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--period-stamina-batch") {
        return captain::research::run_foul_and_clock_pack_batch("periodstamina", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--xp-curve-batch") {
        return captain::research::run_foul_and_clock_pack_batch("xpcurve", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--roster-levels-batch") {
        return captain::research::run_foul_and_clock_pack_batch("rosterlevels", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--postmatch-batch") {
        return captain::research::run_foul_and_clock_pack_batch("postmatch", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--special-encounter-batch") {
        return captain::research::run_foul_and_clock_pack_batch("specialencounter", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--shot-chain-batch") {
        return captain::research::run_foul_and_clock_pack_batch("shotchain", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--boundary-edges-batch") {
        return captain::research::run_foul_and_clock_pack_batch("boundaryedges", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--tactics-subs-batch") {
        return captain::research::run_foul_and_clock_pack_batch("tacticssubs", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--aerial-loose-batch") {
        return captain::research::run_foul_and_clock_pack_batch("aerialloose", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--direct-keeper-batch") {
        return captain::research::run_foul_and_clock_pack_batch("directkeeper", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--stage-pursuit-batch") {
        return captain::research::run_foul_and_clock_pack_batch("stagepursuit", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--wall-block-batch") {
        return captain::research::run_foul_and_clock_pack_batch("wallblock", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--added-time-batch") {
        return captain::research::run_foul_and_clock_pack_batch("addedtime", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--xp-stats-batch") {
        return captain::research::run_foul_and_clock_pack_batch("xpstats", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--keeper-crit-batch") {
        return captain::research::run_foul_and_clock_pack_batch("keepercrit", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--energy-fatigue-batch") {
        return captain::research::run_foul_and_clock_pack_batch("energyfatigue", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--restart-placement-batch") {
        return captain::research::run_foul_and_clock_pack_batch("restartplacement", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--rebound-physics-batch") {
        return captain::research::run_foul_and_clock_pack_batch("reboundphysics", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--ai-counter-batch") {
        return captain::research::run_foul_and_clock_pack_batch("aicounter", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--outlet-clearance-batch") {
        return captain::research::run_foul_and_clock_pack_batch("outletclearance", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--onetwo-intercept-batch") {
        return captain::research::run_foul_and_clock_pack_batch("onetwointercept", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--halftime-tactics-batch") {
        return captain::research::run_foul_and_clock_pack_batch("halftimetactics", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--special-duel-matrix-batch") {
        return captain::research::run_foul_and_clock_pack_batch("specialduelmatrix", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--password-edges-batch") {
        return captain::research::run_foul_and_clock_pack_batch("passwordedges", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--late-whistle-batch") {
        return captain::research::run_foul_and_clock_pack_batch("latewhistle", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--ai-movement-stats-batch") {
        return captain::research::run_foul_and_clock_pack_batch("aimovementstats", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--keeper-combo-batch") {
        return captain::research::run_foul_and_clock_pack_batch("keepercombo", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--aerial-wall-captain-batch") {
        return captain::research::run_foul_and_clock_pack_batch("aerialwallcaptain", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--et-subs-restart-batch") {
        return captain::research::run_foul_and_clock_pack_batch("etsubsrestart", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--pk-shootout-batch") {
        return captain::research::run_foul_and_clock_pack_batch("pkshootout", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--oob-replay-batch") {
        return captain::research::run_foul_and_clock_pack_batch("oobreplay", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--campaign-full-loop-batch") {
        return captain::research::run_foul_and_clock_pack_batch("campaignfullloop", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--special-matchups-keeper-batch") {
        return captain::research::run_foul_and_clock_pack_batch("specialmatchupskeeper", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--special-shot-chains-batch") {
        return captain::research::run_foul_and_clock_pack_batch("specialshotchains", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--ai-defender-branching-batch") {
        return captain::research::run_foul_and_clock_pack_batch("aidefenderbranching", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--late-boss-subs-batch") {
        return captain::research::run_foul_and_clock_pack_batch("latebosssubs", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--password-xp-batch") {
        return captain::research::run_foul_and_clock_pack_batch("passwordxp", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--replay-checkpoint-batch") {
        return captain::research::run_foul_and_clock_pack_batch("replaycheckpoint", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--foul-region-batch") {
        return captain::research::run_foul_and_clock_pack_batch("foulregion", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--foul-wall-batch") {
        return captain::research::run_foul_and_clock_pack_batch("foulwall", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--goal-foul-batch") {
        return captain::research::run_foul_and_clock_pack_batch("goalfoul", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--prepared-keeper-batch") {
        return captain::research::run_foul_and_clock_pack_batch("preparedkeeper", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--stunned-keeper-batch") {
        return captain::research::run_foul_and_clock_pack_batch("stunnedkeeper", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--capture-clearance-batch") {
        return captain::research::run_foul_and_clock_pack_batch("captureclearance", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--story-prelude-batch") {
        return captain::research::run_foul_and_clock_pack_batch("storyprelude", argv[2]);
    }
    if (argc == 3 && std::string(argv[1]) == "--special-selection-batch") {
        return captain::research::run_special_selection_batch(argv[2]);
    }
    if (argc == 2 && std::string(argv[1]) == "--ball-recovery-batch") return research_batch("ballrecovery");
    if (argc == 2 && std::string(argv[1]) == "--defender-selection-batch") return research_batch("defenderselection");
    if (argc == 2 && std::string(argv[1]) == "--field-defender-preparation-batch") return research_batch("defenderprep");
    if (argc == 2 && std::string(argv[1]) == "--field-axis-batch") return research_batch("fieldaxis");
    if (argc == 2 && std::string(argv[1]) == "--player-movement-batch") return research_batch("playermove");
    if (argc == 2 && std::string(argv[1]) == "--match-clock-batch") return research_batch("clockstep");
    std::cerr << "Usage: captain-prototype --replica | --strength-batch | --defender-batch | "
                 "--skill-index-batch | --action-power-batch | --keeper-batch | --energy-batch | "
                 "--keeper-story-batch | --keeper-state-batch | --random-step-batch | --outcome-batch | "
                 "--defender-outcome-batch | --ball-recovery-batch | --defender-selection-batch | "
                 "--field-defender-preparation-batch | --field-axis-batch | --player-movement-batch | --match-clock-batch\n";
    return 2;
}
