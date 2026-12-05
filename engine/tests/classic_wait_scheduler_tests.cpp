#include "captain/classic_wait_scheduler.hpp"

#include <cassert>
#include <array>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

void test_queue_construction_and_script_acknowledgement() {
    using captain::ControlPresentationKind;
    using captain::ControlPresentationRequest;

    const std::vector<ControlPresentationRequest> requests{
        {ControlPresentationKind::display, 12u, 0u},
        {ControlPresentationKind::script, 8u, 2u},
        {ControlPresentationKind::wait_frames, 3u, 0u},
        {ControlPresentationKind::clear_overlay, 0u, 0u},
    };

    // Without script gating, immediate display/script requests skip straight to wait_frames.
    const auto ungated = captain::build_classic_wait_queue(requests, false);
    assert(!ungated.complete());
    assert(ungated.cursor == 2u);
    assert(ungated.current()->request.kind == ControlPresentationKind::wait_frames);
    assert(ungated.current()->remaining_frames == 3u);

    // With script gating enabled, cursor stops on script 8 until explicitly acknowledged.
    auto gated = captain::build_classic_wait_queue(requests, true);
    assert(!gated.complete());
    assert(gated.cursor == 1u);
    assert(gated.current()->requires_acknowledgement);
    assert(gated.current()->request.kind == ControlPresentationKind::script);

    // Cannot step frames while awaiting presentation acknowledgement.
    captain::FieldPhaseState field{};
    captain::RuntimeRandomMemory mem{};
    expect_invalid([&] {
        captain::step_classic_wait_queue_provisional(gated, field, 0x12345678u, mem, std::uint8_t{4u}, true);
    });

    gated = captain::acknowledge_classic_wait_presentation(gated);
    assert(gated.cursor == 2u);
    assert(!gated.current()->requires_acknowledgement);
    assert(gated.current()->remaining_frames == 3u);

    // Zero wait_frames request is rejected.
    expect_invalid([&] {
        captain::build_classic_wait_queue({{ControlPresentationKind::wait_frames, 0u, 0u}}, false);
    });
}

void test_provisional_wait_step_invalidates_original_provenance() {
    using captain::ControlPresentationKind;
    using captain::ControlPresentationRequest;

    auto queue = captain::build_classic_wait_queue(
        {{ControlPresentationKind::wait_frames, 2u, 0u}, {ControlPresentationKind::display, 5u, 0u}},
        false);

    captain::FieldPhaseState field{};
    field.roster[1] = {10u, 5u, 420u};
    field.random_first = 0x11u;
    field.random_second = 0x22u;

    captain::RuntimeRandomMemory mem{};
    mem.bytes[0x0010] = 0xAAu;
    mem.known[0x0010] = true;
    mem.bytes[0x0710] = 0x55u;
    mem.known[0x0710] = true;
    captain::project_field_random_memory(field, mem);

    // Zero seed is rejected atomically.
    expect_invalid([&] {
        captain::step_classic_wait_queue_provisional(queue, field, 0u, mem, std::uint8_t{0x10u}, true);
    });

    auto step1 = captain::step_classic_wait_queue_provisional(
        queue, field, 0xCAFEBABEu, mem, std::uint8_t{0x10u}, true);
    assert(!step1.queue.complete());
    assert(step1.queue.current()->remaining_frames == 1u);
    assert(step1.demo_rng != 0xCAFEBABEu);
    assert(step1.field.random_first == static_cast<std::uint8_t>(step1.demo_rng & 0xFFu));
    assert(step1.field.random_second == static_cast<std::uint8_t>((step1.demo_rng >> 8u) & 0xFFu));
    // Original random index, E2/E3 value provenance, zero-page, and sound RAM knownness are conservatively cleared!
    assert(!step1.random_index.has_value());
    assert(!step1.random_values_known);
    assert(!step1.random_memory.known[0x0010]);
    assert(!step1.random_memory.known[0x0710]);
    // Represented field roster bytes in $0300..$03FF are re-projected cleanly.
    assert(step1.random_memory.known[0x030C]);
    assert(step1.random_memory.bytes[0x030C] == 10u);

    auto step2 = captain::step_classic_wait_queue_provisional(
        step1.queue, step1.field, step1.demo_rng, step1.random_memory, step1.random_index, step1.random_values_known);
    // Trailing immediate display step auto-advances when wait_frames reaches 0.
    assert(step2.queue.complete());
}

