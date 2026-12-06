# Engine Foundation & Rebirth Modding Architecture

## Plain-English Overview (For Project Owners)

Captain Majid runs **Classic Mode** and **Rebirth Mode** on top of the same core C++17 match simulation (`captain_core`) and shared trilingual (Arabic RTL, English, Japanese) assets. The additive foundation layer described here provides:

1. **Predictable Memory & Zero Frame-Time Allocation Stutter**: Match data across all 34 campaign stages is indexed once per match, while per-frame rendering commands use a fixed scratch buffer that resets in constant time every frame.
2. **Strict Separation Between Classic Rules and Visual Effects**: Visual effects (stadium lighting, point lights, additive particles, weather, camera shake, and Boss-Like Moment auras) live in a read-only presentation layer (`PresentationEcsWorld`) that observes match events without ever changing Classic gameplay math, RNG, or physics. When Classic `Original` mode is active, all Rebirth visual mutations and live supervisory edits are locked out automatically.
3. **Flexible Rendering (`sw` / `gl` / `auto`)**: A pure C++17 software reference renderer (`SoftwareRenderBackend`) guarantees deterministic pixel-accurate rendering on every platform, while `OpenGl33RenderBackend` compiles GLSL 3.30 Core shaders for GPU-accelerated lighting, additive particles, and CRT/NTSC post-processing—falling back seamlessly to software if no OpenGL 3.3 Core context exists.
4. **Live Creator Studio Inspection**: A localhost-only (`127.0.0.1`) JSON-RPC 2.0 supervisory bridge lets Creator Studio inspect live memory watermarks, FPS, and match phase telemetry in real time, and preview Rebirth lighting/weather/boss-moment effects when not locked by Classic `Original` rules.

---

## 1. Memory Arena Architecture

Header: `engine/include/captain/memory_arena.hpp`  
Implementation: `engine/src/memory_arena.cpp`  
Tests: `engine/tests/memory_arena_tests.cpp`

- **`LinearArena`**:
  - Deterministic bump allocator backed by a 64-byte (`kCacheLineBytes = 64`) cache-line-aligned buffer (owning via aligned `::operator new` or wrapping an external non-owning buffer).
  - Supports `allocate`, `allocate_zeroed`, `allocate_array<T>`, `emplace<T>` (trivially destructible types), `allocate_string`, and rollback markers (`save_marker()` / `restore_marker()`).
  - Tracks `ArenaTelemetry`: `capacity_bytes`, `used_bytes`, `peak_bytes`, `allocation_count`, `peak_allocation_count`, `reset_count`, and `failed_allocations`.
- **`FrameScratchArena`**:
  - Per-frame transient arena with `O(1)` `begin_frame()` reset and `end_frame()` watermark recording (`FrameScratchTelemetry`: `frame_index`, `last_frame_bytes`, `peak_frame_bytes`, `frame_overflow_count`), plus `ScopedFrameScratchMarker` RAII scope rollback.
- **`MatchPersistentArena` & 34-Stage `MatchContent` Slice Cache**:
  - `build_stage_slice_cache(const MatchContent&)` atomically indexes all 34 campaign stages (`kMatchStageSliceCount = 34`) inside persistent match memory (`MatchStageSliceCache` + `MatchStageSliceEntry` per stage, storing fixture record slice bytes, `campaign_id`, `loss_destination`, `win_event`, and FNV-1a slice fingerprint). Rolls back atomically via marker if capacity is insufficient.
  - `find_stage_slice(stage)` and `populate_stage_match_content(stage, template_content, out_content)` resolve stage-selected `MatchContent` without mutating the source template.

---

## 2. Data-Oriented SoA Presentation ECS & Simulation Boundary

Header: `engine/include/captain/presentation_ecs.hpp`  
Implementation: `engine/src/presentation_ecs.cpp`  
Tests: `engine/tests/presentation_ecs_tests.cpp`

`PresentationEcsWorld` stores components in cache-contiguous Struct-of-Arrays (SoA) column pools with O(1) swap-and-pop removal:

- `Transform2DPool` (`Transform2D`: `x`, `y`, `scale_x`, `scale_y`, `rotation_rad`, `z_layer`)
- `Velocity2DPool` (`Velocity2D`: `vx`, `vy`, `damping`)
- `SpriteQuadPool` (`SpriteQuad`: `sprite_key_hash`, `width`, `height`, `anchor_x`, `anchor_y`, `tint_rgba`, `team_id`, `flip_x`, `flip_y`, `visible`)
- `ParticleEmitter2DPool` (`ParticleEmitter2D`: `spawn_rate_hz`, `burst_remaining`, `lifetime_sec`, `speed_min`, `speed_max`, `spread_rad`, `size_px`, `color_start_rgba`, `color_end_rgba`, `additive`, `active`)
- `PointLight2DPool` (`PointLight2D`: `offset_x`, `offset_y`, `radius`, `intensity`, `r`, `g`, `b`, `active`)
- `SpotLight2DPool` (`SpotLight2D`: `offset_x`, `offset_y`, `direction_rad`, `cone_half_angle_rad`, `softness`, `range`, `intensity`, `r`, `g`, `b`, `active` — directional stadium floodlight cones)
- `EnvironmentLightingPool` (`EnvironmentLightingState`: `ambient_r/g/b`, `ambient_intensity`, `flash_alpha`, `flash_r/g/b`, `vignette_boost`, `desaturate`)
- `CameraImpulsePool` (`CameraImpulse`: `shake_x`, `shake_y`, `trauma`, `decay_per_sec`, `zoom_bias`)
- `BossMomentAuraPool` (`BossMomentAura`: `active`, `actor_id`, `tier`, `intensity`, `pulse_hz`, `phase_sec`, `radius`, `primary_rgba`, `secondary_rgba`)
- `ParticlePoolSoA`: bounded active particle pool (`kMaxActivePresentationParticles = 1024`)
- `ShockwaveRingPoolSoA`: bounded expanding kick/pass/shot/goal shockwave ring pool (`kMaxActiveShockwaveRings = 32`)
- `StadiumWeatherState`: `StadiumWeatherKind` (`clear`, `stadium_rain`, `dusk_floodlights`, `golden_overdrive`, `stadium_snow`, `dusk_sunset`, `night_championship`) via `apply_weather_effect(kind, intensity, allow_rebirth_fx)`

### Simulation Boundary & Classic `Original` Lockout
- `sync_from_simulation(const MatchRuntimeState&, const std::vector<MatchEvent>&, float dt_sec, bool allow_rebirth_fx)` and `sync_from_step_result(const MatchStepResult&, ...)` accept strictly `const` references and **never mutate** `MatchRuntimeState`, `demo_rng`, `random_memory`, or `ClassicLogicRuleset`.
- When `allow_rebirth_fx == true`, `sync_from_simulation` also drives a dynamic ball-follow glow (`PointLight2D` on `kBallEntityId`) and expanding kick/pass/shot/goal shockwave rings (`ShockwaveRingPoolSoA`).
- When `allow_rebirth_fx == false` (Classic `Original` mode), `EnvironmentLightingState` resets to neutral `(1,1,1,1)`, `CameraImpulse` resets to zero trauma, `BossMomentAura`, `SpotLight2DPool`, `ShockwaveRingPoolSoA`, ball glow, and `StadiumWeatherState` are cleared, and `apply_weather_effect` returns `false`.

