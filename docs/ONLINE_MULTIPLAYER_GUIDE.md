# Online multiplayer guide (Classic engine, `CMJNET01`)

> [!IMPORTANT]
> **Status, stated plainly.** The online stack exists as **tested `captain_core` library code** (wire protocol, lockstep + rollback, UDP transport, relay broker, transcripts). **No playable online mode is shipped yet.** Neither `captain-match-window` nor `captain-classic-sdl` has any `--online-*` option, there is **no `captain-online-relay` executable**, and no in-game lobby/invite screen. Section 6 lists exactly what is available now and what is being wired in Shift 2. Nothing here has been verified over a real network or against the original ROM: it is deterministic software plus localhost/simulated-link tests.

Everything below was read from these headers (symbol names are quoted exactly):

| Header | Contents |
| --- | --- |
| [`classic_online_protocol.hpp`](../engine/include/captain/classic_online_protocol.hpp) | `CMJNET01` framing, payload codecs, rooms, matchmaking, `OnlineLockstepSession`, `SimulatedNetLink`, `OnlineRollbackInputWindow`, `OnlineNetTranscriptRecorder` (`CMJNLOG1`) |
| [`classic_online_transport.hpp`](../engine/include/captain/classic_online_transport.hpp) | `OnlineUdpSocket`, `OnlineUdpTransportPeer`, `OnlineUdpRelayBroker`, relay control-packet helpers |
| [`classic_online_match_bridge.hpp`](../engine/include/captain/classic_online_match_bridge.hpp) | `ClassicOnlineMatchBridge`: glues controller bitmasks, UDP, lockstep, rollback and the transcript to simulation hooks |

All of it lives in namespace `captain::online`, is allocation-free in the hot path, and is built into the core library (`CMakeLists.txt`, `Makefile` `CORE_SOURCES`), with unit tests `classic_online_protocol`, `classic_online_transport` and `classic_online_match_bridge`.

## 1. Design goals this layer serves

- **Classic stays faithful.** `OnlineMatchMode::classic_original` and `OnlineMatchMode::rebirth_fx` are kept strictly apart: rooms reject a mismatched mode (`OnlineRoomRejectReason::mode_mismatch`) or ruleset CRC (`ruleset_mismatch`), and matchmaking never pairs the two modes.
- **Deterministic lockstep.** Only inputs travel. Every peer steps the same simulation with the same confirmed inputs. A 64-bit state checksum is exchanged periodically to detect divergence.
- **Invitations, random matches and more than two players.** Invite codes, a random-match queue, 2 or 4 active seats and up to 4 spectators are all part of the protocol (`kOnlineMaxActiveSeats = 4`, `kOnlineMaxSpectators = 4`).

## 2. The `CMJNET01` wire format

Every datagram is one frame, little-endian, at most `kOnlineMaxWirePacketBytes` = **552 bytes** (`OnlineWireFrame` itself is 554 bytes with its length field).

```text
offset size field
     0    8 magic            "CMJNET01"  (kOnlineWireMagic)
     8    2 version          1           (kOnlineProtocolVersion)
    10    1 type             OnlinePacketType (1..15)
    11    1 flags
    12    1 sender_seat      OnlineSeat (0..4, or 255 = unassigned)
    13    1 reserved         0
    14    2 payload_size     0..512      (kOnlineMaxPayloadBytes)
    16    8 session_id
    24    4 sequence
    28    4 payload_crc32    CRC-32 of the payload
    32    N payload
  32+N    8 trailer          FNV-1a 64 over header + payload
```

`OnlineWireHeader` is exactly `kOnlineWireHeaderSize` = 32 bytes and the trailer is `kOnlineWireTrailerSize` = 8 bytes (both `static_assert`ed).

**Packet types** (`OnlinePacketType`): `room_invite_query`=1, `room_join_request`=2, `room_join_response`=3, `matchmaking_ticket`=4, `redundant_input`=5, `lockstep_bundle`=6, `state_checksum`=7, `desync_alert`=8, `disconnect_notice`=9, `reconnect_request`=10, `reconnect_handoff`=11, `ping`=12, `pong`=13, `snapshot_chunk`=14, `host_migration`=15.

**Seats** (`OnlineSeat`): `host`=0, `guest`=1, `coop_p3`=2, `coop_p4`=3, `spectator`=4, `unassigned`=255.

**Decode result** (`OnlineWireStatus`): `ok`, `truncated`, `bad_magic`, `unsupported_version`, `unknown_packet_type`, `payload_too_large`, `length_mismatch`, `crc32_mismatch`, `fnv64_mismatch`, `malformed_payload`. `decode_wire_packet(...)` and every typed payload codec are **atomic on error**: a rejected packet leaves the output object untouched, and `OnlineUdpSocket::poll_recv` drops oversized, corrupt or non-`CMJNET01` datagrams the same way (counted in `OnlineTransportStats::packets_rejected`).

**Key payloads**