void test_observed_wait_step_enforces_strict_frame_provenance() {
    using captain::ControlPresentationKind;
    using captain::ControlPresentationRequest;

    auto queue = captain::build_classic_wait_queue(
        {{ControlPresentationKind::wait_frames, 1u, 0u}}, false);

    captain::FieldPhaseState field{};
    field.roster[0] = {33u, 1u, 500u};
    field.random_first = 0x34u;
    field.random_second = 0x56u;

    const captain::RuntimeRandomProvenance prov{std::uint8_t{0x00u}, true};
    const auto cursor = captain::begin_observed_announcement_wait(field, prov, 1u, 100u);

    captain::ObservedAnnouncementWaitFrame obs{};
    obs.observation = 100u;
    obs.field = field;
    obs.provenance = prov;
    obs.incoming_carry = false;
    obs.models_single_random_update = true;
    captain::project_field_random_memory(field, obs.memory);
    obs.memory.bytes[0x00E1] = 0x00u;
    obs.memory.known[0x00E1] = true;
    obs.memory.bytes[0x00E2] = 0x34u;
    obs.memory.known[0x00E2] = true;
    obs.memory.bytes[0x00E3] = 0x56u;
    obs.memory.known[0x00E3] = true;
    obs.memory.bytes[0x0700] = 0x19u;
    obs.memory.known[0x0700] = true;
    obs.memory.bytes[0x0780] = 0x42u;
    obs.memory.known[0x0780] = true;

    // Stale observation number is rejected without mutating queue or cursor.
    auto stale = obs;
    stale.observation = 99u;
    expect_invalid([&] {
        captain::step_classic_wait_queue_observed(queue, cursor, stale);
    });

    const auto stepped = captain::step_classic_wait_queue_observed(queue, cursor, obs);
    assert(stepped.queue.complete());
    assert(stepped.wait_cursor.remaining_frames == 0u);
    assert(stepped.wait_cursor.next_observation == 101u);
    assert(stepped.wait_cursor.provenance.values_known);
    assert(stepped.wait_cursor.provenance.index == std::uint8_t{0x01u});

    // One cursor brackets one wait request. Finishing its queue while the
    // original cursor still has frames would acknowledge an unfinished wait.
    auto longer_cursor = cursor;
    longer_cursor.remaining_frames = 2u;
    bool rejected = false;
    try { (void)captain::step_classic_wait_queue_observed(queue, longer_cursor, obs); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Queue completed before its observed wait cursor");
}

void test_malformed_countdowns_reject_atomically() {
    using namespace captain;
    const auto valid = build_classic_wait_queue({{ControlPresentationKind::wait_frames, 2u, 0u}});
    const FieldPhaseState field{};
    const RuntimeRandomMemory memory{};
    const auto cursor = begin_observed_announcement_wait(field, {std::uint8_t{0}, true}, 2u);
    for (unsigned mutation = 0; mutation != 3; ++mutation) {
        auto bad = valid;
        if (mutation == 0) bad.steps[0].request.kind = ControlPresentationKind::script;
        if (mutation == 1) bad.steps[0].request.id = 0;
        if (mutation == 2) bad.steps[0].remaining_frames = 3;
        bool rejected = false;
        try { (void)step_classic_wait_queue_provisional(bad, field, 1u, memory, std::uint8_t{0}, true); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Malformed countdown advanced a provisional frame");
        require(bad.cursor == 0u && bad.steps[0].remaining_frames == (mutation == 2 ? 3u : 2u),
                "Rejected countdown changed its input");
        rejected = false;
        try { (void)step_classic_wait_queue_observed(bad, cursor, std::nullopt); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Malformed observed countdown was accepted");
    }
}

std::array<std::uint8_t, 2048> decode_ram(const std::string& hex) {
    require(hex.size() == 4096u, "Expected exactly 2048 private RAM bytes");
    std::array<std::uint8_t, 2048> ram{};
    for (std::size_t i = 0; i < ram.size(); ++i) {
        const auto byte = hex.substr(i * 2u, 2u);
        require(byte.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos, "Invalid RAM hex");
        ram[i] = static_cast<std::uint8_t>(std::stoul(byte, nullptr, 16));
    }
    return ram;
}

captain::FieldPhaseState captured_field(const std::array<std::uint8_t, 2048>& ram) {
    captain::FieldPhaseState field{};
    field.random_first = ram[0xe2]; field.random_second = ram[0xe3];
    const auto word = [&](unsigned a) { return static_cast<std::uint16_t>(ram[a] | (unsigned(ram[a + 1]) << 8)); };
    for (unsigned id = 0; id != 22; ++id) {
        const auto b = 0x300u + id * 12;
        field.roster[id] = {ram[b], ram[b + 3], word(b + 1)};
        if (id == 0 || id == 11) field.keepers[id == 0 ? 0 : 1] = {ram[b + 5], ram[b + 6], ram[b + 7], ram[b + 10]};
        else field.motion[captain::field_motion_index(static_cast<std::uint8_t>(id))] =
            {word(b + 5), word(b + 7), ram[b + 9], ram[b + 10]};
    }
    return field;
}

// Private, data-driven oracle protocol. Each observed row supplies actual CPU
// entry/exit RAM and carry; this binary never supplies sound RAM or NMI timing.
void compare_private_rows(const char* path) {
    using namespace captain;
    std::ifstream input(path);
    require(bool(input), "Cannot read private wait comparison input");
    std::string mode;
    while (input >> mode) {
        unsigned length = 0; input >> length;
        require(length > 0u && length <= 255u, "Invalid comparison wait length");
        auto queue = build_classic_wait_queue({{ControlPresentationKind::wait_frames, static_cast<std::uint8_t>(length), 0u}});
        if (mode == "observed") {
            std::optional<ObservedAnnouncementWaitCursor> cursor;
            for (unsigned i = 0; i != length; ++i) {
                unsigned carry = 0; std::string before_hex, after_hex;
                input >> carry >> before_hex >> after_hex;
                require(bool(input) && carry <= 1u, "Truncated original comparison");
                const auto before = decode_ram(before_hex), after = decode_ram(after_hex);
                if (!cursor) cursor = begin_observed_announcement_wait(captured_field(before), {before[0xe1], true}, length, 0u);
                auto observation=std::make_unique<ObservedAnnouncementWaitFrame>();
                observation->observation = i; observation->field = captured_field(before);
                observation->memory.bytes = before; observation->memory.known.fill(true);
                observation->provenance = {before[0xe1], true};
                observation->incoming_carry = carry != 0u; observation->models_single_random_update = true;
                auto next = std::make_unique<decltype(step_classic_wait_queue_observed(queue, *cursor, *observation))>(
                    step_classic_wait_queue_observed(queue, *cursor, *observation));
                require(next->wait_cursor.provenance.index == after[0xe1] &&
                        next->wait_cursor.field.random_first == after[0xe2] &&
                        next->wait_cursor.field.random_second == after[0xe3], "Original wait random transition differs");
                require(next->wait_cursor.remaining_frames == length - i - 1u &&
                        next->queue.complete() == (i + 1u == length), "Original wait countdown differs");
                cursor = next->wait_cursor; queue = next->queue;
            }
        } else if (mode == "provisional") {
            std::uint32_t seed = 0; std::string hex; input >> seed >> hex;
            RuntimeRandomMemory memory{}; memory.bytes = decode_ram(hex); memory.known.fill(true);
            auto field = captured_field(memory.bytes);
            std::optional<std::uint8_t> index = memory.bytes[0xe1]; bool known = true;
            for (unsigned i = 0; i != length; ++i) {
                auto expected = seed; expected ^= expected << 13u; expected ^= expected >> 17u; expected ^= expected << 5u;
                const auto before_memory = memory.bytes;
                auto next = step_classic_wait_queue_provisional(queue, field, seed, memory, index, known);
                require(next.demo_rng == expected && !next.random_index && !next.random_values_known,
                        "Provisional RNG/provenance differs");
                for (unsigned a = 0; a != 2048; ++a) {
                    if (a < 0x80u || a >= 0x700u) require(!next.random_memory.known[a], "Provisional frame retained sampled RAM provenance");
                    if (a < 0x300u || a >= 0x400u) require(next.random_memory.bytes[a] == before_memory[a], "Provisional frame fabricated RAM values");
                }
                require(next.queue.complete() == (i + 1u == length), "Provisional countdown differs");
                queue = next.queue; field = next.field; seed = next.demo_rng; memory = next.random_memory;
                index = next.random_index; known = next.random_values_known;
            }
        } else throw std::invalid_argument("Unknown private comparison mode");
        std::cout << "PASS " << mode << ' ' << length << '\n';
    }
}

} // namespace

int main(int argc, char** argv) try {
    if (argc == 3 && std::string(argv[1]) == "--original") {
        compare_private_rows(argv[2]); return 0;
    }
    require(argc == 1, "Usage: classic-wait-scheduler-tests [--original private-input]");
    test_queue_construction_and_script_acknowledgement();
    test_provisional_wait_step_invalidates_original_provenance();
    test_observed_wait_step_enforces_strict_frame_provenance();
    test_malformed_countdowns_reject_atomically();
    std::cout << "PASS classic_wait_scheduler_tests\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