---

## 3. Lightweight Render Backends (`SoftwareRenderBackend` & `OpenGl33RenderBackend`)

Header: `engine/include/captain/render_backend.hpp`  
Implementations: `engine/src/render_backend_software.cpp`, `engine/src/render_backend_opengl33.cpp`  
Tests: `engine/tests/render_backend_tests.cpp`

- **`RenderCommandList`**: Frame-scoped command buffer allocated exclusively in `FrameScratchArena` using intrusive `RenderCommandChunk` blocks (`clear`, `draw_rect`, `draw_sprite_quad`, `set_environment_lighting`, `add_point_light`, `add_spot_light`, `draw_particle`, `draw_boss_aura`, `draw_shockwave_ring`, `set_camera_offset`, `set_shader_params`). `populate_render_commands(...)` translates `PresentationEcsWorld` into a `RenderCommandList`.
- **`SoftwareRenderBackend`** (`IRenderBackend`):
  - Wraps `ClassicRgbaSurface`, executes base geometry (including shockwave rings), applies software 2D ambient tint, radial `PointLight2D` accumulation (up to `kMaxGpuPointLights = 16`), directional `SpotLight2D` floodlight cones (up to `kMaxGpuSpotLights = 8`), desaturation/vignette/flash, additive and alpha-blended particles, and `apply_software_postprocess_rgba` when a non-crisp `ClassicShaderPreset` is active.
- **`OpenGl33RenderBackend`** (`IRenderBackend`):
  - Zero Vulkan SDK dependency. Probes an active OpenGL 3.3 Core context via `probe_current_gl33_table(...)` (or accepts an explicit `Gl33FunctionTable`).
  - Compiles three `#version 330 core` pipelines:
    1. **2D Ambient, Multi-Point-Light & Directional SpotLight2D Cone Pass** (`emit_glsl_330_lighting_vertex_shader` / `emit_glsl_330_lighting_fragment_shader`) rendering into `lit_fbo_` (`lit_texture_`).
    2. **Additive Particle Pass** (`emit_glsl_330_particle_vertex_shader` / `emit_glsl_330_particle_fragment_shader`) using `GL_PROGRAM_POINT_SIZE` and `GL_SRC_ALPHA, GL_ONE` additive blending into `lit_fbo_`.
    3. **Shader Preset / Sandboxed Custom `.glsl` Post-Process Pass** (`emit_glsl_330_vertex_shader` / `emit_glsl_330_fragment_shader(preset)` or `set_custom_fragment_shader(glsl_source, err)`) into `post_fbo_`, with `glReadPixels` readback and `glGetError()` check.
  - **Custom `.glsl` Sandboxing & Rollback**: `validate_sandboxed_glsl_330_fragment_shader(...)` enforces `<= 64 KiB`, `<= 1024` lines, `#version 330 core`, and forbids `#include`, `#extension`, `image*`, `atomic*`, `shared`, `buffer`, `subroutine`, `gl_FragDepth`, and `__`. Any GL compile failure rolls back cleanly to the built-in post-process shader (`custom_shader_rollback_count()`) without crashing or dropping the GL context.
  - **Graceful Software Fallback**: If no OpenGL 3.3 Core context is available or core pipeline compilation/FBO setup fails, automatically delegates to an owned `SoftwareRenderBackend` (`capabilities().fell_back_to_software == true`).

### Unified Host Adapter (`ClassicHostFoundationRuntime`)

Header: `engine/include/captain/classic_host_foundation_runtime.hpp`  
Implementation: `engine/src/classic_host_foundation_runtime.cpp`  
Tests: `engine/tests/classic_host_foundation_runtime_tests.cpp`

- Combines `MatchPersistentArena`, `FrameScratchArena`, `PresentationEcsWorld`, `IRenderBackend`, `SupervisoryBridge`, and `boss_moment_bindings` behind `initialize`, `begin_frame`, `end_frame`, `cache_match_content`, `resolve_cached_stage_content`, `consume_match_step`, `poll_supervisory`, `render_fx_and_lighting`, `trigger_boss_moment_archetype`, and `trigger_weather_effect`.
- CLI parsing helpers (`parse_classic_foundation_cli_args` / `parse_classic_foundation_cli_tokens`) handle `--supervisory-port <0..65535>` and `--renderer sw|gl|auto`, defaulting to `sw` with zero pixel distortion when crisp shader and no FX are active (`--render-check` invariant).

---

## 4. Script VM Boss-Moment Registers & Showcase Kit

Header: `engine/include/captain/boss_moment_bindings.hpp`  
Tests: `engine/tests/boss_moment_bindings_tests.cpp`  
Showcase Kit: `examples/rebirth_showcase_kit/`

Compatible with `captain::agy::ScriptHookRegistry` (`classic_agy_script_vm.hpp`). `boss_moment_script_schema()` defines 23 lexicographically ordered variables:

- **Read-Only Simulation Inputs (`writable = false`)**:
  - `sim_actor_id` (`integer`, `0..255`)
  - `sim_ball_x` (`integer`, `0..255`)
  - `sim_ball_y` (`integer`, `0..255`)
  - `sim_clock` (`integer`, `0..9999`)
  - `sim_is_boss_stage` (`boolean`, `0..1`)
  - `sim_is_duel` (`boolean`, `0..1`)
  - `sim_is_special_shot` (`boolean`, `0..1`)
  - `sim_score_diff` (`integer`, `-99..99`)
- **Writable Presentation Outputs (`writable = true`)**:
  - `boss_ambient_intensity_bp` (`basis_points`, `1000..20000`, default `10000`)
  - `boss_ambient_tint_r_bp`, `boss_ambient_tint_g_bp`, `boss_ambient_tint_b_bp` (`basis_points`, `0..20000`, default `10000`)
  - `boss_aura_active` (`boolean`, `0..1`)
  - `boss_aura_intensity_bp` (`basis_points`, `0..30000`)
  - `boss_aura_radius_px` (`integer`, `8..256`, default `32`)
  - `boss_aura_tier` (`integer`, `0..5`)
  - `boss_burst_particles` (`integer`, `0..256`)
  - `boss_camera_trauma_bp` (`basis_points`, `0..10000`)
  - `boss_camera_zoom_bias_bp` (`basis_points`, `-5000..5000`)
  - `boss_flash_alpha_bp` (`basis_points`, `0..10000`)
  - `boss_point_light_intensity_bp` (`basis_points`, `0..30000`)
  - `boss_point_light_radius_px` (`integer`, `8..256`, default `48`)
  - `boss_vignette_boost_bp` (`basis_points`, `0..10000`)

### Built-in Boss-Moment & Weather Archetypes (`BossMomentArchetype`)
1. `overdrive_aura` — Golden aura + warm overdrive lighting + burst particles (`golden_overdrive` weather)
2. `floodlight_surge` — High-intensity cool stadium floodlight flare (`dusk_floodlights` weather)
3. `keeper_iron_wall` — Cyan defensive shockwave aura + high camera trauma
4. `stadium_rain` — Night rain streaks + cool desaturated stadium ambient (`stadium_rain` weather)
5. `stadium_snow` — Winter stadium snow flurries + cool ambient (`stadium_snow` weather)
6. `dusk_sunset` — Warm amber sunset ambient + 2 directional stadium floodlight cones (`dusk_sunset` weather)
7. `night_championship` — Deep championship night ambient + 4 directional corner floodlight cones (`night_championship` weather)