| Payload struct | Size | Purpose |
| --- | --- | --- |
| `OnlineRedundantInputPayload` | 28 | Latest frame plus up to `kOnlineMaxRedundantWindow` = 8 older inputs, so a lost packet is covered by the next one |
| `OnlineLockstepBundlePayload` | 68 | Up to 4 frames of authoritative per-seat inputs |
| `OnlineStateChecksumPayload` | 24 | `state_checksum64` + `input_digest32` for a frame |
| `DesyncReport` | 32 | Frame, both seats, both checksums and both input digests |
| `OnlineDisconnectPayload` / `OnlineReconnectRequestPayload` / `OnlineReconnectHandoffPayload` | 16 / 16 / 280 | Grace-window disconnect and reconnect with a state blob of up to 256 bytes |
| `OnlineSnapshotChunkPayload` | 296 | Chunked snapshot (256 data bytes per chunk, up to 16 chunks = 4096 bytes) for late spectators |
| `OnlineHostMigrationPayload` | 32 | Host hand-over with a `migration_epoch` |

`OnlineSnapshotStreamAssembler` reassembles out-of-order chunks and rejects a wrong generation, bad CRC or bad length (`OnlineChunkStatus`).

## 3. Rooms, invite codes and matchmaking

- **Invite codes** are 6-character Crockford Base32 (`kOnlineInviteCodeLength`, `encode_invite_code`, `validate_invite_code`).
- **`OnlineRoomDirectory`** (up to `kOnlineMaxRooms` = 64) creates and joins rooms and runs the lobby state machine `OnlineLobbyState`: `waiting` → `ready_check` → `rules_locked` → `in_match` → `post_match_rematch`. The host negotiates the stage (`stage_id` 1–34, `kOnlineMinStageId`/`kOnlineMaxStageId`), mode and ruleset CRC with `negotiate_rules`, then `lock_rules`, `start_match`, `finish_match_to_rematch`, `advance_rematch_to_lobby`. Join failures are reported with `OnlineRoomRejectReason` (`invalid_invite_code`, `room_full`, `spectators_full`, `seat_taken`, `invite_expired`, `rate_limited`, and so on). Repeated malformed joins from one `player_uid` are rate-limited.
- **`OnlineRoomConfig`** defaults: `participant_cap` 2 (2–4), `spectator_cap` 2 (0–4), `redundant_window` 4, `input_delay_frames` 0, `checksum_interval_frames` 10, `max_latency_ms` 150, `grace_window_frames` 180.
- **`OnlineMatchmakingDirectory`** is the random-match queue (`enqueue_random_ticket`, `tick_matchmaker`). It filters by mode, `participant_cap` (2 or 4) and `max_latency_ms`, and widens the allowed skill band the longer a ticket waits. `OnlineQueueKind` separates `random_matchmaking` from `invited_private`.

## 4. Lockstep, rollback and desync detection

**`OnlineLockstepSession`** (`OnlineLockstepConfig`: `session_id`, `local_seat`, `active_seat_mask`, `redundant_window`, `input_delay_frames` 0–8, `checksum_interval_frames`, `grace_window_frames`, `pause_on_grace_disconnect`):

1. `submit_local_input(OnlineInputButtons{held, pressed})` queues the local frame and a redundant-input packet (`pop_outgoing` drains `OnlineWireFrame`s).
2. `receive_wire_bytes(...)` validates and ingests peer packets.
3. `can_step_lockstep()` / `try_step_lockstep(OnlineConfirmedFrameInputs&)` return a frame only once every connected seat's input is present.
4. `record_local_checksum(frame, checksum64)` emits `state_checksum`; a mismatch with a peer's checksum sets `desync_report()` (`OnlineSessionPhase::desynced`).
5. Disconnect: `initiate_disconnect` starts a grace window (`OnlineSeatConnectionState::grace_window`); `build_reconnect_request` / `accept_reconnect_and_emit_handoff` / `consume_pending_handoff` restore the seat; `trigger_host_migration` promotes the lowest connected player seat.

**`OnlineRollbackInputWindow`** is a bounded ring (`kOnlineMaxRollbackFrames` = 16, `kOnlineMaxRollbackSnapshotBytes` = 64 per frame, `sizeof <= 1600`):

- `predict_remote_input(seat, frame)` repeats the last confirmed input of a remote seat.
- `record_pre_frame_state(...)` stores the pre-frame simulation snapshot and checksum; `stage_speculative_frame(...)` runs a frame with predicted remote inputs and reports `out_predicted_mask`.
- `confirm_authoritative_input(...)` compares real input with the prediction. A mismatch sets `needs_rollback()` and `pending_rollback_frame()`; `rollback_to_confirmed_frame(...)` hands back the snapshot to restore so the caller re-simulates.
- Counters: `mispredict_rollback_count()`, `prediction_hit_count()`, `rolled_back_frames_total()`, `max_rollback_depth()`.

**`ClassicOnlineMatchBridge`** wires those parts to a simulation through `ClassicOnlineSimHooks` (function pointers: `step_frame`, `checksum64`, `serialize_state`, `deserialize_state`, `on_desync`, `on_rollback`). `ClassicOnlineMatchBridgeConfig` defaults to `max_rollback_frames` 12, `speculative_lead_limit` 8, rollback and transcript recording enabled. Per video frame call `tick_frame(held_mask, pressed_mask, hooks, out_result)`; `pump_network()` services the socket without stepping; `resolve_pending_rollback(...)` re-simulates after a correction. `export_status_json()` gives a diagnostics snapshot.

