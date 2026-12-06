#include "captain/classic_online_match_bridge.hpp"

#include <algorithm>
#include <new>

namespace captain::online {

ClassicOnlineMatchBridge::ClassicOnlineMatchBridge() noexcept
    : session_(std::make_unique<OnlineLockstepSession>()),
      transcript_(std::make_unique<OnlineNetTranscriptRecorder>()) {}

bool ClassicOnlineMatchBridge::bind_localhost(std::uint16_t port) noexcept {
    return transport_.bind_localhost(port);
}

void ClassicOnlineMatchBridge::close() noexcept {
    transport_.close();
    initialized_ = false;
}

bool ClassicOnlineMatchBridge::set_peer_endpoint(OnlineSeat seat, OnlineIpEndpoint endpoint) noexcept {
    return transport_.set_peer_endpoint(seat, endpoint);
}

bool ClassicOnlineMatchBridge::initialize_match(const ClassicOnlineMatchBridgeConfig& config) noexcept {
    if (session_ == nullptr || transcript_ == nullptr) {
        return false;
    }
    if (!session_->initialize(config.lockstep)) {
        return false;
    }
    if (config.enable_rollback) {
        if (config.max_rollback_frames == 0u ||
            config.max_rollback_frames > kOnlineMaxRollbackFrames ||
            config.speculative_lead_limit == 0u ||
            config.speculative_lead_limit > config.max_rollback_frames) {
            return false;
        }
        if (!rollback_.initialize(config.lockstep.active_seat_mask, config.max_rollback_frames)) {
            return false;
        }
    }

    config_ = config;
    initialized_ = true;
    desync_notified_ = false;
    last_checksum_confirmed_cursor_ = 0u;
    local_input_ring_.fill(OnlineInputButtons{});
    confirmed_inputs_ring_.fill(std::array<OnlineInputButtons, kOnlineMaxActiveSeats>{});
    frame_predicted_mask_ring_.fill(0u);
    frame_rolled_back_ring_.fill(0u);
    post_frame_checksums_.fill(0u);
    transcript_->reset(config.lockstep.session_id, config.lockstep.active_seat_mask, 0u);
    return true;
}

void ClassicOnlineMatchBridge::check_and_notify_desync(const ClassicOnlineSimHooks& hooks) noexcept {
    if (session_ != nullptr && session_->desync_report().detected && !desync_notified_) {
        desync_notified_ = true;
        if (hooks.on_desync != nullptr) {
            hooks.on_desync(hooks.user_data, session_->desync_report());
        }
    }
}

void ClassicOnlineMatchBridge::emit_confirmed_checkpoints(
    std::uint32_t new_confirmed_frame,
    const ClassicOnlineSimHooks& hooks) noexcept {
    if (session_ == nullptr) {
        return;
    }
    while (last_checksum_confirmed_cursor_ < new_confirmed_frame) {
        const std::uint32_t f = last_checksum_confirmed_cursor_;
        const std::size_t slot = f % kOnlineMaxRollbackFrames;
        const std::uint64_t cs = post_frame_checksums_[slot];
        if (config_.record_transcript && transcript_ != nullptr) {
            (void)transcript_->record_frame(OnlineTranscriptFrameRecord{
                f,
                config_.lockstep.active_seat_mask,
                frame_predicted_mask_ring_[slot],
                frame_rolled_back_ring_[slot],
                0u,
                confirmed_inputs_ring_[slot],
                cs});
        }
        if (config_.lockstep.checksum_interval_frames > 0u &&
            f % config_.lockstep.checksum_interval_frames == 0u) {
            (void)session_->record_local_checksum(f, cs, true);
            check_and_notify_desync(hooks);
        }
        ++last_checksum_confirmed_cursor_;
    }
    (void)transport_.flush_session_outgoing(*session_, config_.broadcast_seat_mask);
}

std::size_t ClassicOnlineMatchBridge::pump_network() noexcept {
    if (!initialized_ || session_ == nullptr) {
        return 0u;
    }
    (void)transport_.flush_session_outgoing(*session_, config_.broadcast_seat_mask);

    std::size_t rx_count = 0u;
    OnlineWireFrame frame{};
    OnlineIpEndpoint sender{};
    OnlineDecodedPacket dec{};
    OnlineRedundantInputPayload rpl{};
    const bool use_rollback = config_.enable_rollback && (config_.lockstep.local_seat != OnlineSeat::spectator);

    while (rx_count < 64u && transport_.poll_raw_frame(frame, sender)) {
        if (session_->receive_wire_bytes(frame.bytes.data(), frame.size) == OnlineWireStatus::ok) {
            ++rx_count;
            if (use_rollback &&
                decode_wire_packet(frame.bytes.data(), frame.size, dec) == OnlineWireStatus::ok &&
                dec.header.type == OnlinePacketType::redundant_input &&
                decode_redundant_input_payload(dec.payload.data(), dec.header.payload_size, rpl)) {
                for (std::uint8_t i = 0u; i < rpl.sample_count; ++i) {
                    const std::uint32_t rf = rpl.latest_frame - i;
                    (void)rollback_.confirm_authoritative_input(rf, dec.header.sender_seat, rpl.samples[i]);
                }
            }
        }
    }
    if (use_rollback) {
        OnlineConfirmedFrameInputs drain_step{};
        while (session_->try_step_lockstep(drain_step)) {
        }
    }
    return rx_count;
}

bool ClassicOnlineMatchBridge::resolve_pending_rollback(
    const ClassicOnlineSimHooks& hooks,
    ClassicOnlineBridgeStepResult& out_result) noexcept {
    if (!initialized_ || session_ == nullptr || transcript_ == nullptr ||
        hooks.step_frame == nullptr || hooks.checksum64 == nullptr ||
        hooks.serialize_state == nullptr || hooks.deserialize_state == nullptr) {
        return false;
    }
    const bool use_rollback = config_.enable_rollback && (config_.lockstep.local_seat != OnlineSeat::spectator);
    if (!use_rollback) {
        return false;
    }

    ClassicOnlineBridgeStepResult result{};
    result.ok = true;
    if (rollback_.needs_rollback()) {
        const std::uint32_t target_spec = rollback_.speculative_frame();
        std::uint32_t restore_frame = 0u;
        const std::uint8_t* restore_ptr = nullptr;
        std::uint32_t restore_size = 0u;
        std::uint64_t restore_cs = 0u;
        if (!rollback_.rollback_to_confirmed_frame(restore_frame, restore_ptr, restore_size, restore_cs)) {
            return false;
        }
        if (!hooks.deserialize_state(hooks.user_data, restore_ptr, restore_size)) {
            return false;
        }
        const std::uint32_t depth = (target_spec > restore_frame) ? (target_spec - restore_frame) : 0u;
        result.rolled_back = true;
        result.rollback_restore_frame = restore_frame;
        result.rollback_depth = depth;
        if (hooks.on_rollback != nullptr) {
            hooks.on_rollback(hooks.user_data, restore_frame, target_spec, depth);
        }

        std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> snap_buf{};
        for (std::uint32_t rf = restore_frame; rf < target_spec; ++rf) {
            const std::uint32_t snap_sz = hooks.serialize_state(
                hooks.user_data, snap_buf.data(), static_cast<std::uint32_t>(snap_buf.size()));
            (void)rollback_.record_pre_frame_state(
                rf, snap_buf.data(), snap_sz, hooks.checksum64(hooks.user_data));

            OnlineConfirmedFrameInputs re_in{};
            std::uint8_t pred_mask = 0u;
            if (rollback_.stage_speculative_frame(
                    rf,
                    config_.lockstep.local_seat,
                    local_input_ring_[rf % kOnlineMaxRollbackFrames],
                    re_in,
                    pred_mask)) {
                (void)hooks.step_frame(hooks.user_data, rf, re_in);
                const std::uint64_t cs = hooks.checksum64(hooks.user_data);
                const std::size_t slot = rf % kOnlineMaxRollbackFrames;
                post_frame_checksums_[slot] = cs;
                confirmed_inputs_ring_[slot] = re_in.inputs;
                if (rf == restore_frame) {
                    frame_rolled_back_ring_[slot] = 1u;
                }
            }
        }
    }
    emit_confirmed_checkpoints(rollback_.confirmed_frame(), hooks);
    result.confirmed_frame = confirmed_frame();
    result.desynced = session_->desync_report().detected;
    result.state_checksum64 = hooks.checksum64(hooks.user_data);
    out_result = result;
    return true;
}

bool ClassicOnlineMatchBridge::tick_frame(
    std::uint8_t held_mask,
    std::uint8_t pressed_mask,
    const ClassicOnlineSimHooks& hooks,
    ClassicOnlineBridgeStepResult& out_result) noexcept {
    if (!initialized_ || session_ == nullptr || transcript_ == nullptr ||
        hooks.step_frame == nullptr || hooks.checksum64 == nullptr) {
        return false;
    }

    const bool use_rollback = config_.enable_rollback && (config_.lockstep.local_seat != OnlineSeat::spectator);
    if (use_rollback && (hooks.serialize_state == nullptr || hooks.deserialize_state == nullptr)) {
        return false;
    }

    ClassicOnlineBridgeStepResult result{};
    result.ok = true;

    // 1. Poll incoming UDP packets & route redundant inputs into session + rollback window.
    (void)pump_network();
    check_and_notify_desync(hooks);

    if (session_->phase() == OnlineSessionPhase::desynced) {
        result.desynced = true;
        result.confirmed_frame = confirmed_frame();
        result.state_checksum64 = hooks.checksum64(hooks.user_data);
        out_result = result;
        return true;
    }
    if (session_->phase() == OnlineSessionPhase::paused_grace_reconnect) {
        result.paused_grace = true;
        result.confirmed_frame = confirmed_frame();
        result.state_checksum64 = hooks.checksum64(hooks.user_data);
        out_result = result;
        return true;
    }

    const OnlineInputButtons local_btn{held_mask, pressed_mask};

    if (use_rollback) {
        // 2. If any remote packet contradicted prediction, roll back and re-simulate deterministically.
        ClassicOnlineBridgeStepResult rb_res{};
        if (!resolve_pending_rollback(hooks, rb_res)) {
            return false;
        }
        result.rolled_back = rb_res.rolled_back;
        result.rollback_restore_frame = rb_res.rollback_restore_frame;
        result.rollback_depth = rb_res.rollback_depth;

        // 3. Advance next speculative frame if within lead limit.
        const std::uint32_t target_f = rollback_.speculative_frame();
        if (target_f < rollback_.confirmed_frame() + config_.speculative_lead_limit) {
            local_input_ring_[target_f % kOnlineMaxRollbackFrames] = local_btn;
            if (session_->next_local_input_frame() == target_f) {
                (void)session_->submit_local_input(local_btn);
            }
            (void)transport_.flush_session_outgoing(*session_, config_.broadcast_seat_mask);

            std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> snap_buf{};
            const std::uint32_t snap_sz = hooks.serialize_state(
                hooks.user_data, snap_buf.data(), static_cast<std::uint32_t>(snap_buf.size()));
            if (snap_sz > kOnlineMaxRollbackSnapshotBytes) {
                return false;
            }
            (void)rollback_.record_pre_frame_state(
                target_f, snap_buf.data(), snap_sz, hooks.checksum64(hooks.user_data));

            OnlineConfirmedFrameInputs spec_in{};
            std::uint8_t pred_mask = 0u;
            if (rollback_.stage_speculative_frame(
                    target_f, config_.lockstep.local_seat, local_btn, spec_in, pred_mask)) {
                (void)hooks.step_frame(hooks.user_data, target_f, spec_in);
                const std::uint64_t cs = hooks.checksum64(hooks.user_data);
                const std::size_t slot = target_f % kOnlineMaxRollbackFrames;
                post_frame_checksums_[slot] = cs;
                confirmed_inputs_ring_[slot] = spec_in.inputs;
                frame_predicted_mask_ring_[slot] = pred_mask;
                frame_rolled_back_ring_[slot] = 0u;
                result.advanced = true;
                result.executed_frame = target_f;
                result.state_checksum64 = cs;
                emit_confirmed_checkpoints(rollback_.confirmed_frame(), hooks);
            }
        } else {
            // Waiting on lagging peer: send keepalive/recovery over UDP.
            if (!session_->emit_recovery_for_lagging_peers()) {
                (void)session_->emit_redundant_keepalive();
            }
            (void)transport_.flush_session_outgoing(*session_, config_.broadcast_seat_mask);
        }
    } else {
        // Pure lockstep mode (active seat or spectator).
        if (config_.lockstep.local_seat != OnlineSeat::spectator) {
            if (session_->next_local_input_frame() < session_->confirmed_frame() + 24u) {
                (void)session_->submit_local_input(local_btn);
            } else if (!session_->emit_recovery_for_lagging_peers()) {
                (void)session_->emit_redundant_keepalive();
            }
            (void)transport_.flush_session_outgoing(*session_, config_.broadcast_seat_mask);
        }

        OnlineConfirmedFrameInputs stepped{};
        if (session_->try_step_lockstep(stepped)) {
            (void)hooks.step_frame(hooks.user_data, stepped.frame, stepped);
            const std::uint64_t cs = hooks.checksum64(hooks.user_data);
            if (config_.lockstep.local_seat != OnlineSeat::spectator &&
                config_.lockstep.checksum_interval_frames > 0u &&
                stepped.frame % config_.lockstep.checksum_interval_frames == 0u) {
                (void)session_->record_local_checksum(stepped.frame, cs, true);
                check_and_notify_desync(hooks);
                (void)transport_.flush_session_outgoing(*session_, config_.broadcast_seat_mask);
            }
            if (config_.record_transcript) {
                (void)transcript_->record_frame(OnlineTranscriptFrameRecord{
                    stepped.frame,
                    stepped.active_seat_mask,
                    0u,
                    0u,
                    0u,
                    stepped.inputs,
                    cs});
            }
            result.advanced = true;
            result.executed_frame = stepped.frame;
            result.state_checksum64 = cs;
        }
    }

    if (!result.advanced) {
        result.state_checksum64 = hooks.checksum64(hooks.user_data);
    }
    result.confirmed_frame = confirmed_frame();
    result.desynced = session_->desync_report().detected;
    out_result = result;
    return true;
}

bool ClassicOnlineMatchBridge::verify_transcript_replay(
    const ClassicOnlineSimHooks& hooks,
    std::uint64_t& out_final_checksum64) const noexcept {
    if (transcript_ == nullptr || hooks.step_frame == nullptr || hooks.checksum64 == nullptr) {
        return false;
    }
    const std::uint32_t count = transcript_->record_count();
    if (count == 0u) {
        return false;
    }

    // Verify contiguous authoritative/final trajectory (skipping pre-rollback speculative entries).
    // When rollback re-simulates frames, the latest record for each frame holds the confirmed trajectory.
    std::uint32_t max_frame = 0u;
    for (std::uint32_t i = 0u; i < count; ++i) {
        const OnlineTranscriptFrameRecord* r = transcript_->record_at(i);
        if (r != nullptr && r->frame > max_frame) {
            max_frame = r->frame;
        }
    }

    for (std::uint32_t f = transcript_->start_frame(); f <= max_frame; ++f) {
        const OnlineTranscriptFrameRecord* latest = nullptr;
        for (std::uint32_t i = 0u; i < count; ++i) {
            const OnlineTranscriptFrameRecord* r = transcript_->record_at(i);
            if (r != nullptr && r->frame == f) {
                latest = r;
            }
        }
        if (latest == nullptr) {
            return false;
        }
        OnlineConfirmedFrameInputs in{};
        in.frame = latest->frame;
        in.active_seat_mask = latest->active_seat_mask;
        in.inputs = latest->inputs;
        if (!hooks.step_frame(hooks.user_data, f, in)) {
            return false;
        }
        if (hooks.checksum64(hooks.user_data) != latest->state_checksum64) {
            return false;
        }
    }

    out_final_checksum64 = hooks.checksum64(hooks.user_data);
    return true;
}

bool ClassicOnlineMatchBridge::serialize_transcript(
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::size_t& out_size) const noexcept {
    if (transcript_ == nullptr) {
        return false;
    }
    return transcript_->serialize(out_bytes, capacity, out_size);
}

bool ClassicOnlineMatchBridge::export_status_json(
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) const noexcept {
    if (session_ == nullptr) {
        return false;
    }
    return export_online_session_json(*session_, out_buf, capacity, out_len);
}

std::string ClassicOnlineMatchBridge::export_status_json() const {
    if (session_ == nullptr) {
        return {};
    }
    return export_online_session_json(*session_);
}

std::uint32_t ClassicOnlineMatchBridge::confirmed_frame() const noexcept {
    if (!initialized_ || session_ == nullptr) {
        return 0u;
    }
    if (config_.enable_rollback && config_.lockstep.local_seat != OnlineSeat::spectator) {
        return rollback_.confirmed_frame();
    }
    return session_->confirmed_frame();
}

std::uint32_t ClassicOnlineMatchBridge::speculative_frame() const noexcept {
    if (!initialized_ || session_ == nullptr) {
        return 0u;
    }
    if (config_.enable_rollback && config_.lockstep.local_seat != OnlineSeat::spectator) {
        return rollback_.speculative_frame();
    }
    return session_->confirmed_frame();
}

bool ClassicOnlineMatchBridge::desync_detected() const noexcept {
    return session_ != nullptr && session_->desync_report().detected;
}

} // namespace captain::online