Each archetype includes trilingual EN / AR (RTL) / JA `BossMomentBannerText` metadata (`ar_is_rtl = true`) and is locked out unless `allow_rebirth_fx == true`. `BossEventRuleDispatcher` (`BossEventRule`: `event_kind`, `min_intensity_x100`, `cooldown_frames`, `once_per_half`, `archetype`, `weather_override`, `camera_trauma_boost`, loaded from data-driven `boss_events.json` via `parse_boss_event_rules_json`) dispatches `SimPresentationEvent` transitions directly into `BossMomentArchetype` presentations with **0** heap allocations per frame and zero triggers when `original_rules_locked == true`. See `examples/rebirth_showcase_kit/` (`manifest.json`, `boss_events.json`, `scripts.json`, `triggers.json`, `story_pack.json`, `shader_preset.json`, `shaders/night_stadium_bloom.glsl`, `rules.json`, `roster_override.json`) for a validated zero-ROM bundle showcasing `night_championship`, `stadium_snow`, `dusk_sunset`, `SpotLight2D`, and sandboxed GLSL 330 bloom.

---

## 5. Localhost JSON-RPC 2.0 Supervisory Bridge Protocol

Header: `engine/include/captain/supervisory_bridge.hpp`  
Implementation: `engine/src/supervisory_bridge.cpp`  
Tests: `engine/tests/supervisory_bridge_tests.cpp`  
Stress/Fuzz Suite: `engine/tests/foundation_benchmark_tests.cpp`

- **Transport**: Non-blocking TCP bound strictly to `127.0.0.1:<port>` (`INADDR_LOOPBACK`), newline-delimited (`\n`) UTF-8 JSON-RPC 2.0 objects (`kMaxSupervisoryLineBytes = 65536`, max `8` concurrent clients).
- **Read-Only Telemetry & Introspection Methods (14 always-permitted methods + 2 subscription controls)**:
  - `ping` -> `{"pong":true,"protocol_version":1,"original_rules_locked":<bool>}`
  - `get_telemetry` -> snapshot containing `frame_index`, `fps`, `match_phase`, `match_phase_id`, `match_clock`, `home_goals`, `away_goals`, `original_rules_locked`, `active_backend`, `active_shader`, `arenas` (`frame_scratch`, `match_persistent`, `cached_stage_slices`), `arena_telemetry` (`scratch_peak_bytes`, `scratch_capacity_bytes`, `scratch_high_water_pct`, `match_arena_used_bytes`, `match_arena_capacity_bytes`, `match_arena_peak_bytes`, `overflow_count`, `frame_budget_overrun_count`, `peak_lights`, `peak_particles`, `peak_shockwaves`, `peak_auras`, `replay_fx_capacity`, `total_events_dispatched`, `pool_eviction_count`, `fx_scene_digest`), `ecs` (`transforms`, `point_lights`, `spot_lights`, `emitters`, `particles`, `boss_auras`, `shockwave_rings`), `profiler` (`sim_us`, `ecs_us`, `render_us`, `audio_us`, `frame_total_us`, `avg_frame_us`, `min_frame_us`, `max_frame_us`, `p95_frame_us`, `p99_frame_us`, `within_60hz_budget_pct`, `frame_budget_overrun_count`, `sample_count`, `frame_history_us`), `hot_reload` (`attached`, `pack_id`, `generation`, `rollback_count`, `dry_run_passed_count`, `dry_run_rejected_count`, `poll_count`, `reload_count`, `last_error`), `custom_shader` (`active`, `path`, `rollback_count`, `validation_ok`, `last_error`), `recent_sim_events` (`total_emitted`, `last_step_sequence`, `last_step_count`, `counts_by_kind`, `recent`), `script_hooks` (`rules_loaded`, `triggers_fired`, `last_triggered_archetype`, `last_event_kind`, `last_triggered_pitch_zone`), `rule_diagnostics` (`rule_fire_count`, `total_rule_fires`, `suppressed_cooldown_count`, `priority_preempt_count`, `zone_filtered_skips`, `last_fired_rule_id`, `last_fired_rule_priority`, `last_triggered_zone_priority`), `stage_cache` (`populated_stage_count`, `cache_hits`, `cache_misses`, `stage_switches`, `has_active_stage`, `active_stage_id`), `weather_blend_pct` (`0..100`), `tension_scalar` (`1.0..1.35`), `render_layers` (`lights`, `particles`, `shockwaves`, `weather`, `custom_shader`), and `shader_uniforms` (`bloom_boost`, `vignette_strength`, `grade_warmth`).
  - `get_event_trace` (`{"since_sequence"?: <u32>}`) -> returns fixed-ring `SimPresentationEvent` timeline history (`since_sequence`, `total_emitted`, `returned_count`, `events`: `[{"sequence", "kind", "norm_x", "norm_y", "intensity", "team_side", "actor_id"}]`, plus `script_hooks` and zero-alloc `rule_diagnostics`: `total_rule_fires`, `suppressed_cooldown_count`, `priority_preempt_count`, `zone_filtered_skips`, `last_fired_rule_id`, `last_fired_rule_priority`, `per_rule_fires`, all zeroed in Classic Original). Always allowed in Original & Rebirth modes.
  - `get_replay_fx_keyframes` (`{"since_sequence"?: <u32>}`) -> returns fixed-ring (`<= 128`) deterministic `ReplayFxKeyframe` scrubbing snapshots (`step_sequence`, `period_progress_pct`, `weather`, `boss_archetype`, `wind_x`, `camera_trauma`, `ball_x`, `ball_y`, `custom_glsl_active`, `reasons`) captured by `MatchReplayFxRecorder` on weather changes, Boss-Moment triggers, custom GLSL reloads, and major `SimPresentationEvent`s (strictly 0 recorded in Classic Original). Always allowed read-only in Original & Rebirth modes.
  - `inspect_ecs_entities` -> returns live `PresentationEcsWorld` active entity state (`point_lights[]`, `spot_lights[]`, `boss_auras[]` with `entity_id`, `attached_player_id`, `(x, y)`, `intensity`, plus `shockwave_count`, `particle_count`, `camera_override_active`). Always allowed read-only in Original & Rebirth modes.
  - `get_ecs_entity_summary` -> returns bounded read-only ECS diagnostics (`light_slots` capped at `16` point / `8` spot active slots, `emitters` player-attachment counts + IDs, `occupancy_pct` for particles/shockwaves/auras/lights, `counts`, `render_layers`, `replay_fx_capacity`, `fx_scene_digest`, `custom_glsl_active`, `weather_preset_id`, `camera_zoom`, `shader_uniforms`, `script_hooks`, `rule_diagnostics` with `rule_fire_count`/`suppressed_cooldown_count`/`priority_preempt_count`/`last_fired_rule_id`/`last_fired_rule_priority`/`last_triggered_zone_priority`, `stage_cache` (`populated_stage_count`/`cache_hits`/`cache_misses`/`stage_switches`/`has_active_stage`/`active_stage_id`), and `hot_reload` (`attached`/`pack_id`/`generation`/`poll_count`/`reload_count`/`rollback_count`/`last_error`); `-32602` on unexpected params; Rebirth counters/flags zeroed and `camera_zoom` reset to `1.0` in Classic Original). Always allowed read-only in Original & Rebirth modes.
  - `get_active_shader_uniforms` -> returns live built-in uniform & grading introspection snapshot (`u_time_sec`, `u_ball_uv`, `u_camera_shake`, `u_boss_intensity`, `u_bloom_boost`, `u_vignette_strength`, `u_grade_warmth`, `chromatic_pulse`, `contrast_boost`, `lighting_schedule_progress_pct`, `tension_scalar`, `active_emitter_count`). Always allowed read-only in Original & Rebirth modes.
  - `list_emitter_profiles` -> returns loaded `ParticleEmitterProfile` metadata (`id`, `emit_rate`, `burst_count`, `speed_min`, `speed_max`, `gravity`, `lifetime_frames`, `size_px`, `additive`). Always allowed read-only in Original & Rebirth modes.
  - `list_pitch_zones` -> returns active `PitchTriggerZone` spatial level triggers (`id`, `min_x`, `max_x`, `min_y`, `max_y`, `require_possession`, `cooldown_frames`, `archetype`, `emitter_id`, `enabled`). Always allowed read-only in Original & Rebirth modes.
  - `export_fx_scene` / `export_fx_scene_json` -> exports the live scene configuration (`rules`, `lighting_schedule`, `particle_emitters`, `pitch_zones`, `weather`, `environment`, `shader_uniforms`) plus zero-alloc 64-bit FNV-1a `fx_scene_digest` (`"%016llx"`) as deterministic `boss_events.json` (`{"schema_version": 1, "dispatcher_attached": <bool>, "ecs_attached": <bool>, "fx_scene_digest": "...", "json": "..."}`) that round-trips cleanly back through `parse_boss_event_rules_json`. Always allowed read-only in Original & Rebirth modes.
  - `diff_fx_scene` (`{"scene_json": "<exported fx scene JSON>"}`, alias `"json"`) -> read-only candidate scene inspector allowed in both Original & Rebirth modes with zero mutation; validates candidate JSON & sandboxed custom GLSL via the same parser as `import_fx_scene_json` (`-32602` on invalid JSON/schema/unknown params) and reports `digest_match`, `live_digest`, `candidate_digest`, `rules_changed`, `emitters_changed`, `zones_changed`, `weather_changed`, `shader_changed`, `uniforms_changed`, `lights_changed`, `camera_changed`, `render_layers_changed`, `lighting_schedule_changed`, and `environment_changed`.
  - `get_foundation_manifest` -> returns read-only engine capacities (`scratch_capacity_bytes`, `match_arena_capacity_bytes`, `max_point_lights`, `max_spot_lights`, `max_particles`, `max_boss_event_rules`, `max_pitch_trigger_zones`, `max_lighting_keyframes`, `replay_fx_capacity`, `rule_count`, `required_zone_rule_count`, `dry_run_passed_count`, `dry_run_rejected_count`, `pool_caps` `{point_lights, spot_lights, particles, shockwaves, auras, emitters, trigger_zones, boss_rules}`, `supported_weather`, `available_weather_presets`, `available_render_layer_presets`, `supported_archetypes`, `supported_shader_uniforms`, `sandbox_shader_uniforms`, `supported_event_kinds`). Always allowed in Original & Rebirth modes.
  - `subscribe_telemetry` (`{"interval_frames": 1..600}`) -> streams `{"jsonrpc":"2.0","method":"telemetry.frame","params":{...}}` notifications with the same snapshot schema.
  - `unsubscribe_telemetry` -> stops streaming notifications.
  - `export_replay_fx` / `export_replay_fx_json` (`{"since_sequence"?: <u64>, "limit"?: <1..128>, "min_frame"?: <u64>, "max_frame"?: <u64>, "kind"?: "all"|"weather_change"|"boss_moment"|"custom_glsl_reload"|"major_sim_event"}`): Always-allowed read-only export formatting the active `MatchReplayFxRecorder` keyframe buffer via `serialize_replay_fx_keyframes_json_filtered(...)` into deterministic JSON (`{"schema_version":1,"recorder_attached":bool,"keyframe_count":...,"total_buffered":...,"replay_fx_capacity":128,"json":"..."}`; supports lossless incremental `since_sequence` cursor pagination across bounded `limit` pages alongside `[min_frame, max_frame]` / `kind` filters and remains invariant across rejected reloads; `-32602` on negative/non-integer values, `min_frame > max_frame`, out-of-range `limit`, invalid `kind`, or unknown keys).
  - `list_mod_shaders`: Always-allowed read-only shader preset catalog enumerating `.glsl` files in the active mod pack's `shaders/` directory via `discover_validated_mod_shaders(...)` with sandbox validation flags (`{"mod_pack_active":bool,"shaders":[{"name":...,"path":...,"valid":bool,"error":...}]}`; `-32602` on parameters).
