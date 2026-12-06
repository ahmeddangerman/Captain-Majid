#pragma once

#include "captain/classic_online_protocol.hpp"
#include "captain/classic_online_transport.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>

namespace captain::online {

struct ClassicOnlineSimHooks {
    void* user_data = nullptr;
    bool (*step_frame)(void* user_data, std::uint32_t frame, const OnlineConfirmedFrameInputs& inputs) noexcept = nullptr;
    std::uint64_t (*checksum64)(void* user_data) noexcept = nullptr;
    std::uint32_t (*serialize_state)(void* user_data, std::uint8_t* out_bytes, std::uint32_t capacity) noexcept = nullptr;
    bool (*deserialize_state)(void* user_data, const std::uint8_t* bytes, std::uint32_t size) noexcept = nullptr;
    void (*on_desync)(void* user_data, const DesyncReport& report) noexcept = nullptr;
    void (*on_rollback)(void* user_data, std::uint32_t restore_frame, std::uint32_t target_frame, std::uint32_t depth) noexcept = nullptr;
};
static_assert(std::is_trivially_copyable_v<ClassicOnlineSimHooks>);

struct ClassicOnlineMatchBridgeConfig {
    OnlineLockstepConfig lockstep{};
    std::uint8_t max_rollback_frames = 12u;
    std::uint8_t speculative_lead_limit = 8u;
    bool enable_rollback = true;
    bool record_transcript = true;
    std::uint8_t broadcast_seat_mask = 0x1Fu;
    std::uint8_t reserved[3]{};
};
static_assert(std::is_trivially_copyable_v<ClassicOnlineMatchBridgeConfig>);

struct ClassicOnlineBridgeStepResult {
    bool ok = false;
    bool advanced = false;
    bool rolled_back = false;
    bool desynced = false;
    bool paused_grace = false;
    std::uint8_t reserved[3]{};
    std::uint32_t executed_frame = 0u;
    std::uint32_t confirmed_frame = 0u;
    std::uint32_t rollback_restore_frame = 0u;
    std::uint32_t rollback_depth = 0u;
    std::uint64_t state_checksum64 = 0u;
};
static_assert(sizeof(ClassicOnlineBridgeStepResult) == 32u);
static_assert(std::is_trivially_copyable_v<ClassicOnlineBridgeStepResult>);

// Zero-alloc match bridge uniting controller button bitmasks, OnlineUdpTransportPeer,
// OnlineLockstepSession, OnlineRollbackInputWindow, and OnlineNetTranscriptRecorder (CMJNLOG1).
class ClassicOnlineMatchBridge {
public:
    ClassicOnlineMatchBridge() noexcept;

    bool bind_localhost(std::uint16_t port = 0u) noexcept;
    void close() noexcept;

    bool set_peer_endpoint(OnlineSeat seat, OnlineIpEndpoint endpoint) noexcept;
    bool initialize_match(const ClassicOnlineMatchBridgeConfig& config) noexcept;

    // Sends/receives real UDP frames, handles rollback recovery on misprediction,
    // steps deterministic sim hooks, emits periodic 64-bit checksums, and records CMJNLOG1 (allocs == 0).
    bool tick_frame(
        std::uint8_t held_mask,
        std::uint8_t pressed_mask,
        const ClassicOnlineSimHooks& hooks,
        ClassicOnlineBridgeStepResult& out_result) noexcept;

    // Polls UDP socket and flushes outgoing packets without advancing simulation (allocs == 0).
    std::size_t pump_network() noexcept;

    // Resolves any pending rollback & re-simulates up to current speculative_frame without stepping new frames.
    bool resolve_pending_rollback(
        const ClassicOnlineSimHooks& hooks,
        ClassicOnlineBridgeStepResult& out_result) noexcept;

    // Replays and verifies every recorded frame in the CMJNLOG1 transcript against sim hooks (allocs == 0).
    bool verify_transcript_replay(
        const ClassicOnlineSimHooks& hooks,
        std::uint64_t& out_final_checksum64) const noexcept;

    bool serialize_transcript(
        std::uint8_t* out_bytes,
        std::size_t capacity,
        std::size_t& out_size) const noexcept;

    bool export_status_json(
        char* out_buf,
        std::size_t capacity,
        std::size_t& out_len) const noexcept;
    std::string export_status_json() const;

    bool is_bound() const noexcept { return transport_.is_bound(); }
    OnlineIpEndpoint local_endpoint() const noexcept { return transport_.local_endpoint(); }
    std::uint16_t bound_port() const noexcept { return transport_.bound_port(); }
    const OnlineUdpTransportPeer& transport() const noexcept { return transport_; }
    OnlineUdpTransportPeer& transport_mut() noexcept { return transport_; }
    const OnlineLockstepSession& session() const noexcept { return *session_; }
    OnlineLockstepSession& session_mut() noexcept { return *session_; }
    const OnlineRollbackInputWindow& rollback_window() const noexcept { return rollback_; }
    const OnlineNetTranscriptRecorder& transcript() const noexcept { return *transcript_; }
    std::uint32_t confirmed_frame() const noexcept;
    std::uint32_t speculative_frame() const noexcept;
    bool desync_detected() const noexcept;

private:
    ClassicOnlineMatchBridgeConfig config_{};
    bool initialized_ = false;
    bool desync_notified_ = false;
    std::uint32_t last_checksum_confirmed_cursor_ = 0u;
    OnlineUdpTransportPeer transport_{};
    OnlineRollbackInputWindow rollback_{};
    std::array<OnlineInputButtons, kOnlineMaxRollbackFrames> local_input_ring_{};
    std::array<std::array<OnlineInputButtons, kOnlineMaxActiveSeats>, kOnlineMaxRollbackFrames> confirmed_inputs_ring_{};
    std::array<std::uint8_t, kOnlineMaxRollbackFrames> frame_predicted_mask_ring_{};
    std::array<std::uint8_t, kOnlineMaxRollbackFrames> frame_rolled_back_ring_{};
    std::array<std::uint64_t, kOnlineMaxRollbackFrames> post_frame_checksums_{};
    std::unique_ptr<OnlineLockstepSession> session_{};
    std::unique_ptr<OnlineNetTranscriptRecorder> transcript_{};

    void check_and_notify_desync(const ClassicOnlineSimHooks& hooks) noexcept;
    void emit_confirmed_checkpoints(std::uint32_t new_confirmed_frame, const ClassicOnlineSimHooks& hooks) noexcept;
};

} // namespace captain::online