**Test networks.** `SimulatedNetLink` (`SimulatedLinkConfig`: `rtt_ms`, `jitter_ms`, `drop_percent`, `duplicate_percent`, `reorder_percent`, `seed`) is an in-memory link with deterministic loss, duplication and reordering, used by the tests instead of a real network.

## 5. `CMJNLOG1` transcripts

`OnlineNetTranscriptRecorder` records one `OnlineTranscriptFrameRecord` (24 bytes) per frame, up to `kOnlineTranscriptMaxRecords` = 256: frame number, active-seat mask, predicted mask, a rollback flag, each seat's `held`/`pressed` bytes and the post-frame `state_checksum64`.

```text
offset  size field
     0     8 magic         "CMJNLOG1"  (kOnlineTranscriptMagic)
     8     2 version       1
    10     1 active_seat_mask (bits 0..3)
    11     1 reserved
    12     4 record_count
    16     8 session_id
    24     4 start_frame
    28     4 entries_crc32   CRC-32 of all records
    32  24*N records
 32+24N     4 total_crc32    CRC-32 of header + records
```

`OnlineNetTranscriptRecorder::deserialize` returns an `OnlineWireStatus` and only commits the recorder after every length, CRC and field check passes. `ClassicOnlineMatchBridge::verify_transcript_replay(hooks, out_final_checksum64)` replays a transcript against the simulation hooks and checks each recorded checksum, which is how a disputed or desynced match can be examined offline. A transcript proves the *network layer* reproduced the same inputs; it is **not** evidence about the original ROM's behavior.

## 6. What works now and what Shift 2 is wiring

| Item | State |
| --- | --- |
| `CMJNET01` codecs, rooms, matchmaking, lockstep, rollback window, `CMJNLOG1`, `SimulatedNetLink` | **Available in `captain_core`**, covered by the three online unit tests |
| `OnlineUdpSocket` / `OnlineUdpTransportPeer` / `ClassicOnlineMatchBridge` | **Available in `captain_core`**, but binding is **localhost only** (`bind_localhost`, `open_localhost`, default endpoint `127.0.0.1`). Binding a LAN or public address is not implemented |
| `OnlineUdpRelayBroker` (invited rooms, random matches, per-endpoint anti-spoof forwarding, idle expiry, silent-timeout host migration; `export_relay_broker_json`) | **Available in `captain_core`** as a library class, also localhost-only. Not a standalone program |
| `--online-host`, `--online-join`, `--online-relay` command-line options | **Not implemented.** They are not accepted by `captain-match-window` or `captain-classic-sdl` (both reject unknown options). Being wired in **Shift 2** |
| `captain-online-relay` executable | **Does not exist yet.** Planned in **Shift 2** as the process that hosts `OnlineUdpRelayBroker` |
| Invite/lobby/ready-check screens in the game window, Creator Studio network tab | **Not started** |
| Real two-computer and internet test | **Not done.** Only loopback and simulated links have been exercised |

Please do not script against these option names yet: they are the intended Shift 2 spellings, not accepted arguments. When they land, this table and [`PLAYABLE_DEMO.md`](PLAYABLE_DEMO.md) are the places to update.

### Do not confuse these with the older tools

- [`tools/classic_online_relay.py`](../tools/classic_online_relay.py) is a **different, older protocol**: a TCP lobby/input relay for "CMJN v1" (`classic_agy_net_session`), run with `python tools/classic_online_relay.py --port 24872`. Its own header says the native engine still needs an adapter to use it. It does not speak `CMJNET01` and is not the UDP broker above.
- The **shared development match** in [`PLAYABLE_DEMO.md`](PLAYABLE_DEMO.md) (`tools/practice_loopback_host.py`, `--loopback-home` / `--loopback-away` / `--match-host`) works only for the standalone **Practice** prototype. It does not carry Classic Mode. The Practice prototype is frozen apart from bug fixes.

## 7. Trying it today

The online code is exercised by the unit tests, not by the game. With the existing build:

```powershell
ctest --test-dir build/task013-msvc-final -R "classic_online" --output-on-failure
```

(test names follow the CMake test registration `classic_online_protocol`, `classic_online_transport`, `classic_online_match_bridge`; adjust the build directory to yours.) On Linux, `make -j2 check` runs the same core checks without ROMs.

## 8. Safety notes for anyone extending this

- Keep the frame format and the `CMJNLOG1` layout stable. A change to either needs a version bump and a round-trip test.
- A desync means two simulations diverged. Never "repair" it by trusting one side silently; surface `DesyncReport` and stop or resynchronize from an authoritative snapshot.
- The relay forwards inputs and checksums. It must never carry ROM data, private content packs or recordings (see `AGENTS.md`).
- UDP here is unencrypted and unauthenticated beyond endpoint matching. Treat any future public relay as untrusted-network software.