- **Hot-Reload Method**:
  - `reload_mod_pack` (`{"path"?: "<dir-or-manifest>", "force"?: <bool>, "dry_run"?: <bool>}`): Atomically validates & reloads the active or switches to a target mod pack root (including `boss_events.json` rules/emitters/zones/`shader_uniforms`/scene overrides and sandboxed `.glsl` shaders, rejecting `while`/`do`/`#include`/syntax/out-of-range bounds cleanly), returning `{"reloaded":<bool>,"rolled_back":<bool>,"affects_rules":<bool>,"generation":<u64>,"pack_id":"...","path":"...","error":"...","deltas":[...]}`. On validation failure, **all** live state (`active_shader`, `shader_uniforms`, `BossEventRule` set, `PresentationEcsWorld`, `fx_scene_digest`) stays byte-for-byte unchanged (`rolled_back: true`) and recovers cleanly once a valid pack is restored. When `"dry_run": true`, validates without mutating active pack, `generation`, `rollback_count`, or pending commands (`-32602` on validation failure). Locked out with `-32001` **only** when `original_rules_locked == true && affects_rules == true` (presentation-only shader/story/audio/sprite reloads remain allowed; read-only telemetry always stays allowed).
- **Live Presentation Mutation Methods (locked out with `-32001` when `original_rules_locked == true`)**:
  - `set_environment_lighting`: `ambient_r`, `ambient_g`, `ambient_b`, `ambient_intensity`, `flash_alpha`, `flash_r`, `flash_g`, `flash_b`, `vignette_boost`, `desaturate`, `chromatic_pulse`, `contrast_boost`
  - `spawn_point_light`: `entity_id`, `x`, `y`, `radius`, `intensity`, `r`, `g`, `b`, `active`
  - `clear_point_lights`
  - `set_spot_light` / `spawn_spot_light`: `entity_id`, `x`, `y`, `direction_rad`, `cone_half_angle_rad`, `softness`, `range`, `intensity`, `r`, `g`, `b`, `active`, optional `"dry_run": <bool>` (`{"ok":true,"accepted":false,"dry_run":true,...}` without mutating ECS or queueing commands; `-32602` on invalid/unknown params, `-32001` in Classic Original)
  - `spawn_point_light` / `clear_point_lights` / `clear_spot_lights`: spawn/clear dynamic lights with optional `"dry_run": <bool>` (`-32602` on invalid params, `-32001` in Classic Original)
  - `set_camera_override` / `set_camera_director`: `zoom` or `camera_zoom` (`0.85..1.50`), `pan_x` (`-64..64`), `pan_y` (`-64..64`), optional `"dry_run": <bool>` (`-32602` on NaN/Inf/out-of-range/conflicting/unknown params, `-32001` in Classic Original); `CameraImpulse` trauma (`0..1`) & shake (`[-16..16]`) remain clamped across step decay (`camera_zoom_bias` bounded `[0.75..1.75]`).
  - `clear_camera_override`: clears any active supervisory camera override back to neutral zoom/pan (`1.0 / 0.0 / 0.0`), with optional `"dry_run": <bool>`
  - `reset_fx_scene`: atomically clears lights, weather, particles, shockwaves, camera overrides, render-layer masks, `shader_uniforms`, and custom GLSL shader back to clean Rebirth baseline (`-32001` locked in Classic Original), with optional `"dry_run": <bool>`
  - `set_render_layers`: toggles modular presentation render-layer visibility via optional `"preset"` (`full` | `lights_only` | `clean_fx` | `particles_only` parsed by `parse_render_layer_preset`) and/or explicit boolean flags (`lights`, `particles`, `shockwaves`, `weather`, `custom_shader`; partial updates preserve omitted layers; optional `"dry_run": <bool>`; `-32602` on empty/invalid preset/params; `-32001` locked in Classic Original)
  - `set_shader_uniforms`: bounded live GLSL/backend shader tuning (`bloom_boost` `[0..2]`, `vignette_strength` `[0..1]`, `grade_warmth` `[-1..1]`, optional `"dry_run": <bool>`; partial updates keep omitted knobs; bound cleanly via `u_bloom_boost` / `u_vignette_strength` / `u_grade_warmth` and hashed into `fx_scene_digest`; `-32602` on NaN/Inf/out-of-range/empty, `-32001` locked in Classic Original)
  - `reset_profiler_metrics`: resets rolling `FrameProfiler` min/max/P95/P99 windows and ECS peak/eviction counters (`peak_lights`, `peak_particles`, `peak_shockwaves`, `peak_auras`, `total_events_dispatched`, `pool_eviction_count`; optional `"dry_run": <bool>`; `-32602` on unknown params; `-32001` locked in Classic Original)
  - `set_weather` / `trigger_weather`: `weather` (`clear`, `stadium_rain`, `dusk_floodlights`, `golden_overdrive`, `stadium_snow`, `dusk_sunset`, `night_championship`, `fog_derby`), `intensity` (`0..1`), optional `"dry_run": <bool>` (`-32602` on invalid/unknown params, `-32001` in Classic Original)
  - `set_environment_lighting`: `ambient_r`/`g`/`b`/`intensity`, `flash_alpha`/`r`/`g`/`b`, `vignette_boost`, `desaturate`, `chromatic_pulse`, `contrast_boost`, optional `"dry_run": <bool>` (`-32602` on invalid params, `-32001` in Classic Original)
  - `trigger_particle_burst`: `x`, `y`, `count` (`1..256`), `lifetime_sec`, `speed_min`, `speed_max`, `size_px`, `color_start_rgba`, `color_end_rgba`, `additive`, optional `"dry_run": <bool>`
  - `trigger_emitter` / `trigger_particle_emitter`: `id` or `emitter_id` (loaded from `boss_events.json` `particle_emitters`), optional `x`, `y` (`0..255` pitch coords on `trigger_emitter`, `-4096..4096` on `trigger_particle_emitter`), `intensity` (`0.1..4.0`, default `1.0` preserving profile defaults), `attached_player_id` (`0..21`), optional `"dry_run": <bool>` (`-32602` on invalid type/range, `-32001` locked in Classic Original)
  - `set_pitch_zone` / `add_pitch_zone`: upserts a spatial `PitchTriggerZone` (`id`, `min_x`, `max_x`, `min_y`, `max_y` in `0..255`, `archetype`, optional `require_possession`, `cooldown_frames`, `emitter_id`, `priority` `-1000..1000`, `enabled`, `"dry_run"`; max `8`)
  - `clear_pitch_zones`: removes all active `PitchTriggerZone` entries, with optional `"dry_run": <bool>` (`-32001` locked in Classic Original)
  - `import_fx_scene_json`: atomically parses & validates `{"json": "<boss_events_json_string>", "dry_run"?: <bool>}` (`<= 64 KiB`) via `parse_boss_event_rules_json` (plus optional `lights`, `camera_director`, `render_layers`, and sandbox-validated `custom_shader`), replacing rules, emitters, lighting schedule, pitch zones, and scene presentation overrides; when `"dry_run": true`, validates atomically and returns `{"ok":true,"accepted":false,"dry_run":true,"rules_count":...,"would_apply_lights":...,"shader_valid":true}` without mutating ECS/weather/lights/shader or `fx_scene_digest` (`-32602` on any malformed/out-of-bounds field; `-32001` locked in Classic Original).
  - `set_shader_preset`: `preset` (`crisp_pixel`, `crt_scanlines`, `crt_aperture_grille`, `ntsc_warm`, `lcd_handheld`) plus optional numeric overrides and `"dry_run": <bool>`
  - `set_custom_shader`: `source` (inline GLSL 330 fragment source), `path` (`.glsl` file path <= 64 KiB), or `shader_name` (validated shader name from `list_mod_shaders` loaded atomically via `load_validated_mod_shader_by_name`), plus optional `"dry_run": <bool>` to validate without mutating active shader or `rollback_count`; sandbox-validated (`validate_sandboxed_glsl_330_fragment_shader`) with automatic rollback and telemetry reporting under `custom_shader` (`-32001` locked in Classic Original, `-32602` on missing/invalid/path-traversal name)
  - `clear_custom_shader`: Clears any active custom GLSL fragment shader and restores the active `ClassicShaderPreset`, with optional `"dry_run": <bool>`
  - `trigger_boss_moment`: `archetype` (`overdrive_aura`, `floodlight_surge`, `keeper_iron_wall`, `stadium_rain`, `stadium_snow`, `dusk_sunset`, `night_championship`), optional `entity_id` and `"dry_run": <bool>`; returns `{"accepted":true,"archetype":"...","banner":{"en":"...","ar":"...","ja":"...","ar_is_rtl":true}}`
