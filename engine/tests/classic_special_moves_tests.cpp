#include "captain/classic_special_moves.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

using namespace captain;

namespace {
void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}
} // namespace

int main() {
    try {
        // 1. 10-bit stamina cost unpacking & Jun Misugi (type 32) +50% rule + special-shot exemption
        const FieldDefenseMove ordinary_shot{1, 0, 80, 0};          // cost = 80
        const FieldDefenseMove drive_shot{5, 12, 200, 0};           // cost = 200
        const FieldDefenseMove twin_shot{8, 18, 44, 1 | 0xFC};      // cost = 44 + 256 = 300 (high flags ignored)
        const FieldDefenseMove hyper_overhead{9, 24, 144, 1};       // cost = 400
        require(unpack_move_stamina_cost(twin_shot) == 300, "10-bit cost unpack mismatch");

        // Misugi pays +50% on ordinary shot (subtype 0 -> 120) and subtype 2 (-> 300),
        // but is exempt on home special shot subtype >= 3 (stays 400)!
        require(effective_move_stamina_cost(80, 32, 0, 0, 0, false) == 120, "Misugi subtype 0 scaling");
        require(effective_move_stamina_cost(200, 32, 0, 0, 2, false) == 300, "Misugi subtype 2 scaling");
        require(effective_move_stamina_cost(400, 32, 0, 0, 3, false) == 400, "Misugi subtype >= 3 home shot exemption");
        require(effective_move_stamina_cost(200, 32, 0, 2, 3, true) == 300, "Misugi defense still pays +50%");
        require(effective_move_stamina_cost(80, 32, 0, 0, 128, false) == 80, "energy exemption compares the original encoded subtype byte");

        // Ordinary defense (subtype 0) remains selectable at 0 stamina; special defense does not.
        require(is_move_stamina_affordable(0, 100, 0, true), "ordinary defense must stay selectable at 0 stamina");
        require(!is_move_stamina_affordable(0, 100, 1, true), "special defense must reject at 0 stamina");
        require(!is_move_stamina_affordable(79, 80, 0, false), "ordinary attack must reject below cost");
        require(is_move_stamina_affordable(80, 80, 0, false), "exact stamina must be affordable");
        require(!is_move_stamina_affordable(0, 80, 64, true), "encoded defense subtype64 is not ordinary subtype0");

        // $D717/$D746 inspect the table cost, before $8FFB applies the
        // Misugi debit surcharge. Confirming an ordinary pass/dribble also
        // remains possible below the cost; ordinary shots do not.
        FieldPhaseState misugi{};
        misugi.roster[3] = {32, 0, 80};
        const std::vector<FieldDefenseMove> ordinary_moves{ordinary_shot};
        const auto misugi_shot = collect_available_moves(misugi, 3, 0, 0, false, ordinary_moves, {});
        require(misugi_shot[0].effective_cost == 120 && misugi_shot[0].affordable,
                "chooser checks raw cost before Misugi energy debit");
        misugi.roster[3].stamina = 0;
        const auto tired_pass = collect_available_moves(misugi, 3, 1, 0, false, ordinary_moves, {});
        require(tired_pass[0].affordable, "ordinary pass remains selectable below cost");

        // 2. Teammate-combo & ball-context filtering
        FieldPhaseState field{};
        field.roster[9] = {10, 0, 250}; // Actor: Tsubasa (type 10), stamina 250
        field.roster[8] = {11, 0, 300}; // Teammate: Misaki (type 11), unstunned

        const std::vector<FieldDefenseMove> shot_moves{
            ordinary_shot,   // subtype 0 (80)
            drive_shot,      // subtype 1 (200, ground only)
            twin_shot,       // subtype 2 (300, ground + Misaki type 11 -> unaffordable at 250!)
            hyper_overhead   // subtype 3 (400, high ball only)
        };
        const SpecialMoveCatalog catalog{{
            {10, 0, 1, SpecialMoveBallContext::ground_only, std::nullopt, false},
            {10, 0, 2, SpecialMoveBallContext::ground_only, std::uint8_t{11}, true},
            {10, 0, 3, SpecialMoveBallContext::high_ball_only, std::nullopt, false}
        }};

        // Ground ball (variant 0) with Misaki active -> subtypes 0, 1 (affordable), 2 (unaffordable); subtype 3 excluded
        auto ground_Chooser = open_special_move_chooser(field, 9, 0, 0, false, shot_moves, catalog);
        require(ground_Chooser.entries.size() == 3, "expected 3 ground options");
        require(ground_Chooser.entries[0].subtype == 0 && ground_Chooser.entries[0].affordable, "ordinary entry");
        require(ground_Chooser.entries[1].subtype == 1 && ground_Chooser.entries[1].affordable, "drive shot affordable");
        require(ground_Chooser.entries[2].subtype == 2 && !ground_Chooser.entries[2].affordable, "twin shot unaffordable at 250");

        // Stun Misaki -> Twin Shot disappears because require_unstunned_teammate == true
        field.motion[field_motion_index(8)].status = 5;
        const auto stunned_moves = collect_available_moves(field, 9, 0, 0, false, shot_moves, catalog);
        require(stunned_moves.size() == 2 && stunned_moves[1].subtype == 1, "stunned combo teammate should exclude twin shot");

        // 3. Multi-row chooser polling (Down, Down, clamped Down, A on unaffordable -> insufficient_stamina, Up + A -> confirmed, B -> canceled)
        auto s1 = poll_special_move_chooser(ground_Chooser, 4u); // Down -> index 1
        require(s1.outcome == SpecialChooserOutcome::polling && s1.state.cursor == 1, "down to 1");
        auto s2 = poll_special_move_chooser(s1.state, 4u);       // Down -> index 2
        auto s3 = poll_special_move_chooser(s2.state, 4u);       // Clamped at 2
        require(s3.state.cursor == 2, "cursor must clamp at bottom");

        auto fail_confirm = poll_special_move_chooser(s3.state, 128u); // Confirm unaffordable Twin Shot
        require(fail_confirm.outcome == SpecialChooserOutcome::insufficient_stamina &&
                fail_confirm.selected && fail_confirm.selected->subtype == 2,
                "unaffordable confirm must report insufficient_stamina");

        auto ok_confirm = poll_special_move_chooser(s3.state, 8u | 128u); // Up + A -> confirms Drive Shot (index 1)!
        require(ok_confirm.outcome == SpecialChooserOutcome::confirmed &&
                ok_confirm.selected && ok_confirm.selected->subtype == 1,
                "up+confirm should select affordable drive shot");

        auto canceled = poll_special_move_chooser(s1.state, 64u); // B cancels
        require(canceled.outcome == SpecialChooserOutcome::canceled, "B must cancel");

        std::cout << "PASS classic_special_moves_tests\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