- **Standard JSON-RPC 2.0 Error Codes**: `-32700` (Parse error), `-32600` (Invalid Request), `-32601` (Method not found), `-32602` (Invalid params), `-32001` (Locked out in Classic `Original` gameplay rules mode).

---

## 6. Live Mod Hot-Reload Watcher & Microsecond Frame-Time Profiler

Header: `engine/include/captain/hot_reload_watcher.hpp`  
Implementation: `engine/src/hot_reload_watcher.cpp`  
Tests: `engine/tests/hot_reload_watcher_tests.cpp`

- **`HotReloadWatcher`**:
  - Deterministic polling watcher tracking `mtime_ns` + `file_size` + 64-bit `FNV-1a` content hash across `manifest.json`, `scripts.json`, `boss_events.json`, `triggers.json`, `story_pack.json`, `shader_preset.json`, `shaders/*.glsl`, `roster_override.json`, `rules.json`, audio manifests/WAV assets, and sprite manifests.
  - Rejects symlinks, path traversal (`..`), and forbidden ROM/patch/save extensions (`validate_relative_mod_path`, `is_forbidden_pack_extension`, `resolve_safe_classic_mod_asset_path`).
  - Batches rapid consecutive file saves under a deterministic millisecond debounce window (`HotReloadWatcherConfig::debounce_ms`, default `150` ms) and performs atomic validation into `std::shared_ptr<const ValidatedModPackSnapshot>`: if any file in the batch fails parsing/validation, `last_good_` stays active (`rolled_back == true`, `rollback_count++`) with zero crash or partial state mutation.
  - Exposes `poll_if_due(now_ms, poll_interval_ms, force, original_rules_locked, out_result)` (wired into `ClassicHostFoundationRuntime::tick` / `end_frame` with a `250` ms default watch cadence) so intra-interval game frames execute with zero filesystem I/O and zero heap allocations while pending debounces complete promptly.
- **`FrameProfiler` & `ArenaBudgetSnapshot`**:
  - `FrameProfiler` tracks per-phase microsecond timings (`sim_us`, `ecs_us`, `render_us`, `audio_us`, `frame_total_us`) using `std::chrono::steady_clock` plus host-supplied phase overrides, maintaining a 120-frame rolling ring buffer (`kFrameProfilerHistoryCapacity = 120`) with exact rolling mean (`avg_frame_us`), rolling minimum/maximum (`min_frame_us`, `max_frame_us`), nearest-rank 95th/99th percentiles (`p95_frame_us`, `p99_frame_us`), rolling 60 Hz budget compliance (`within_60hz_budget_pct`), and 60 Hz budget overrun count (`frame_total_us > 16667`, `kFrameBudget60HzUs`).
  - `make_arena_budget_snapshot(...)` + `PresentationEcsWorld::budget_metrics()` + `compute_fx_scene_digest(...)` emit fixed-size `ArenaBudgetSnapshot` (`scratch_peak_bytes`, `scratch_capacity_bytes`, `scratch_high_water_pct`, `match_arena_used_bytes`, `match_arena_capacity_bytes`, `match_arena_peak_bytes`, `overflow_count`, `frame_budget_overrun_count`, `peak_lights`, `peak_particles`, `peak_shockwaves`, `peak_auras`, `total_events_dispatched`, `fx_scene_digest`) streamed as `arena_telemetry` inside `get_telemetry` and `telemetry.frame` with zero steady-state heap allocations (strictly neutral baseline in Classic Original).

---

## 7. Zero-Allocation Simulation Presentation Event Bus

Header: `engine/include/captain/sim_presentation_events.hpp`  
Implementation: `engine/src/sim_presentation_events.cpp`  
Tests: `engine/tests/sim_presentation_events_tests.cpp`

- **`SimPresentationEventBus`**:
  - Strictly read-only, heap-allocation-free fixed ring buffer (`kSimEventRingCapacity = 64`, `kMaxSimEventsPerStep = 16`, `std::array` only; **0** heap allocations across `10,000` event frames).
  - Detects transitions from `MatchRuntimeState` + `MatchStepResult` without mutating simulation bytes: `ball_kick`, `special_shot_launch`, `goal_scored`, `keeper_save_or_deflect`, `tackle_duel_impact`, `halftime_or_fulltime_whistle`, and `pk_shot_launch`.
  - Records pitch-to-viewport normalized `(norm_x, norm_y)`, NES `256x240` `(canvas_x, canvas_y)`, signed velocity `(vel_x, vel_y)`, `actor_id`, `team_side`, `intensity`, `source_phase_id`, and `step_sequence`.
  - Emits **zero** events and triggers **zero** ECS/light/particle/camera mutations when `original_rules_locked == true` (Classic Original).

---

## 8. Safe Built-In Uniforms for Sandboxed Custom `.glsl` Shaders

`OpenGl33RenderBackend` exposes four read-only built-in uniforms (`glGetUniformLocation` cached at program link; safely skipped if `-1`) plus three optional live tuning uniforms to sandboxed `#version 330 core` post-process fragment shaders (sandbox rejects `while` / `do` unbounded loops, `#include`, `#extension`, image/compute/buffer constructs):
- `u_time_sec` (`float`): Monotonic presentation time in seconds (`sync_count / 60.0`).
- `u_ball_uv` (`vec2`): Normalized OpenGL texture UV `(x / 256.0, 1.0 - y / 240.0)` matching `vTexCoord`.
- `u_camera_shake` (`vec2`): Active horizontal/vertical camera shake offset in pixels.
- `u_boss_intensity` (`float`, `0..1`): Normalized intensity peak of active Boss Aura / flash beats.
- `u_bloom_boost` (`float`, `0..2`, default `0.0`): Optional live bloom multiplier from `ShaderUniformTuning`.
- `u_vignette_strength` (`float`, `0..1`, default `0.0`): Optional live edge vignette intensity boost.
- `u_grade_warmth` (`float`, `-1..1`, default `0.0`): Optional warm/cool color grading bias.

Curated showcase presets under `examples/rebirth_showcase_kit/shaders/` (discovered lexicographically by `list_mod_shaders`, while `shader_preset.json` keeps `night_stadium_bloom.glsl` as the default, each wiring optional `u_bloom_boost`, `u_vignette_strength`, and `u_grade_warmth` while preserving identical default output at `0.0`):
1. `shaders/night_stadium_bloom.glsl` — cool night floodlight bloom + ball-aura rim highlight.
2. `shaders/retro_scanlines_vignette.glsl` — crisp phosphor scanlines + warm vignette.
3. `shaders/stadium_golden_hour.glsl` — warm dusk sunlight rim lighting + soft stadium horizon flare.

All Track 3 foundation headers, sources (`engine/include/captain/*.hpp`, `engine/src/*.cpp`), and 9 foundation test targets are synced identically across `CMakeLists.txt` and `Makefile`, guarding Win32-only symbols (`#ifdef _WIN32`, `#define NOMINMAX`, `#if defined(_MSC_VER)`) cleanly for POSIX + Windows builds.

---

## 9. Match Lighting Schedule, Wind Weather Drift & Host Camera Getters

- **`LightingSchedule` (`lighting_schedule`), `ParticleEmitterProfile` (`particle_emitters`), & `PitchTriggerZone` (`pitch_zones` in `boss_events.json`)**: Optional fixed-capacity arrays (`<= 8` `LightingKeyframe` entries with `progress_pct` `0..100` in non-decreasing JSON order; `LightingSchedule::sample` and `set_lighting_schedule` stably normalize/sort C++ keyframes, clamp `0..100%`, sanitize non-finite inputs, and enforce 0 heap allocations; `<= 8` `ParticleEmitterProfile` presets with `emit_rate`, `burst_count`, `speed_min..max`, `spread_half_angle_rad`, `gravity`, `lifetime_frames`, `size_px`, hex `#RRGGBBAA` colors, `additive`; `<= 8` NES `0..255` bounding-box `PitchTriggerZone` triggers with `require_possession`, `cooldown_frames`, `archetype`, optional `emitter_id`) parsed atomically alongside `rules` by `parse_boss_event_rules_json` / `HotReloadWatcher` (`kMaxPitchTriggerZones = 8`) and evaluated inside `consume_match_step`. Strictly bypassed when `original_rules_locked == true`.
- **Smooth Weather Cross-Fade & Directional Wind-Field Drift**: `apply_weather_effect` blends `ambient_r/g/b/intensity`, `desaturate`, `vignette_boost`, and `wind_x`/`wind_y` smoothly across all 8 presets (`clear`, `stadium_rain`, `dusk_floodlights`, `golden_overdrive`, `stadium_snow`, `dusk_sunset`, `night_championship`, `fog_derby`) over a deterministic ~30-frame (`0.5s`) smoothstep envelope (`WeatherCrossFadeState`, 0 heap allocs, supports overlapping transitions cleanly, instant identity bypass in Classic Original), while `stadium_snow`, `stadium_rain`, and `fog_derby` particles apply deterministic directional `wind_x`/`wind_y` drift plus subtle snow flutter in `PresentationEcsWorld::step_presentation`.
- **Match-Tension Modulator & Audio/Cut-In Reactive Pulse**: `sync_from_simulation` derives a smooth read-only `tension_scalar` (`1.0..1.35`, strictly `1.0` in Classic Original) from clock urgency, close score, and carrier stamina to scale shockwaves and spotlight pulses, while `trigger_audio_cutin_pulse(intensity, team_side, player_x, player_y)` emits zero-alloc rim flash (`<= 0.08`), transient carrier `PointLight2D`, and subtle `camera_trauma` (`<= 0.16`) on Duel Cut-In / save / voice-dub beats (strictly bypassed when `original_rules_locked == true`).
- **Modular Render Layer Mask (`RenderLayerMask`) & Conditional Comeback Rules (`BossEventRule`)**: `PresentationEcsWorld` maintains `RenderLayerMask` (`lights`, `particles`, `shockwaves`, `weather`, `custom_shader`, default all `true`, strictly all `true` when `original_rules_locked == true` and reset by `reset_fx_scene`) honored inside `populate_render_commands` and `OpenGl33RenderBackend::execute` (preserving compiled custom shaders across `false -> true` toggles). `BossEventRule` supports optional `"id"`, `"min_clock"`/`"max_clock"` (`-128..255`), `"min_score_diff"`/`"max_score_diff"` (`-99..99`), and optional `"required_zone"` (`0..31` chars matching an active `PitchTriggerZone` ID) match-state predicates evaluated with zero heap allocations inside `consume_match_step` (`zone_filtered_skips`, `total_rule_fires`, `last_fired_rule_id`, and `per_rule_fires` exposed read-only inside `get_event_trace`).
- **`BossEventRule` Priority, Cooldowns, Period Reset & Universal `dry_run: true` Parity**: Both `BossEventRule` and `PitchTriggerZone` support optional `"priority"` (`-1000..1000`, default `0`), stably ordering overlapping evaluations with zero heap allocations so higher-priority rules/zones deterministically win `out_banner`, `last_fired_rule_id`, `last_triggered_pitch_zone`, and `weather_override`; halftime/extra-time/whistle `reset_half_latches()` cleanly re-arms `zone_inside_` and cooldown timers across sticky period buckets (`1H -> 2H -> ET1 -> ET2 -> PK`), and `upsert_pitch_zone` rejects inverted bounds (`min_x > max_x` or `min_y > max_y`). All 22 mutation JSON-RPC methods support `"dry_run": true` atomic non-mutation parity.
- **POD ABI & Fixed-Size Telemetry Guarantees**: `ArenaBudgetSnapshot` (`<= 128B`), `MatchStageCacheTelemetry` (`<= 64B`), `BossScriptHooksTelemetry` (`<= 512B`), `SpotLight2D` (`<= 64B`), `LightingSchedule` (`<= 256B`), `ShaderUniformMorphState` (`<= 48B`), `ShaderUniformMorphSummary` (`<= 16B`), `AmbientLightRigPreset` (`<= 48B`), `RenderCustomUniformsPayload` (`<= 48B`), and `RenderShaderParamsPayload` (`<= 48B`) are compile-time verified `std::is_trivially_copyable`, keeping `FrameScratchArena`, `MatchPersistentArena`, `BossEventRuleDispatcher`, and `PresentationEcsWorld` steady-state loops strictly `0` heap allocations in both Release (`/MD`) and Debug (`/MDd`).
- **60Hz Shader-Uniform Morphing, Ambient Light-Rig Presets & HD-2D Camera Morphing**: `set_shader_uniforms` accepts optional `"morph_frames"` (`0..300`, integer validated alongside `"dry_run": true` atomic checks, locked out in Classic Original with `-32001`), driving fixed-step `60Hz` linear interpolation from start to `target_uniforms` with exact bit-accurate zero-drift settle; `get_telemetry`, `telemetry.frame`, `get_ecs_entity_summary`, and `export_fx_scene_json` expose read-only `shader_morph` (`active`, `remaining_frames`, `total_frames`, `progress_pct`) and `ambient_rig` (`AmbientLightRigPreset`: `daylight`, `floodlight_night`, `sunset_amber`, `overcast_fog` keyed deterministically with 8-weather crossfades). `set_environment_lighting` accepts `"ambient_rig"` and optional `"morph_frames"` (`0..300`), while `boss_events.json` / `import_fx_scene_json` / `diff_fx_scene` support `"ambient_rig"`, `"shader_morph"`, optional `shader_uniforms.morph_frames`, and diff change flags `ambient_rig_changed` / `shader_morph_changed`. `BossEventRule` and `PitchTriggerZone` (`set_pitch_zone` / `boss_events.json`) also accept optional `"ambient_rig"`, `"morph_frames": 0..300`, and `"shader_uniforms"` overrides with priority preemption, zero heap allocations, Classic Original lockout, and read-only `ambient_rig_transitions` / `shader_morph_triggers` telemetry across `get_telemetry`, `get_ecs_entity_summary`, and `get_event_trace` (`rule_diagnostics`). For HD-2D tilt-shift depth rendering without disturbing 2D parity, `RenderPerspectiveCameraSpec` (`pitch_tilt_deg` `[0..45]`, `fov_deg` `[20..75]`, `camera_height` `[60..400]`, `dof_focal_distance` `[50..500]`, `dof_strength` `[0..1]`, `horizon_fog_density` `[0..1]`, `ground_shadow_strength` `[0..1]`; default `pitch_tilt_deg = 0.0`, `dof_strength = 0.0`, `horizon_fog_density = 0.0`, `ground_shadow_strength = 0.0` = strictly 2D identity) is carried via `RenderCommandType::set_perspective_camera`, executed in the live OpenGL 3.3 Core GLSL post-process pass (trapezoidal pitch foreshortening, distance-weighted tilt-shift DoF blur centered on `dof_focal_distance`, atmospheric horizon fog, and grounded depth contrast), supports named zero-alloc `Hd2dCameraPresetId` look presets (`classic_flat`, `hd2d_diorama`, `hd2d_broadcast`, `hd2d_duel_closeup`, `hd2d_night_rain`, optional `"preset"` field in `set_hd2d_camera` combinable with explicit overrides), persists `"hd2d_camera_preset"` (`classic_flat`..`hd2d_night_rain` or `"custom"`) deterministically across `PresentationEcsWorld`, `get_telemetry`, `get_ecs_entity_summary`, `export_fx_scene_json`, `import_fx_scene_json` (validated `-32602` with atomic rollback), `diff_fx_scene` (`"hd2d_camera_preset_changed"`), `reset_fx_scene`, and Classic Original lockout (`"classic_flat"`), and interpolates smoothly over `0..300` fixed `60Hz` ticks via `Hd2dCameraMorphState` (`<= 128B`) / `Hd2dCameraMorphSummary` (`<= 16B`) smoothstep transitions (`set_hd2d_camera` optional `"morph_frames": 0..300`, `BossEventRule`/`PitchTriggerZone` `"hd2d_morph_frames"` or nested `"hd2d_camera"."morph_frames"`, strictly bypassed in Classic Original mode and cleared by `reset_fx_scene`). Read-only `hd2d_camera`, `hd2d_camera_preset`, and `hd2d_camera_morph` (`active`, `remaining_frames`, `total_frames`, `progress_pct`) are exposed in `get_telemetry`, `get_ecs_entity_summary`, and `boss_events.json` / `export_fx_scene_json` / `import_fx_scene_json` / `diff_fx_scene` (`"hd2d_camera_changed"`, `"hd2d_camera_preset_changed"`, `"hd2d_camera_morph_changed"`), alongside `hd2d_camera_triggers` in `rule_diagnostics` across `get_telemetry`, `get_ecs_entity_summary`, and `get_event_trace`.
- **HD-2D Billboard Ground-Shadow & Y-Depth Order Seam**: `render_backend.hpp` defines trivially copyable `RenderBillboardShadowSpec` (`<= 32B`), `kMaxGpuBillboardShadows = 24`, `compute_hd2d_billboard_shadow(...)`, `emit_hd2d_ground_shadow_shader_chunk()`, `IRenderBackend::last_hd2d_shadow_count()`, and `SoftwareRenderBackend::execute_base_geometry_sorted_hd2d(...)`. When `pitch_tilt_deg > 0.0001f || ground_shadow_strength > 0.0001f`, both Software and OpenGL 3.3 Core renderers stably depth-sort up to 64 inline sprite quads back-to-front by `(sort_layer, ground_y)` with **0** heap allocations and project contact ground-shadow ellipses driven by `ground_shadow_strength` and `pitch_tilt_deg` (`uHd2dShadowCount`, `uHd2dShadows[24]`, `uHd2dShadowOpacities[24]` in `emit_hd2d_ground_shadow_shader_chunk()`), composing cleanly alongside active built-in shader presets (`crt_aperture_grille`, `crt_scanlines`) and custom GLSL 330 shaders while reporting read-only `hd2d_shadow_count` (`<= 24`, `0` in `classic_flat` / Classic Original mode) inside `get_telemetry` and `get_ecs_entity_summary`. `BossEventRule` (`<= 320B`) and `PitchTriggerZone` (`<= 192B`) also accept `"hd2d_camera_preset"` and nested `"hd2d_camera"."preset"` overrides (optionally combined with explicit field overrides and `"hd2d_morph_frames"`) with atomic `-32602` validation, `export_fx_scene_json`/`import_fx_scene_json`/`diff_fx_scene`/`list_pitch_zones` parity, and strict Classic Original bypass. When `classic_flat` (`pitch_tilt_deg == 0` and `ground_shadow_strength == 0`), sorting and shadows are completely bypassed for bit-identical 2D `SW_ORIGINAL_PARITY`.
- **Host Camera Getters & Player-Attached FX**: `PresentationEcsWorld` and `ClassicHostFoundationRuntime` expose `camera_shake_x()`, `camera_shake_y()`, `camera_zoom_bias()`, `camera_pan_x()`, `camera_pan_y()`, and `has_camera_override()` returning strictly `0.0f / 0.0f / 1.0f / 0.0f / 0.0f / false` when `original_rules_locked == true`. `PointLight2D`, `SpotLight2D`, and `BossMomentAura` support dynamic `attached_player_id` (`0..21`) tracking across `sync_from_simulation`, while `EnvironmentLightingState` adds decaying `chromatic_pulse` and `contrast_boost` across both Software and OpenGL 3.3 Core renderers.
- **Zero-Alloc HD-2D Replay Keyframes & Ambient-Rig Horizon Fog Tint**: `ReplayFxKeyframe` (`<= 64B` trivially copyable) records `hd2d_preset_id`, `hd2d_preset_custom`, `hd2d_pitch_tilt_deg`, `hd2d_dof_strength`, `hd2d_ground_shadow_strength`, and `kReplayFxReasonHd2dCameraChange` (`"hd2d_camera_change"` reason + filter on `export_replay_fx` / `get_replay_fx_keyframes`) with **0** heap allocations on HD-2D transitions (strictly bypassed in Classic Original mode). Across both OpenGL 3.3 Core (`uHd2dHorizonFogColor`) and `SoftwareRenderBackend` (`compute_hd2d_horizon_fog_color`), HD-2D horizon fog modulates deterministically from the active `AmbientLightRigPreset` tint (neutral daylight `{0.76, 0.84, 0.94}`, cool slate for `floodlight_night`, warm amber for `sunset_amber`, misty gray for `overcast_fog`) with zero-cost bit-exact bypass when `horizon_fog_density <= 0.0001f` or `classic_flat`.
- **Sprint 14–16 POD ABI & Full-Stack Determinism Signoff (`BENCH_SPRINT16_D_30K`)**: All Sprint 14–16 state and telemetry types are compile-time `std::is_trivially_copyable` and size-bounded across headers (`RenderPerspectiveCameraSpec <= 48B`, `RenderBillboardShadowSpec <= 32B`, `RenderHorizonFogColor <= 16B`, `Hd2dCameraMorphState <= 128B`, `Hd2dCameraMorphSummary <= 16B`, `Hd2dCameraPresetId <= 1B`, `ReplayFxKeyframe <= 64B`, `PresentationEcsEntitySummary <= 256B`, `BossEventRule <= 320B`, `PitchTriggerZone <= 192B`), with `BENCH_SPRINT16_D_30K` (`30,600` frames) verifying rule/zone HD-2D overrides, `hd2d_camera_morph`, ambient-rig horizon fog, billboard Y-depth shadow occlusion, Bloom/CRT post-processing, `kReplayFxReasonHd2dCameraChange` replay keyframes, `get_event_trace`, and `diff_fx_scene` symmetry at `0` heap allocations and bit-identical digests across Release (`/MD`) and Debug (`/MDd`).
- **HD-2D Shadow Softness & Ambient Contrast Look-Dev (`BENCH_SPRINT17_A_30K`)**: `RenderPerspectiveCameraSpec` (`<= 48B` POD) adds neutral-by-default `shadow_softness` (`0.0..1.0`, default `0.0`) and `ambient_contrast` (`0.5..1.5`, default `1.0`), smoothly interpolated inside `Hd2dCameraMorphState`, keyed deterministically across `Hd2dCameraPresetId` look presets (`classic_flat` strictly 2D identity `{0.0, 1.0}`), accepted with `-32602`/`-32001`/`dry_run` parity across `set_hd2d_camera`, `BossEventRule`/`PitchTriggerZone` `hd2d_camera` blocks, and `export_fx_scene_json`/`import_fx_scene_json`, and executed across OpenGL 3.3 Core (`uHd2dShadowSoftness`, `uHd2dAmbientContrast`) and `SoftwareRenderBackend` (`0` heap allocs across `BENCH_SPRINT17_A_30K`).
