#!/usr/bin/env python3
"""Zero-ROM Live Supervisory JSON-RPC 2.0 E2E verifier.

Tests `LiveEngineSupervisorClient` (`tools/classic_creator_studio.py`) against:
1. Compiled C++ `classic-host-foundation-runtime-tests` (when present in `--build-dir`).
2. Spawned `captain-classic-sdl` and `captain-match-window` hosts listening on
   `--supervisory-port <port>` in both:
   - Classic `Original` mode (verifying `ping`, `get_telemetry`, `original_rules_locked=True`,
     and `-32001` lockout on `set_environment_lighting` / `trigger_particle_burst`), and
   - Modded Rebirth FX mode (`--mod-pack`, verifying `original_rules_locked=False`,
     `set_environment_lighting`, `spawn_point_light`, `trigger_particle_burst`,
     `set_shader_preset`, `clear_point_lights`, and `subscribe_telemetry` push frames).

By default, if the host binaries in `--build-dir` do not yet recognize `--supervisory-port`
(e.g. before host Wave 2 integration lands), live host spawning is reported as pending unless
`--require-live-hosts` is specified.
"""
from __future__ import annotations

import argparse
import json
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import time
import unittest

sys.dont_write_bytecode = True

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS_DIR = REPO_ROOT / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import classic_creator_studio as studio  # noqa: E402


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _reserve_loopback_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def _synthetic_shot_pack() -> bytes:
    one_profile = b"\x01\x00"
    empty_vector = b"\x00\x00"
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    return b"".join(
        (
            b"CMJSHOT1",
            bytes(32),
            bytes(35),
            empty_vector,
            bytes(11),
            empty_vector,
            one_profile,
            bytes(31),
            one_profile,
            bytes(8),
            field_actions,
            field_actions,
            keeper_actions,
            bytes(10),
            one_profile,
            bytes(1),
            one_profile,
            bytes(2),
            bytes(4),
            bytes(2),
            bytes(4),
            bytes(8),
        )
    )


def _prepare_synthetic_match(build_dir: pathlib.Path, scratch: pathlib.Path) -> tuple[pathlib.Path, pathlib.Path]:
    runtime_tests = build_dir / _exe_name("match-runtime-tests")
    match_lab = build_dir / _exe_name("captain-match-lab")
    if not runtime_tests.is_file() or not match_lab.is_file():
        raise FileNotFoundError(f"Missing match-runtime-tests or captain-match-lab in {build_dir}")
    pack_path = scratch / "sup_e2e.cmjpack"
    pack_path.write_bytes(_synthetic_shot_pack())
    sess_path = scratch / "sup_e2e.cmjsession"
    save_path = scratch / "sup_e2e.cmjmatch"
    subprocess.run(
        [str(runtime_tests), "--write-synthetic-pass-target", str(sess_path)],
        cwd=scratch,
        check=True,
        capture_output=True,
        text=True,
    )
    subprocess.run(
        [str(match_lab), str(pack_path), str(sess_path), "--demo", "1", "5", "--save", str(save_path)],
        cwd=scratch,
        check=True,
        capture_output=True,
        text=True,
    )
    return pack_path, save_path


def _connect_with_retry(port: int, proc: subprocess.Popen[str], timeout_s: float = 10.0) -> studio.LiveEngineSupervisorClient:
    deadline = time.monotonic() + timeout_s
    client = studio.LiveEngineSupervisorClient()
    last_err: Exception | None = None
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            out, err = proc.communicate(timeout=1.0)
            raise RuntimeError(f"Host exited early (rc={proc.returncode}): {err or out}")
        try:
            client.connect("127.0.0.1", port, timeout=0.6)
            return client
        except Exception as exc:
            last_err = exc
            time.sleep(0.1)
    raise TimeoutError(f"Timed out connecting to supervisory port {port}: {last_err}")


def _host_supports_supervisory_port(
    exe_path: pathlib.Path,
    *,
    host_kind: str,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    save_path: pathlib.Path,
    scratch: pathlib.Path,
) -> bool:
    env = dict(os.environ)
    if host_kind == "sdl":
        env["SDL_VIDEODRIVER"] = "dummy"
        env["SDL_AUDIODRIVER"] = "dummy"
    probe_bmp = scratch / f"probe_{host_kind}.bmp"
    try:
        res = subprocess.run(
            [
                str(exe_path),
                str(pack_path),
                "--resume",
                str(save_path),
                "--no-audio",
                "--supervisory-port",
                "0",
                "--render-check",
                str(probe_bmp),
            ],
            cwd=build_dir,
            env=env,
            capture_output=True,
            text=True,
            timeout=15,
        )
        return res.returncode == 0
    except Exception:
        return False


def _validate_profiler_payload(profiler: object) -> dict[str, object]:
    if not isinstance(profiler, dict):
        raise AssertionError(f"Expected profiler dict, got {type(profiler).__name__}")
    required_numeric = (
        "sim_us",
        "ecs_us",
        "render_us",
        "audio_us",
        "frame_total_us",
        "avg_frame_us",
        "p95_frame_us",
    )
    for key in required_numeric:
        if key not in profiler or not isinstance(profiler[key], (int, float)):
            raise AssertionError(f"Profiler missing numeric '{key}': {profiler}")
        if float(profiler[key]) < 0.0:
            raise AssertionError(f"Profiler '{key}' must be non-negative: {profiler[key]}")
    hist = profiler.get("frame_history_us")
    if not isinstance(hist, list):
        raise AssertionError(f"Profiler 'frame_history_us' must be list, got {type(hist).__name__}")
    for val in hist:
        if not isinstance(val, (int, float)) or float(val) < 0.0:
            raise AssertionError(f"Invalid frame_history_us entry: {val!r}")
    return profiler


def verify_live_host(
    exe_path: pathlib.Path,
    *,
    host_kind: str,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    save_path: pathlib.Path,
    mod_pack_dir: pathlib.Path,
    probe_wave2_rpc: bool = False,
) -> dict[str, object]:
    mod_pack_dir = mod_pack_dir.resolve()
    env = dict(os.environ)
    if host_kind == "sdl":
        env["SDL_VIDEODRIVER"] = "dummy"
        env["SDL_AUDIODRIVER"] = "dummy"

    results: dict[str, object] = {"host": exe_path.name}

    # 1. Classic Original mode -> must enforce -32001 lockout
    port_orig = _reserve_loopback_port()
    cmd_orig = [
        str(exe_path),
        str(pack_path),
        "--resume",
        str(save_path),
        "--no-audio",
        "--supervisory-port",
        str(port_orig),
    ]
    proc = subprocess.Popen(cmd_orig, cwd=build_dir, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    client: studio.LiveEngineSupervisorClient | None = None
    try:
        client = _connect_with_retry(port_orig, proc)
        ping = client.ping()
        if not ping.get("pong") or not ping.get("original_rules_locked"):
            raise AssertionError(f"{exe_path.name} Original ping expected locked=True, got {ping}")
        snap = client.get_telemetry()
        if not snap.get("original_rules_locked"):
            raise AssertionError(f"{exe_path.name} telemetry expected original_rules_locked=True, got {snap}")
        for fn in (
            lambda: client.set_environment_lighting(ambient_r=0.5),
            lambda: client.trigger_particle_burst(x=100.0, y=100.0, count=12),
            lambda: client.trigger_boss_moment("overdrive_aura"),
        ):
            try:
                fn()
            except studio.SupervisoryRpcError as exc:
                if not exc.is_original_locked_out:
                    raise AssertionError(f"Expected -32001 lockout, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} failed to reject mutation in Original mode")
        wave_b_locked_ok = True
        for wfn in (
            lambda: client.trigger_weather("stadium_snow"),
            lambda: client.spawn_spot_light(entity_id=100002, x=64.0, y=24.0),
            lambda: client.clear_spot_lights(),
        ):
            try:
                wfn()
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    wave_b_locked_ok = False
                elif not exc.is_original_locked_out:
                    raise AssertionError(f"Expected -32001 lockout for Wave B RPC, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} failed to reject Wave B mutation in Original mode")
        wave_c_locked_ok = True
        for cfn in (
            lambda: client.set_custom_shader(
                path=REPO_ROOT / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl"
            ),
            lambda: client.clear_custom_shader(),
        ):
            try:
                cfn()
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    wave_c_locked_ok = False
                elif not exc.is_original_locked_out:
                    raise AssertionError(f"Expected -32001 lockout for custom shader RPC, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} failed to reject custom shader mutation in Original mode")
        results["original_lockout"] = True
        results["wave_b_original_lockout"] = wave_b_locked_ok
        results["wave_c_original_lockout"] = wave_c_locked_ok
        trace_orig = client.get_event_trace()
        if trace_orig:
            for tk in ("since_sequence", "total_emitted", "returned_count", "events", "script_hooks"):
                if tk not in trace_orig:
                    raise AssertionError(f"Original get_event_trace missing '{tk}': {trace_orig}")
            results["event_trace_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing get_event_trace RPC in Original mode")
        else:
            results["event_trace_original_allowed"] = False

        sprint3_b_locked_ok = True
        for bfn in (
            lambda: client.set_camera_override(zoom=1.20, pan_x=12.0, pan_y=-8.0),
            lambda: client.clear_camera_override(),
            lambda: client.reset_fx_scene(),
        ):
            try:
                bfn()
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    sprint3_b_locked_ok = False
                elif not exc.is_original_locked_out:
                    raise AssertionError(f"Expected -32001 lockout for Sprint 3 Wave B RPC, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} failed to reject Sprint 3 Wave B mutation in Original mode")
        results["sprint3_wave_b_original_lockout"] = sprint3_b_locked_ok

        manifest_orig = client.get_foundation_manifest()
        ecs_orig = client.inspect_ecs_entities()
        replay_orig = client.get_replay_fx_keyframes()
        if manifest_orig and ecs_orig and replay_orig:
            results["sprint3_wave_b_readonly_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(
                f"{exe_path.name} missing read-only Sprint 3 Wave B RPCs in Original mode: "
                f"manifest={bool(manifest_orig)} ecs={bool(ecs_orig)} replay={bool(replay_orig)}"
            )
        else:
            results["sprint3_wave_b_readonly_allowed"] = False

        uni_orig = client.get_active_shader_uniforms()
        if uni_orig:
            for uk in (
                "ecs_attached",
                "u_time_sec",
                "u_ball_uv",
                "u_camera_shake",
                "u_boss_intensity",
                "chromatic_pulse",
                "contrast_boost",
                "lighting_schedule_progress_pct",
                "active_emitter_count",
            ):
                if uk not in uni_orig:
                    raise AssertionError(f"Original get_active_shader_uniforms missing '{uk}': {uni_orig}")
            if (
                float(uni_orig.get("chromatic_pulse", 0.0)) != 0.0
                or float(uni_orig.get("contrast_boost", 0.0)) != 0.0
                or int(uni_orig.get("active_emitter_count", 0)) != 0
            ):
                raise AssertionError(f"Original get_active_shader_uniforms must report zeroed Rebirth FX: {uni_orig}")
            results["shader_uniforms_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing get_active_shader_uniforms RPC in Original mode")
        else:
            results["shader_uniforms_original_allowed"] = False

        em_orig = client.list_emitter_profiles()
        if em_orig:
            for ek in ("ecs_attached", "count", "profiles"):
                if ek not in em_orig:
                    raise AssertionError(f"Original list_emitter_profiles missing '{ek}': {em_orig}")
            results["emitter_profiles_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing list_emitter_profiles RPC in Original mode")
        else:
            results["emitter_profiles_original_allowed"] = False

        em_lock_ok = True
        try:
            client.trigger_particle_emitter("gold_spark_burst", x=128.0, y=120.0)
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                em_lock_ok = False
            elif not exc.is_original_locked_out:
                raise AssertionError(f"Expected -32001 lockout for trigger_particle_emitter, got {exc}") from exc
        else:
            raise AssertionError(f"{exe_path.name} failed to reject trigger_particle_emitter in Original mode")
        results["emitter_trigger_original_lockout"] = em_lock_ok

        pz_orig = client.list_pitch_zones()
        if pz_orig:
            for pk in ("dispatcher_attached", "count", "zones"):
                if pk not in pz_orig:
                    raise AssertionError(f"Original list_pitch_zones missing '{pk}': {pz_orig}")
            results["pitch_zones_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing list_pitch_zones RPC in Original mode")
        else:
            results["pitch_zones_original_allowed"] = False

        pz_lock_ok = True
        for zfn in (
            lambda: client.set_pitch_zone("orig_zone", 96, 160, 72, 168),
            lambda: client.clear_pitch_zones(),
        ):
            try:
                zfn()
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    pz_lock_ok = False
                elif not exc.is_original_locked_out:
                    raise AssertionError(f"Expected -32001 lockout for PitchZone RPC, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} failed to reject PitchZone mutation in Original mode")
        results["pitch_zones_original_lockout"] = pz_lock_ok

        exp_orig = client.export_fx_scene_json()
        if exp_orig:
            parsed_orig = json.loads(str(exp_orig.get("json") or "{}"))
            if exp_orig.get("schema_version") != 1 or parsed_orig.get("schema_version") != 1:
                raise AssertionError(f"Original export_fx_scene_json invalid schema: {exp_orig}")
            results["export_fx_scene_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing export_fx_scene_json RPC in Original mode")
        else:
            results["export_fx_scene_original_allowed"] = False

        imp_orig_locked = True
        try:
            client.import_fx_scene_json('{"schema_version": 1, "pitch_zones": []}')
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                imp_orig_locked = False
            elif not exc.is_original_locked_out:
                raise AssertionError(f"Expected -32001 lockout for import_fx_scene_json, got {exc}") from exc
        else:
            raise AssertionError(f"{exe_path.name} failed to reject import_fx_scene_json in Original mode")
        results["import_fx_scene_original_lockout"] = imp_orig_locked
        dr_orig_locked = True
        try:
            client.import_fx_scene_json('{"schema_version": 1, "pitch_zones": []}', dry_run=True)
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                dr_orig_locked = False
            elif not exc.is_original_locked_out:
                raise AssertionError(f"Expected -32001 lockout for import_fx_scene_json(dry_run=True), got {exc}") from exc
        else:
            raise AssertionError(f"{exe_path.name} failed to reject import_fx_scene_json(dry_run=True) in Original mode")
        results["import_fx_scene_dry_run_original_lockout"] = dr_orig_locked
        if "tension_scalar" in snap and float(snap["tension_scalar"]) != 1.0:
            raise AssertionError(f"{exe_path.name} Original tension_scalar expected 1.0, got {snap['tension_scalar']}")
        rl_orig_locked = True
        try:
            client.set_render_layers(lights=False)
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                rl_orig_locked = False
            elif not exc.is_original_locked_out:
                raise AssertionError(f"Expected -32001 lockout for set_render_layers, got {exc}") from exc
        else:
            raise AssertionError(f"{exe_path.name} failed to reject set_render_layers in Original mode")
        results["render_layers_original_lockout"] = rl_orig_locked
        try:
            client.set_render_layers(preset="lights_only")
        except studio.SupervisoryRpcError as exc:
            if not (exc.code == -32601 and not probe_wave2_rpc) and not exc.is_original_locked_out:
                raise AssertionError(f"Expected -32001 lockout for set_render_layers(preset), got {exc}") from exc
        else:
            raise AssertionError(f"{exe_path.name} failed to reject set_render_layers(preset) in Original mode")
        rfx_orig = client.export_replay_fx_json()
        if rfx_orig:
            parsed_rfx_orig = json.loads(str(rfx_orig.get("json") or "{}"))
            if rfx_orig.get("schema_version") != 1 or parsed_rfx_orig.get("schema_version") != 1 or not isinstance(parsed_rfx_orig.get("keyframes"), list):
                raise AssertionError(f"Original export_replay_fx_json invalid schema: {rfx_orig}")
            results["export_replay_fx_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing export_replay_fx_json RPC in Original mode")
        else:
            results["export_replay_fx_original_allowed"] = False

        ms_orig = client.list_mod_shaders()
        if ms_orig:
            if not isinstance(ms_orig.get("shaders"), list):
                raise AssertionError(f"Original list_mod_shaders invalid schema: {ms_orig}")
            results["list_mod_shaders_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing list_mod_shaders RPC in Original mode")
        else:
            results["list_mod_shaders_original_allowed"] = False

        for lock_fn_name, lock_fn in (
            ("reset_profiler_original_lockout", lambda: client.reset_profiler_metrics()),
            ("shader_name_original_lockout", lambda: client.set_custom_shader(shader_name="retro_scanlines_vignette.glsl")),
            ("shader_name_dry_run_original_lockout", lambda: client.set_custom_shader(shader_name="retro_scanlines_vignette.glsl", dry_run=True)),
            ("spot_light_dry_run_original_lockout", lambda: client.set_spot_light(x=128.0, y=32.0, dry_run=True)),
            ("weather_dry_run_original_lockout", lambda: client.set_weather("stadium_rain", intensity=0.8, dry_run=True)),
            ("trigger_emitter_dry_run_original_lockout", lambda: client.trigger_emitter("gold_spark_burst", x=128.0, y=120.0, intensity=1.5, dry_run=True)),
            ("shader_uniforms_original_lockout", lambda: client.set_shader_uniforms(bloom_boost=0.8)),
            ("shader_uniforms_dry_run_original_lockout", lambda: client.set_shader_uniforms(bloom_boost=0.8, dry_run=True)),
            ("shader_uniforms_morph_original_lockout", lambda: client.set_shader_uniforms(bloom_boost=0.8, morph_frames=30)),
            ("shader_uniforms_morph_dry_run_original_lockout", lambda: client.set_shader_uniforms(bloom_boost=0.8, morph_frames=30, dry_run=True)),
            ("env_lighting_rig_original_lockout", lambda: client.set_environment_lighting(ambient_rig="floodlight_night", morph_frames=30)),
            ("env_lighting_rig_dry_run_original_lockout", lambda: client.set_environment_lighting(ambient_rig="floodlight_night", morph_frames=30, dry_run=True)),
            ("hd2d_camera_original_lockout", lambda: client.set_hd2d_camera(pitch_tilt_deg=18.0, dof_strength=0.45, horizon_fog_density=0.3, ground_shadow_strength=0.4)),
            ("hd2d_camera_dry_run_original_lockout", lambda: client.set_hd2d_camera(pitch_tilt_deg=18.0, dof_strength=0.45, horizon_fog_density=0.3, ground_shadow_strength=0.4, dry_run=True)),
            ("hd2d_camera_preset_original_lockout", lambda: client.set_hd2d_camera(preset="hd2d_diorama")),
            ("hd2d_camera_preset_dry_run_original_lockout", lambda: client.set_hd2d_camera(preset="hd2d_diorama", dry_run=True)),
            ("hd2d_camera_morph_original_lockout", lambda: client.set_hd2d_camera(pitch_tilt_deg=20.0, horizon_fog_density=0.35, morph_frames=45)),
            ("hd2d_camera_morph_dry_run_original_lockout", lambda: client.set_hd2d_camera(pitch_tilt_deg=20.0, horizon_fog_density=0.35, morph_frames=45, dry_run=True)),
            ("sprite_rim_original_lockout", lambda: client.set_hd2d_camera(sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0}, dry_run=True)),
            ("pitch_zone_hd2d_original_lockout", lambda: client.set_pitch_zone("orig_hd2d_zone", 60, 120, 60, 140, hd2d_camera={"pitch_tilt_deg": 18.0, "horizon_fog_density": 0.3}, dry_run=True)),
            ("pitch_zone_hd2d_preset_original_lockout", lambda: client.set_pitch_zone("orig_hd2d_preset_zone", 60, 120, 60, 140, hd2d_camera_preset="hd2d_diorama", dry_run=True)),
            ("pitch_zone_hd2d_morph_original_lockout", lambda: client.set_pitch_zone("orig_hd2d_morph_zone", 60, 120, 60, 140, hd2d_camera={"pitch_tilt_deg": 18.0, "horizon_fog_density": 0.3}, hd2d_morph_frames=30, dry_run=True)),
            ("pitch_zone_rim_morph_original_lockout", lambda: client.set_pitch_zone("orig_rim_morph_zone", 60, 120, 60, 140, sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "angle_deg": 120.0}, hd2d_morph_frames=24, dry_run=True)),
            ("look_bundle_name_original_lockout", lambda: client.set_hd2d_camera(look_bundle_name="orig_bundle", dry_run=True)),
            ("look_bundle_preset_original_lockout", lambda: client.set_hd2d_camera(preset="tsubasa_hd2d_noon", dry_run=True)),
            ("dof_bloom_original_lockout", lambda: client.set_hd2d_camera(dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36}, dry_run=True)),
            ("color_grade_original_lockout", lambda: client.set_hd2d_camera(color_grade={"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18}, dry_run=True)),
            ("atmosphere_original_lockout", lambda: client.set_hd2d_camera(atmosphere={"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48}, dry_run=True)),
            ("camera_director_original_lockout", lambda: client.set_camera_director(camera_zoom=1.2, pan_x=8.0)),
            ("camera_director_dry_run_original_lockout", lambda: client.set_camera_director(camera_zoom=1.2, pan_x=8.0, dry_run=True)),
            ("add_pitch_zone_original_lockout", lambda: client.add_pitch_zone("orig_prio", 40, 100, 60, 140, priority=200)),
            ("set_render_layers_dry_run_original_lockout", lambda: client.set_render_layers(preset="clean_fx", dry_run=True)),
            ("reset_fx_scene_dry_run_original_lockout", lambda: client.reset_fx_scene(dry_run=True)),
            ("trigger_boss_moment_dry_run_original_lockout", lambda: client.trigger_boss_moment("overdrive_aura", dry_run=True)),
            ("reset_profiler_dry_run_original_lockout", lambda: client.reset_profiler_metrics(dry_run=True)),
        ):
            locked_ok = True
            try:
                lock_fn()
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    locked_ok = False
                elif not exc.is_original_locked_out:
                    raise AssertionError(f"Expected -32001 lockout for {lock_fn_name}, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} failed to reject {lock_fn_name} in Original mode")
            results[lock_fn_name] = locked_ok

        ecs_sum_orig = client.get_ecs_entity_summary()
        if ecs_sum_orig:
            for sk in ("ecs_attached", "original_rules_locked", "light_slots", "emitters", "occupancy_pct", "counts", "render_layers", "fx_scene_digest"):
                if sk not in ecs_sum_orig:
                    raise AssertionError(f"Original get_ecs_entity_summary missing '{sk}': {ecs_sum_orig}")
            if (snap.get("arena_telemetry") or {}).get("fx_scene_digest") != ecs_sum_orig.get("fx_scene_digest"):
                raise AssertionError(f"Original fx_scene_digest mismatch between telemetry and ecs summary")
            for diag_src_name, diag_src in (
                ("get_telemetry", snap.get("rule_diagnostics") or {}),
                ("get_ecs_entity_summary", ecs_sum_orig.get("rule_diagnostics") or {}),
            ):
                for dk in ("suppressed_cooldown_count", "priority_preempt_count", "last_fired_rule_priority", "last_triggered_zone_priority", "ambient_rig_transitions", "shader_morph_triggers", "hd2d_camera_triggers"):
                    if dk not in diag_src or int(diag_src.get(dk, -1)) != 0:
                        raise AssertionError(f"Original {diag_src_name} rule_diagnostics {dk} expected 0: {diag_src}")
            if (snap.get("hd2d_camera") or {}).get("active") is not False or (ecs_sum_orig.get("hd2d_camera") or {}).get("active") is not False:
                raise AssertionError(f"Original hd2d_camera expected active=False: {snap.get('hd2d_camera')} / {ecs_sum_orig.get('hd2d_camera')}")
            if snap.get("hd2d_camera_preset") != "classic_flat" or ecs_sum_orig.get("hd2d_camera_preset") != "classic_flat":
                raise AssertionError(f"Original hd2d_camera_preset expected classic_flat: {snap.get('hd2d_camera_preset')} / {ecs_sum_orig.get('hd2d_camera_preset')}")
            if int(snap.get("hd2d_shadow_count", -1)) != 0 or int(ecs_sum_orig.get("hd2d_shadow_count", -1)) != 0:
                raise AssertionError(f"Original hd2d_shadow_count expected 0: {snap.get('hd2d_shadow_count')} / {ecs_sum_orig.get('hd2d_shadow_count')}")
            if (snap.get("hd2d_camera_morph") or {}).get("active") is not False or (ecs_sum_orig.get("hd2d_camera_morph") or {}).get("active") is not False:
                raise AssertionError(f"Original hd2d_camera_morph expected active=False: {snap.get('hd2d_camera_morph')} / {ecs_sum_orig.get('hd2d_camera_morph')}")
            orig_trace = client.get_event_trace()
            if orig_trace:
                ot_diag = orig_trace.get("rule_diagnostics") or {}
                for dk in ("ambient_rig_transitions", "shader_morph_triggers", "hd2d_camera_triggers"):
                    if dk not in ot_diag or int(ot_diag.get(dk, -1)) != 0:
                        raise AssertionError(f"Original get_event_trace rule_diagnostics {dk} expected 0: {ot_diag}")
            diff_orig = client.diff_fx_scene(json.dumps({
                "schema_version": 1,
                "rules": [],
                "weather": {"kind": "fog_derby", "intensity": 0.85},
                "pitch_zones": [{"id": "orig_diff_zone", "min_x": 40, "max_x": 120, "min_y": 50, "max_y": 150, "archetype": "overdrive_aura"}],
            }))
            if not diff_orig or not diff_orig.get("original_rules_locked") or diff_orig.get("digest_match") or not diff_orig.get("weather_changed"):
                raise AssertionError(f"Original diff_fx_scene failed read-only inspection: {diff_orig}")
            for w8c_src_name, w8c_src in (
                ("get_telemetry", snap),
                ("get_ecs_entity_summary", ecs_sum_orig),
            ):
                sc_orig = w8c_src.get("stage_cache") or {}
                hr_orig = w8c_src.get("hot_reload") or {}
                sm_orig = w8c_src.get("shader_morph") or {}
                ar_orig = w8c_src.get("ambient_rig") or {}
                for sk in ("populated_stage_count", "cache_hits", "cache_misses", "stage_switches", "active_stage_id"):
                    if sk not in sc_orig:
                        raise AssertionError(f"Original {w8c_src_name} stage_cache missing '{sk}': {sc_orig}")
                for hk in ("poll_count", "reload_count"):
                    if hk not in hr_orig:
                        raise AssertionError(f"Original {w8c_src_name} hot_reload missing '{hk}': {hr_orig}")
                if sm_orig.get("active") is not False or (ar_orig.get("id") != "daylight"):
                    raise AssertionError(f"Original {w8c_src_name} expected neutral shader_morph/daylight rig: {w8c_src}")
            results["diff_fx_scene_original_allowed"] = True
            results["ecs_entity_summary_original_allowed"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing get_ecs_entity_summary RPC in Original mode")
        else:
            results["ecs_entity_summary_original_allowed"] = False
    finally:
        if client is not None:
            client.disconnect()
        proc.terminate()
        try:
            proc.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=2.0)

    # 2. Modded Rebirth mode (--difficulty story + --mod-pack) -> must accept lighting, particles, shader, boss moment & telemetry subscription
    port_mod = _reserve_loopback_port()
    cmd_mod = [
        str(exe_path),
        str(pack_path),
        "--resume",
        str(save_path),
        "--difficulty",
        "story",
        "--mod-pack",
        str(mod_pack_dir),
        "--no-audio",
        "--supervisory-port",
        str(port_mod),
    ]
    proc2 = subprocess.Popen(cmd_mod, cwd=build_dir, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    client2: studio.LiveEngineSupervisorClient | None = None
    try:
        client2 = _connect_with_retry(port_mod, proc2)
        ping2 = client2.ping()
        if ping2.get("original_rules_locked", True):
            raise AssertionError(f"{exe_path.name} --difficulty story --mod-pack expected original_rules_locked=False, got {ping2}")
        if not client2.set_environment_lighting(ambient_r=0.8, ambient_g=0.9, vignette_boost=0.25).get("accepted"):
            raise AssertionError("set_environment_lighting not accepted")
        if not client2.spawn_point_light(entity_id=100001, x=128.0, y=120.0, radius=96.0).get("accepted"):
            raise AssertionError("spawn_point_light not accepted")
        if not client2.trigger_particle_burst(x=128.0, y=120.0, count=16).get("accepted"):
            raise AssertionError("trigger_particle_burst not accepted")
        if not client2.set_shader_preset("crt_scanlines").get("accepted"):
            raise AssertionError("set_shader_preset not accepted")
        boss_res = client2.trigger_boss_moment("overdrive_aura")
        if not boss_res.get("accepted"):
            raise AssertionError(f"trigger_boss_moment not accepted: {boss_res}")
        if not client2.clear_point_lights().get("accepted"):
            raise AssertionError("clear_point_lights not accepted")

        ring = studio.SupervisoryTelemetryRingBuffer(maxlen=120)
        snap2 = client2.get_telemetry()
        ring.push(snap2)
        profiler_obj = snap2.get("profiler")
        if profiler_obj is not None:
            _validate_profiler_payload(profiler_obj)
            if not ring.has_profiler:
                raise AssertionError("SupervisoryTelemetryRingBuffer did not ingest profiler telemetry")
            results["profiler_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Wave 2 `profiler` telemetry object: {snap2}")
        else:
            results["profiler_detected"] = False

        try:
            reload_res = client2.reload_mod_pack(mod_pack_dir, force=False)
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                results["reload_mod_pack_supported"] = False
            else:
                raise AssertionError(f"{exe_path.name} reload_mod_pack RPC failed: {exc}") from exc
        else:
            for rk in ("reloaded", "rolled_back", "error"):
                if rk not in reload_res:
                    raise AssertionError(f"reload_mod_pack missing '{rk}': {reload_res}")
            results["reload_mod_pack_supported"] = True
            results["reload_mod_pack_reloaded"] = bool(reload_res.get("reloaded"))

        hot_reload_obj = snap2.get("hot_reload")
        if hot_reload_obj is not None:
            for hk in ("attached", "pack_id", "generation", "rollback_count", "last_error"):
                if hk not in hot_reload_obj:
                    raise AssertionError(f"hot_reload telemetry missing '{hk}': {hot_reload_obj}")
            results["hot_reload_telemetry_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Wave B `hot_reload` telemetry object: {snap2}")
        else:
            results["hot_reload_telemetry_detected"] = False

        wave_b_fx_supported = True
        for wmode in ("stadium_snow", "night_championship"):
            try:
                wres = client2.trigger_weather(wmode, intensity=0.9)
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    wave_b_fx_supported = False
                    break
                raise AssertionError(f"{exe_path.name} trigger_weather('{wmode}') failed: {exc}") from exc
            if not wres.get("accepted"):
                raise AssertionError(f"trigger_weather('{wmode}') not accepted: {wres}")
        if wave_b_fx_supported:
            if not client2.spawn_spot_light(entity_id=100002, x=64.0, y=32.0, range=220.0).get("accepted"):
                raise AssertionError("spawn_spot_light not accepted")
            if not client2.clear_spot_lights().get("accepted"):
                raise AssertionError("clear_spot_lights not accepted")
            if not client2.trigger_weather("clear", intensity=0.0).get("accepted"):
                raise AssertionError("trigger_weather('clear') not accepted")
        results["wave_b_fx_supported"] = wave_b_fx_supported

        arena_tel = snap2.get("arena_telemetry")
        if arena_tel is not None:
            for ak in (
                "scratch_peak_bytes",
                "scratch_capacity_bytes",
                "match_arena_used_bytes",
                "match_arena_capacity_bytes",
                "overflow_count",
                "frame_budget_overrun_count",
            ):
                if ak not in arena_tel:
                    raise AssertionError(f"arena_telemetry missing '{ak}': {arena_tel}")
            results["arena_telemetry_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Wave D `arena_telemetry`: {snap2}")
        else:
            results["arena_telemetry_detected"] = False

        sim_ev = snap2.get("recent_sim_events")
        if sim_ev is not None:
            for sk in ("total_emitted", "last_step_count", "counts_by_kind", "recent"):
                if sk not in sim_ev:
                    raise AssertionError(f"recent_sim_events missing '{sk}': {sim_ev}")
            results["sim_events_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Wave C `recent_sim_events`: {snap2}")
        else:
            results["sim_events_detected"] = False

        cs_obj = snap2.get("custom_shader")
        if cs_obj is not None:
            for ck in ("active", "path", "rollback_count", "validation_ok", "last_error"):
                if ck not in cs_obj:
                    raise AssertionError(f"custom_shader telemetry missing '{ck}': {cs_obj}")
            results["custom_shader_telemetry_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Wave C `custom_shader`: {snap2}")
        else:
            results["custom_shader_telemetry_detected"] = False

        bloom_shader = REPO_ROOT / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl"
        custom_shader_supported = True
        try:
            cs_set = client2.set_custom_shader(path=bloom_shader)
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                custom_shader_supported = False
            else:
                raise AssertionError(f"{exe_path.name} set_custom_shader failed: {exc}") from exc
        else:
            if not cs_set.get("accepted") or not cs_set.get("validation_ok"):
                raise AssertionError(f"set_custom_shader rejected: {cs_set}")
            cs_clr = client2.clear_custom_shader()
            if not cs_clr.get("accepted") or not cs_clr.get("cleared"):
                raise AssertionError(f"clear_custom_shader rejected: {cs_clr}")
        results["custom_shader_rpc_supported"] = custom_shader_supported

        sh_obj = snap2.get("script_hooks")
        if sh_obj is not None:
            for shk in ("rules_loaded", "triggers_fired", "last_triggered_archetype", "last_event_kind", "last_triggered_pitch_zone"):
                if shk not in sh_obj:
                    raise AssertionError(f"script_hooks telemetry missing '{shk}': {sh_obj}")
            results["script_hooks_detected"] = True
            results["last_zone_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Sprint 3 `script_hooks`: {snap2}")
        else:
            results["script_hooks_detected"] = False
            results["last_zone_detected"] = False

        if "weather_blend_pct" in snap2 and isinstance(snap2["weather_blend_pct"], (int, float)):
            results["weather_blend_detected"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Sprint 5 Wave B `weather_blend_pct`: {snap2}")
        else:
            results["weather_blend_detected"] = False

        trace_mod = client2.get_event_trace()
        if trace_mod:
            for tk in ("since_sequence", "total_emitted", "returned_count", "events", "script_hooks"):
                if tk not in trace_mod:
                    raise AssertionError(f"get_event_trace missing '{tk}': {trace_mod}")
            results["event_trace_supported"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing Sprint 3 `get_event_trace` RPC")
        else:
            results["event_trace_supported"] = False

        manifest_mod = client2.get_foundation_manifest()
        if manifest_mod:
            for mk in (
                "scratch_capacity_bytes",
                "match_arena_capacity_bytes",
                "max_point_lights",
                "max_spot_lights",
                "max_particles",
                "max_boss_event_rules",
                "max_lighting_keyframes",
                "supported_weather",
                "supported_archetypes",
                "supported_shader_uniforms",
                "supported_event_kinds",
            ):
                if mk not in manifest_mod:
                    raise AssertionError(f"get_foundation_manifest missing '{mk}': {manifest_mod}")
            results["foundation_manifest_supported"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing `get_foundation_manifest` RPC")
        else:
            results["foundation_manifest_supported"] = False

        cam_director_ok = True
        try:
            cam_set = client2.set_camera_override(zoom=1.25, pan_x=12.0, pan_y=-8.0)
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                cam_director_ok = False
            else:
                raise AssertionError(f"{exe_path.name} set_camera_override failed: {exc}") from exc
        else:
            if not cam_set.get("accepted"):
                raise AssertionError(f"set_camera_override rejected: {cam_set}")
            ecs_cam = client2.inspect_ecs_entities()
            if not ecs_cam.get("camera_override_active"):
                raise AssertionError(f"inspect_ecs_entities did not reflect camera_override_active=True: {ecs_cam}")
            cam_obj = ecs_cam.get("camera_override") or {}
            if (
                abs(float(cam_obj.get("zoom", 0.0)) - 1.25) > 0.01
                or abs(float(cam_obj.get("pan_x", 0.0)) - 12.0) > 0.01
                or abs(float(cam_obj.get("pan_y", 0.0)) + 8.0) > 0.01
            ):
                raise AssertionError(f"inspect_ecs_entities camera_override values mismatch: {ecs_cam}")
            cam_clr = client2.clear_camera_override()
            if not cam_clr.get("accepted") or not cam_clr.get("cleared"):
                raise AssertionError(f"clear_camera_override rejected: {cam_clr}")
            ecs_clr = client2.inspect_ecs_entities()
            if ecs_clr.get("camera_override_active"):
                raise AssertionError(f"inspect_ecs_entities did not clear camera_override_active: {ecs_clr}")
        results["camera_director_supported"] = cam_director_ok

        replay_kfs = client2.get_replay_fx_keyframes()
        if replay_kfs:
            for rk in ("since_sequence", "total_recorded", "returned_count", "keyframes"):
                if rk not in replay_kfs:
                    raise AssertionError(f"get_replay_fx_keyframes missing '{rk}': {replay_kfs}")
            results["replay_fx_keyframes_supported"] = True
            results["replay_fx_total_recorded"] = int(replay_kfs.get("total_recorded", 0) or 0)
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing `get_replay_fx_keyframes` RPC")
        else:
            results["replay_fx_keyframes_supported"] = False

        reset_ok = True
        try:
            rst_res = client2.reset_fx_scene()
        except studio.SupervisoryRpcError as exc:
            if exc.code == -32601 and not probe_wave2_rpc:
                reset_ok = False
            else:
                raise AssertionError(f"{exe_path.name} reset_fx_scene failed: {exc}") from exc
        else:
            if not rst_res.get("accepted") or not rst_res.get("reset"):
                raise AssertionError(f"reset_fx_scene rejected: {rst_res}")
        results["reset_fx_scene_supported"] = reset_ok

        uni_mod = client2.get_active_shader_uniforms()
        if uni_mod:
            for uk in (
                "ecs_attached",
                "u_time_sec",
                "u_ball_uv",
                "u_camera_shake",
                "u_boss_intensity",
                "chromatic_pulse",
                "contrast_boost",
                "lighting_schedule_progress_pct",
                "active_emitter_count",
            ):
                if uk not in uni_mod:
                    raise AssertionError(f"Rebirth get_active_shader_uniforms missing '{uk}': {uni_mod}")
            results["shader_uniforms_supported"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing `get_active_shader_uniforms` RPC")
        else:
            results["shader_uniforms_supported"] = False

        showcase_kit = REPO_ROOT / "examples" / "rebirth_showcase_kit"
        if showcase_kit.is_dir():
            try:
                sh_reload = client2.reload_mod_pack(showcase_kit, force=True)
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    results["showcase_emitter_reload_supported"] = False
                else:
                    raise AssertionError(f"{exe_path.name} reload_mod_pack(rebirth_showcase_kit) failed: {exc}") from exc
            else:
                if not sh_reload.get("reloaded") or sh_reload.get("rolled_back"):
                    raise AssertionError(f"{exe_path.name} rebirth_showcase_kit reload rejected/rolled back: {sh_reload}")
                snap_after_reload = client2.get_telemetry()
                sh_after = snap_after_reload.get("script_hooks") or {}
                if int(sh_after.get("rules_loaded", 0) or 0) < 6:
                    raise AssertionError(f"{exe_path.name} expected >=6 boss_events rules after showcase reload: {snap_after_reload}")
                results["showcase_emitter_reload_supported"] = True
                results["showcase_rules_loaded"] = int(sh_after.get("rules_loaded", 0) or 0)

        em_list = client2.list_emitter_profiles()
        if em_list:
            profs = em_list.get("profiles") or []
            prof_ids = [str(pf.get("id") or "") for pf in profs if isinstance(pf, dict)]
            if "gold_spark_burst" not in prof_ids or "goal_fountain_gold" not in prof_ids:
                raise AssertionError(f"{exe_path.name} missing showcase particle_emitters after reload: {em_list}")
            results["emitter_profiles_supported"] = True
            results["emitter_profiles_count"] = len(prof_ids)

            trig_res = client2.trigger_particle_emitter("gold_spark_burst", x=128.0, y=120.0)
            if not trig_res.get("accepted") or trig_res.get("emitter_id") != "gold_spark_burst":
                raise AssertionError(f"{exe_path.name} trigger_particle_emitter rejected: {trig_res}")
            try:
                client2.trigger_particle_emitter("nonexistent_emitter_999")
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} expected -32602 for unknown emitter_id, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted nonexistent emitter_id")
            results["emitter_trigger_supported"] = True
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing `list_emitter_profiles` / `trigger_particle_emitter` RPC")
        else:
            results["emitter_profiles_supported"] = False
            results["emitter_trigger_supported"] = False

        pz_list = client2.list_pitch_zones()
        if pz_list:
            zids = [str(z.get("id") or "") for z in (pz_list.get("zones") or []) if isinstance(z, dict)]
            if "penalty_box_surge" not in zids or "center_circle_spark" not in zids:
                raise AssertionError(f"{exe_path.name} missing showcase pitch_zones after reload: {pz_list}")
            set_z = client2.set_pitch_zone(
                "e2e_midfield_zone",
                96,
                160,
                72,
                168,
                archetype="overdrive_aura",
                emitter_id="gold_spark_burst",
                require_possession=True,
                cooldown_frames=120,
            )
            if not set_z.get("accepted") or set_z.get("id") != "e2e_midfield_zone":
                raise AssertionError(f"{exe_path.name} set_pitch_zone rejected: {set_z}")
            pz_after = client2.list_pitch_zones()
            zids_after = [str(z.get("id") or "") for z in (pz_after.get("zones") or []) if isinstance(z, dict)]
            if "e2e_midfield_zone" not in zids_after:
                raise AssertionError(f"{exe_path.name} list_pitch_zones missing newly added zone: {pz_after}")
            exp_mod = client2.export_fx_scene_json()
            if not exp_mod:
                raise AssertionError(f"{exe_path.name} export_fx_scene_json returned empty in Rebirth mode")
            parsed_mod = json.loads(str(exp_mod.get("json") or "{}"))
            exp_zids = [str(z.get("id") or "") for z in (parsed_mod.get("pitch_zones") or []) if isinstance(z, dict)]
            if parsed_mod.get("schema_version") != 1 or "e2e_midfield_zone" not in exp_zids:
                raise AssertionError(f"{exe_path.name} exported FX JSON missing e2e_midfield_zone: {parsed_mod}")
            results["export_fx_scene_supported"] = True
            # Round-trip & malformed schema atomicity probe for import_fx_scene_json
            zones_before_bad = client2.list_pitch_zones().get("zones") or []
            try:
                client2.import_fx_scene_json("{not valid fx json")
            except studio.SupervisoryRpcError as exc:
                if exc.code == -32601 and not probe_wave2_rpc:
                    results["import_fx_scene_supported"] = False
                elif exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} malformed import_fx_scene_json expected -32602, got {exc}") from exc
                else:
                    if (client2.list_pitch_zones().get("zones") or []) != zones_before_bad:
                        raise AssertionError(f"{exe_path.name} malformed import_fx_scene_json mutated pitch zones")
                    parsed_roundtrip = dict(parsed_mod)
                    pz_list = [dict(z) for z in (parsed_roundtrip.get("pitch_zones") or []) if isinstance(z, dict)]
                    pz_list.append({
                        "id": "e2e_imported_zone",
                        "min_x": 32,
                        "max_x": 88,
                        "min_y": 40,
                        "max_y": 140,
                        "require_possession": False,
                        "cooldown_frames": 30,
                        "archetype": "overdrive_aura",
                        "emitter_id": "goal_fountain_gold",
                        "enabled": True,
                    })
                    parsed_roundtrip["pitch_zones"] = pz_list
                    imp_res = client2.import_fx_scene_json(json.dumps(parsed_roundtrip))
                    if not imp_res.get("accepted"):
                        raise AssertionError(f"{exe_path.name} import_fx_scene_json rejected valid payload: {imp_res}")
                    zids_imported = [str(z.get("id") or "") for z in (client2.list_pitch_zones().get("zones") or []) if isinstance(z, dict)]
                    if "e2e_imported_zone" not in zids_imported:
                        raise AssertionError(f"{exe_path.name} import_fx_scene_json did not apply e2e_imported_zone: {zids_imported}")
                    results["import_fx_scene_supported"] = True
            else:
                raise AssertionError(f"{exe_path.name} accepted malformed JSON in import_fx_scene_json")
            clr_z = client2.clear_pitch_zones()
            if not clr_z.get("accepted") or not clr_z.get("cleared"):
                raise AssertionError(f"{exe_path.name} clear_pitch_zones rejected: {clr_z}")
            pz_cleared = client2.list_pitch_zones()
            if int(pz_cleared.get("count", -1)) != 0:
                raise AssertionError(f"{exe_path.name} clear_pitch_zones did not clear zones: {pz_cleared}")
            results["pitch_zones_supported"] = True
            results["pitch_zones_showcase_count"] = len(zids)
        elif probe_wave2_rpc:
            raise AssertionError(f"{exe_path.name} missing `list_pitch_zones` / `set_pitch_zone` RPC")
        else:
            results["pitch_zones_supported"] = False
            exp_fallback = client2.export_fx_scene_json()
            if exp_fallback:
                parsed_fb = json.loads(str(exp_fallback.get("json") or "{}"))
                if parsed_fb.get("schema_version") != 1:
                    raise AssertionError(f"{exe_path.name} invalid export_fx_scene_json schema: {parsed_fb}")
                results["export_fx_scene_supported"] = True
            elif probe_wave2_rpc:
                raise AssertionError(f"{exe_path.name} missing `export_fx_scene_json` RPC")
            else:
                results["export_fx_scene_supported"] = False

        # Smooth WeatherCrossFadeState preset transition checks
        for w_next in ("stadium_snow", "dusk_sunset", "night_championship", "clear"):
            wres = client2.trigger_weather(w_next, intensity=0.85 if w_next != "clear" else 0.0)
            if not wres.get("accepted"):
                raise AssertionError(f"{exe_path.name} weather cross-fade trigger failed for {w_next}: {wres}")
        snap_xfade = client2.get_telemetry()
        arena_xfade = snap_xfade.get("arena_telemetry") or {}
        if int(arena_xfade.get("overflow_count", 0) or 0) != 0:
            raise AssertionError(f"{exe_path.name} reported arena overflow during weather cross-fade: {arena_xfade}")
        prof_xfade = snap_xfade.get("profiler") or {}
        if probe_wave2_rpc:
            if "p99_frame_us" not in prof_xfade or "within_60hz_budget_pct" not in prof_xfade:
                raise AssertionError(f"{exe_path.name} missing Sprint 5 profiler fields (p99_frame_us / within_60hz_budget_pct): {prof_xfade}")
            if "tension_scalar" not in snap_xfade or not (1.0 <= float(snap_xfade["tension_scalar"]) <= 1.35):
                raise AssertionError(f"{exe_path.name} invalid tension_scalar in Rebirth mode: {snap_xfade.get('tension_scalar')}")
        results["weather_crossfade_transition_ok"] = True

        sub = client2.subscribe_telemetry(interval_frames=1)
        if not sub.get("subscribed"):
            raise AssertionError(f"subscribe_telemetry failed: {sub}")
        time.sleep(0.25)
        notes = client2.poll_notifications()
        for note in notes:
            ring.push(note)
        results["rebirth_fx_unlocked"] = True
        results["boss_moment"] = boss_res.get("archetype", "overdrive_aura")
        results["latest_frame"] = (client2.latest_telemetry or {}).get("frame_index")
        results["ring_samples"] = ring.summary()["sample_count"]
    finally:
        if client2 is not None:
            client2.disconnect()
        proc2.terminate()
        try:
            proc2.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            proc2.kill()
            proc2.wait(timeout=2.0)

    # 3. Direct Rebirth Showcase auto-attach mode (--mod-pack examples/rebirth_showcase_kit --difficulty story)
    showcase_dir = REPO_ROOT / "examples" / "rebirth_showcase_kit"
    if showcase_dir.is_dir():
        port_sc = _reserve_loopback_port()
        cmd_sc = [
            str(exe_path),
            str(pack_path),
            "--resume",
            str(save_path),
            "--difficulty",
            "story",
            "--mod-pack",
            str(showcase_dir),
            "--no-audio",
            "--supervisory-port",
            str(port_sc),
        ]
        proc_sc = subprocess.Popen(cmd_sc, cwd=build_dir, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        client_sc: studio.LiveEngineSupervisorClient | None = None
        try:
            client_sc = _connect_with_retry(port_sc, proc_sc)
            ping_sc = client_sc.ping()
            if ping_sc.get("original_rules_locked", True):
                raise AssertionError(f"{exe_path.name} Showcase boot expected original_rules_locked=False, got {ping_sc}")
            snap_sc = client_sc.get_telemetry()
            sh_sc = snap_sc.get("script_hooks") or {}
            rules_sc = int(sh_sc.get("rules_loaded", 0) or 0)
            if rules_sc < 8:
                raise AssertionError(f"{exe_path.name} Showcase boot expected rules_loaded >= 8 (incl. late_clutch_overdrive & penalty_box_special_flare), got {snap_sc}")
            em_sc = client_sc.list_emitter_profiles()
            em_profs_sc = em_sc.get("profiles") or []
            if len(em_profs_sc) < 2:
                raise AssertionError(f"{exe_path.name} Showcase boot expected >=2 emitter profiles, got {em_sc}")
            pz_sc = client_sc.list_pitch_zones()
            pz_list_sc = pz_sc.get("zones") or []
            if len(pz_list_sc) < 2:
                raise AssertionError(f"{exe_path.name} Showcase boot expected >=2 pitch zones, got {pz_sc}")
            trace_sc = client_sc.get_event_trace(since_sequence=0)
            if not trace_sc or "events" not in trace_sc:
                raise AssertionError(f"{exe_path.name} Showcase boot invalid get_event_trace: {trace_sc}")
            uni_sc = client_sc.get_active_shader_uniforms()
            if not uni_sc or "u_boss_intensity" not in uni_sc:
                raise AssertionError(f"{exe_path.name} Showcase boot invalid get_active_shader_uniforms: {uni_sc}")
            exp_sc = client_sc.export_fx_scene_json()
            doc_sc = json.loads(str(exp_sc.get("json") or "{}"))
            rule_ids_sc = [str(r.get("id") or "") for r in (doc_sc.get("rules") or []) if isinstance(r, dict)]
            if "late_clutch_overdrive" not in rule_ids_sc or "penalty_box_special_flare" not in rule_ids_sc:
                raise AssertionError(f"{exe_path.name} Showcase boot missing conditional showcase rules: {rule_ids_sc}")
            if doc_sc.get("schema_version") != 1 or len(doc_sc.get("pitch_zones") or []) < 2:
                raise AssertionError(f"{exe_path.name} Showcase boot export_fx_scene_json missing showcase zones: {doc_sc}")
            imp_sc = client_sc.import_fx_scene_json(json.dumps(doc_sc))
            if not imp_sc.get("accepted") or int(imp_sc.get("pitch_zones_count", 0) or 0) < 2:
                raise AssertionError(f"{exe_path.name} Showcase boot import_fx_scene_json round-trip failed: {imp_sc}")
            # set_render_layers mask toggle + -32602 empty validation + reset_fx_scene restore
            try:
                client_sc.set_render_layers()
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} empty set_render_layers expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted empty set_render_layers")
            rl_set = client_sc.set_render_layers(lights=False, custom_shader=False)
            rl_obj = rl_set.get("render_layers") or {}
            if not rl_set.get("accepted") or rl_obj.get("lights") is not False or rl_obj.get("custom_shader") is not False:
                raise AssertionError(f"{exe_path.name} set_render_layers unexpected result: {rl_set}")
            snap_rl = client_sc.get_telemetry()
            if (snap_rl.get("render_layers") or {}).get("lights") is not False:
                raise AssertionError(f"{exe_path.name} telemetry.render_layers did not reflect lights=false: {snap_rl}")
            client_sc.reset_fx_scene()
            snap_rl_reset = client_sc.get_telemetry()
            expected_all_true = {"lights": True, "particles": True, "shockwaves": True, "weather": True, "custom_shader": True}
            if snap_rl_reset.get("render_layers") != expected_all_true:
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore render_layers: {snap_rl_reset}")
            # set_render_layers preset modes + -32602 invalid preset + export_replay_fx_json
            try:
                client_sc.set_render_layers(preset="unknown_preset_999")
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} invalid render layer preset expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted invalid render layer preset")
            for pname, pexpect in (
                ("lights_only", {"lights": True, "particles": False, "shockwaves": False, "weather": False, "custom_shader": False}),
                ("clean_fx", {"lights": False, "particles": False, "shockwaves": False, "weather": False, "custom_shader": False}),
                ("particles_only", {"lights": False, "particles": True, "shockwaves": False, "weather": False, "custom_shader": False}),
                ("full", expected_all_true),
            ):
                pres_res = client_sc.set_render_layers(preset=pname)
                if pres_res.get("render_layers") != pexpect:
                    raise AssertionError(f"{exe_path.name} set_render_layers(preset={pname}) mismatch: {pres_res}")
            rfx_sc = client_sc.export_replay_fx_json()
            if not rfx_sc or not rfx_sc.get("recorder_attached"):
                raise AssertionError(f"{exe_path.name} export_replay_fx_json missing recorder_attached: {rfx_sc}")
            rfx_doc_sc = json.loads(str(rfx_sc.get("json") or "{}"))
            if rfx_doc_sc.get("schema_version") != 1 or not isinstance(rfx_doc_sc.get("keyframes"), list):
                raise AssertionError(f"{exe_path.name} export_replay_fx_json invalid JSON payload: {rfx_doc_sc}")
            if int(rfx_sc.get("replay_fx_capacity", 0) or 0) != 128:
                raise AssertionError(f"{exe_path.name} export_replay_fx_json missing replay_fx_capacity=128: {rfx_sc}")
            rfx_inc = client_sc.export_replay_fx_json(since_sequence=0, limit=2)
            rfx_inc_kfs = json.loads(str(rfx_inc.get("json") or "{}")).get("keyframes") or []
            if len(rfx_inc_kfs) > 2 or int(rfx_inc.get("replay_fx_capacity", 0) or 0) != 128:
                raise AssertionError(f"{exe_path.name} filtered export_replay_fx_json(limit=2) failed: {rfx_inc}")
            try:
                client_sc.export_replay_fx_json(limit=0)
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} export_replay_fx_json(limit=0) expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted export_replay_fx_json(limit=0)")
            results["render_layers_supported"] = True
            results["render_layer_presets_supported"] = True
            results["export_replay_fx_supported"] = True
            results["export_replay_fx_filtered_supported"] = True

            # Sprint 7 Wave A + Sprint 6 Wave C: list_mod_shaders, atomic shader_name swap, peak ECS + reset_profiler_metrics
            ms_sc = client_sc.list_mod_shaders()
            ms_names = [str(s.get("name") or "") for s in (ms_sc.get("shaders") or []) if isinstance(s, dict) and s.get("valid")]
            expected_shaders = ["night_stadium_bloom", "retro_scanlines_vignette", "stadium_golden_hour"]
            if not ms_sc.get("mod_pack_active") or ms_names != expected_shaders:
                raise AssertionError(f"{exe_path.name} list_mod_shaders expected {expected_shaders}, got {ms_sc}")
            try:
                client_sc.set_custom_shader(shader_name="../escape_shader.glsl")
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} traversal shader_name expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted traversal shader_name")
            for swap_target in ("retro_scanlines_vignette.glsl", "stadium_golden_hour.glsl"):
                swap_res = client_sc.set_custom_shader(shader_name=swap_target)
                if not swap_res.get("accepted") or not swap_res.get("validation_ok"):
                    raise AssertionError(f"{exe_path.name} shader_name swap ({swap_target}) failed: {swap_res}")

            snap_peaks = client_sc.get_telemetry()
            prof_peaks = snap_peaks.get("profiler") or {}
            arena_peaks = snap_peaks.get("arena_telemetry") or {}
            for pk in ("min_frame_us", "max_frame_us"):
                if pk not in prof_peaks:
                    raise AssertionError(f"{exe_path.name} profiler missing {pk}: {prof_peaks}")
            for ak in ("peak_lights", "peak_particles", "peak_shockwaves", "peak_auras", "total_events_dispatched"):
                if ak not in arena_peaks:
                    raise AssertionError(f"{exe_path.name} arena_telemetry missing {ak}: {arena_peaks}")

            rst_prof = client_sc.reset_profiler_metrics()
            if not rst_prof.get("accepted") or not rst_prof.get("reset"):
                raise AssertionError(f"{exe_path.name} reset_profiler_metrics rejected: {rst_prof}")
            snap_after_rst = client_sc.get_telemetry()
            arena_after_rst = snap_after_rst.get("arena_telemetry") or {}
            for ak in ("peak_lights", "peak_particles", "peak_shockwaves", "peak_auras"):
                if int(arena_after_rst.get(ak, -1)) != 0:
                    raise AssertionError(f"{exe_path.name} reset_profiler_metrics did not reset {ak}: {arena_after_rst}")
            results["mod_shaders_supported"] = True
            results["mod_shaders_count"] = len(ms_names)
            results["reset_profiler_metrics_supported"] = True

            # Sprint 7 Wave B/C & Sprint 8 Wave A: manifest presets, get_ecs_entity_summary, fx_scene_digest & rule_diagnostics
            mf_sc = client_sc.get_foundation_manifest()
            weather_presets_sc = mf_sc.get("available_weather_presets") or []
            if len(weather_presets_sc) < 8 or "fog_derby" not in weather_presets_sc or mf_sc.get("available_render_layer_presets") != ["full", "lights_only", "clean_fx", "particles_only"]:
                raise AssertionError(f"{exe_path.name} manifest missing Sprint 8 presets: {mf_sc}")
            if "rule_diagnostics" not in trace_sc:
                raise AssertionError(f"{exe_path.name} get_event_trace missing rule_diagnostics: {trace_sc}")
            sum_sc0 = client_sc.get_ecs_entity_summary()
            digest_sc0 = str(sum_sc0.get("fx_scene_digest") or "")
            if len(digest_sc0) != 16 or (client_sc.get_telemetry().get("arena_telemetry") or {}).get("fx_scene_digest") != digest_sc0:
                raise AssertionError(f"{exe_path.name} fx_scene_digest mismatch: {sum_sc0}")
            client_sc.set_render_layers(preset="lights_only")
            digest_sc1 = str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "")
            if digest_sc1 == digest_sc0:
                raise AssertionError(f"{exe_path.name} fx_scene_digest did not change after set_render_layers")
            try:
                client_sc.import_fx_scene_json("{broken_fx_scene")
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} malformed import_fx_scene_json expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted malformed import_fx_scene_json")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_sc1:
                raise AssertionError(f"{exe_path.name} malformed import_fx_scene_json altered fx_scene_digest")

            # Sprint 6 Wave C: Manifest pool_caps/sandbox_shader_uniforms/rule_count + atomic dry_run RPC checks
            if int(mf_sc.get("replay_fx_capacity", 0) or 0) != 128 or int(mf_sc.get("rule_count", 0) or 0) < 8 or int(mf_sc.get("required_zone_rule_count", 0) or 0) < 1:
                raise AssertionError(f"{exe_path.name} manifest missing Sprint 8/9 counts: {mf_sc}")
            if not isinstance(mf_sc.get("pool_caps"), dict) or not isinstance(mf_sc.get("sandbox_shader_uniforms"), list):
                raise AssertionError(f"{exe_path.name} manifest missing pool_caps or sandbox_shader_uniforms: {mf_sc}")

            dr_scene_res = client_sc.import_fx_scene_json(json.dumps(doc_sc), dry_run=True)
            if not dr_scene_res.get("dry_run") or dr_scene_res.get("accepted") is not False:
                raise AssertionError(f"{exe_path.name} import_fx_scene_json(dry_run=True) unexpected result: {dr_scene_res}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_sc1:
                raise AssertionError(f"{exe_path.name} import_fx_scene_json(dry_run=True) mutated fx_scene_digest")
            try:
                client_sc.import_fx_scene_json("{broken_dry_run", dry_run=True)
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} malformed dry_run import expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted malformed dry_run import")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_sc1:
                raise AssertionError(f"{exe_path.name} malformed dry_run import altered fx_scene_digest")

            cs_before = (client_sc.get_telemetry().get("custom_shader") or {}).get("path")
            sh_dr = client_sc.set_custom_shader(shader_name="night_stadium_bloom.glsl", dry_run=True)
            if not sh_dr.get("dry_run") or sh_dr.get("accepted") is not False or not sh_dr.get("validation_ok"):
                raise AssertionError(f"{exe_path.name} set_custom_shader(dry_run=True) unexpected: {sh_dr}")
            if (client_sc.get_telemetry().get("custom_shader") or {}).get("path") != cs_before:
                raise AssertionError(f"{exe_path.name} set_custom_shader(dry_run=True) mutated active shader")

            hr_gen_before = int((client_sc.get_telemetry().get("hot_reload") or {}).get("generation", 0) or 0)
            rl_dr = client_sc.reload_mod_pack(showcase_dir, dry_run=True)
            if not rl_dr.get("dry_run") or rl_dr.get("reloaded"):
                raise AssertionError(f"{exe_path.name} reload_mod_pack(dry_run=True) unexpected: {rl_dr}")
            if int((client_sc.get_telemetry().get("hot_reload") or {}).get("generation", 0) or 0) != hr_gen_before:
                raise AssertionError(f"{exe_path.name} reload_mod_pack(dry_run=True) mutated hot_reload.generation")

            # Sprint 6 Wave D: live dry_run_passed_count / dry_run_rejected_count telemetry & manifest counters
            hr_dr = (client_sc.get_telemetry().get("hot_reload") or {})
            mf_dr = client_sc.get_foundation_manifest()
            pass_cnt = int(hr_dr.get("dry_run_passed_count", -1))
            rej_before = int(hr_dr.get("dry_run_rejected_count", -1))
            if pass_cnt < 3 or rej_before < 1:
                raise AssertionError(f"{exe_path.name} expected dry_run_passed_count>=3 & dry_run_rejected_count>=1, got {hr_dr}")
            if int(mf_dr.get("dry_run_passed_count", -1)) != pass_cnt or int(mf_dr.get("dry_run_rejected_count", -1)) != rej_before:
                raise AssertionError(f"{exe_path.name} manifest dry_run counters mismatch hot_reload: mf={mf_dr} hr={hr_dr}")
            try:
                client_sc.set_custom_shader(shader_name="../escape_dry_run.glsl", dry_run=True)
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} bad shader dry_run expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted traversal shader dry_run")
            rej_after = int(((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_rejected_count", -1)))
            if rej_after != rej_before + 1:
                raise AssertionError(f"{exe_path.name} expected dry_run_rejected_count to increment to {rej_before + 1}, got {rej_after}")
            if (client_sc.get_telemetry().get("custom_shader") or {}).get("path") != cs_before:
                raise AssertionError(f"{exe_path.name} rejected shader dry_run mutated active shader")

            # Sprint 7 Wave A: enriched get_ecs_entity_summary + parameterized trigger_emitter + universal dry_run parity
            sum_wave_a = client_sc.get_ecs_entity_summary()
            for ek in ("custom_glsl_active", "weather_preset_id", "camera_zoom"):
                if ek not in sum_wave_a:
                    raise AssertionError(f"{exe_path.name} get_ecs_entity_summary missing '{ek}': {sum_wave_a}")
            digest_u0 = str(sum_wave_a.get("fx_scene_digest") or "")
            weather_u0 = str(client_sc.get_telemetry().get("active_weather") or "")
            pass_u0 = int((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_passed_count", 0))
            rej_u0 = int((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_rejected_count", 0))

            dr_sl = client_sc.set_spot_light(entity_id=100099, x=144.0, y=40.0, intensity=2.0, dry_run=True)
            dr_wt = client_sc.set_weather("stadium_snow", intensity=0.7, dry_run=True)
            dr_em = client_sc.trigger_emitter("gold_spark_burst", x=180.0, y=96.0, intensity=2.0, dry_run=True)
            if not (dr_sl.get("dry_run") and dr_wt.get("dry_run") and dr_em.get("dry_run")):
                raise AssertionError(f"{exe_path.name} universal dry_run missing dry_run=True: sl={dr_sl} wt={dr_wt} em={dr_em}")
            if str(client_sc.get_telemetry().get("active_weather") or "") != weather_u0:
                raise AssertionError(f"{exe_path.name} set_weather(dry_run=True) mutated active_weather")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_u0:
                raise AssertionError(f"{exe_path.name} universal dry_run mutated fx_scene_digest")
            pass_u1 = int((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_passed_count", 0))
            if pass_u1 != pass_u0 + 3:
                raise AssertionError(f"{exe_path.name} expected +3 universal dry_run passes ({pass_u0}->{pass_u1})")

            for bad_label, bad_call in (
                ("bad_spot_intensity", lambda: client_sc.set_spot_light(intensity=99.0, dry_run=True)),
                ("bad_weather_kind", lambda: client_sc.set_weather("invalid_storm", dry_run=True)),
                ("bad_emitter_x", lambda: client_sc.trigger_emitter("gold_spark_burst", x=300.0, y=100.0, dry_run=True)),
                ("bad_emitter_intensity", lambda: client_sc.trigger_emitter("gold_spark_burst", x=100.0, y=100.0, intensity=9.9, dry_run=True)),
            ):
                try:
                    bad_call()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_label}")
            rej_u1 = int((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_rejected_count", 0))
            if rej_u1 != rej_u0 + 4:
                raise AssertionError(f"{exe_path.name} expected +4 universal dry_run rejections ({rej_u0}->{rej_u1})")

            em_live = client_sc.trigger_emitter("gold_spark_burst", x=200.0, y=112.0, intensity=2.0)
            if not em_live.get("accepted") or abs(float(em_live.get("intensity", 0.0)) - 2.0) > 1e-3:
                raise AssertionError(f"{exe_path.name} parameterized trigger_emitter failed: {em_live}")

            # Sprint 7 Wave C: set_shader_uniforms + filtered export_replay_fx live parity
            digest_s0 = str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "")
            su_dr = client_sc.set_shader_uniforms(
                bloom_boost=0.8,
                vignette_strength=0.4,
                grade_warmth=0.35,
                dry_run=True,
            )
            if not su_dr.get("dry_run") or su_dr.get("accepted") is not False:
                raise AssertionError(f"{exe_path.name} set_shader_uniforms(dry_run=True) unexpected: {su_dr}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_s0:
                raise AssertionError(f"{exe_path.name} set_shader_uniforms(dry_run=True) mutated fx_scene_digest")
            for bad_su_label, bad_su_fn in (
                ("out_of_range_bloom", lambda: client_sc.set_shader_uniforms(bloom_boost=3.5)),
                ("empty_uniforms", lambda: client_sc.set_shader_uniforms()),
            ):
                try:
                    bad_su_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_su_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_su_label}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_s0:
                raise AssertionError(f"{exe_path.name} rejected set_shader_uniforms mutated fx_scene_digest")

            su_live = client_sc.set_shader_uniforms(bloom_boost=0.8, vignette_strength=0.4, grade_warmth=0.35)
            if not su_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} live set_shader_uniforms rejected: {su_live}")
            uni_after = client_sc.get_active_shader_uniforms()
            if abs(float(uni_after.get("u_bloom_boost", -1.0)) - 0.8) > 1e-3 or abs(float(uni_after.get("u_grade_warmth", -9.0)) - 0.35) > 1e-3:
                raise AssertionError(f"{exe_path.name} get_active_shader_uniforms mismatch after set_shader_uniforms: {uni_after}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") == digest_s0:
                raise AssertionError(f"{exe_path.name} live set_shader_uniforms did not update fx_scene_digest")

            rfx_filt = client_sc.export_replay_fx(min_frame=0, max_frame=1000, kind="boss_moment", limit=8)
            if not rfx_filt or not rfx_filt.get("recorder_attached"):
                raise AssertionError(f"{exe_path.name} export_replay_fx filtered call failed: {rfx_filt}")
            try:
                client_sc.export_replay_fx(min_frame=50, max_frame=10)
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} invalid min_frame>max_frame expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted min_frame > max_frame")

            client_sc.reset_fx_scene()
            results["shader_uniforms_and_replay_filter_verified"] = True

            # Sprint 7 Wave D: arena_telemetry.pool_eviction_count saturation/reset + set_camera_director bounds
            if "pool_eviction_count" not in ((client_sc.get_telemetry().get("arena_telemetry") or {})):
                raise AssertionError(f"{exe_path.name} missing arena_telemetry.pool_eviction_count")
            client_sc.reset_profiler_metrics()
            for _ in range(36):
                client_sc.trigger_emitter("goal_fountain_gold", x=128.0, y=112.0, intensity=2.0)
            ev_sat = int(((client_sc.get_telemetry().get("arena_telemetry") or {}).get("pool_eviction_count", 0)))
            if ev_sat <= 0:
                raise AssertionError(f"{exe_path.name} expected pool_eviction_count > 0 after pool saturation, got {ev_sat}")
            client_sc.reset_fx_scene()
            client_sc.reset_profiler_metrics()
            ev_rst = int(((client_sc.get_telemetry().get("arena_telemetry") or {}).get("pool_eviction_count", -1)))
            if ev_rst != 0:
                raise AssertionError(f"{exe_path.name} expected pool_eviction_count == 0 after reset_profiler_metrics, got {ev_rst}")

            digest_c0 = str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "")
            cam_dr = client_sc.set_camera_director(camera_zoom=1.25, pan_x=12.0, pan_y=-8.0, dry_run=True)
            if not cam_dr.get("dry_run") or cam_dr.get("accepted") is not False:
                raise AssertionError(f"{exe_path.name} set_camera_director(dry_run=True) unexpected: {cam_dr}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_c0:
                raise AssertionError(f"{exe_path.name} set_camera_director(dry_run=True) mutated fx_scene_digest")
            for bad_cam_label, bad_cam_fn in (
                ("out_of_range_zoom", lambda: client_sc.set_camera_director(camera_zoom=2.5, dry_run=True)),
                ("out_of_range_pan_x", lambda: client_sc.set_camera_director(camera_zoom=1.1, pan_x=128.0, dry_run=True)),
            ):
                try:
                    bad_cam_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_cam_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_cam_label}")
            cam_live = client_sc.set_camera_director(camera_zoom=1.25, pan_x=12.0, pan_y=-8.0)
            if not cam_live.get("accepted") or abs(float(cam_live.get("zoom", 0.0)) - 1.25) > 1e-3:
                raise AssertionError(f"{exe_path.name} live set_camera_director failed: {cam_live}")
            client_sc.reset_fx_scene()
            results["pool_eviction_and_camera_director_verified"] = True

            # Sprint 8 Wave A: fog_derby weather preset, prioritized pitch zones + inverted bounds check,
            # and universal dry_run=true non-mutation sweep across all remaining mutation RPCs
            sum_w8_before = client_sc.get_ecs_entity_summary()
            digest_w8 = str(sum_w8_before.get("fx_scene_digest") or "")
            weather_id_w8_before = int(sum_w8_before.get("weather_preset_id", 0))
            zones_w8_before = client_sc.list_pitch_zones().get("zones") or []
            pass_w8_0 = int((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_passed_count", 0))
            dry_probes = (
                ("set_environment_lighting", lambda: client_sc.set_environment_lighting(ambient_r=0.5, vignette_boost=0.4, dry_run=True)),
                ("spawn_point_light", lambda: client_sc.spawn_point_light(entity_id=100099, x=128.0, y=120.0, radius=80.0, dry_run=True)),
                ("clear_point_lights", lambda: client_sc.clear_point_lights(dry_run=True)),
                ("clear_spot_lights", lambda: client_sc.clear_spot_lights(dry_run=True)),
                ("trigger_particle_burst", lambda: client_sc.trigger_particle_burst(x=128.0, y=120.0, count=16, dry_run=True)),
                ("set_shader_preset", lambda: client_sc.set_shader_preset("crt_scanlines", dry_run=True)),
                ("clear_custom_shader", lambda: client_sc.clear_custom_shader(dry_run=True)),
                ("trigger_boss_moment", lambda: client_sc.trigger_boss_moment("overdrive_aura", dry_run=True)),
                ("clear_camera_override", lambda: client_sc.clear_camera_override(dry_run=True)),
                ("reset_fx_scene", lambda: client_sc.reset_fx_scene(dry_run=True)),
                ("set_pitch_zone", lambda: client_sc.set_pitch_zone("dr_zone", 60, 140, 60, 160, priority=300, dry_run=True)),
                ("add_pitch_zone", lambda: client_sc.add_pitch_zone("dr_zone2", 60, 140, 60, 160, priority=300, dry_run=True)),
                ("clear_pitch_zones", lambda: client_sc.clear_pitch_zones(dry_run=True)),
                ("set_render_layers", lambda: client_sc.set_render_layers(preset="clean_fx", dry_run=True)),
                ("reset_profiler_metrics", lambda: client_sc.reset_profiler_metrics(dry_run=True)),
                ("set_weather_fog_derby", lambda: client_sc.set_weather("fog_derby", intensity=0.85, dry_run=True)),
            )
            for dr_name, dr_call in dry_probes:
                dr_out = dr_call()
                if not dr_out.get("dry_run") or dr_out.get("accepted") is not False:
                    raise AssertionError(f"{exe_path.name} {dr_name}(dry_run=True) unexpected: {dr_out}")
            sum_w8_after_dr = client_sc.get_ecs_entity_summary()
            if str(sum_w8_after_dr.get("fx_scene_digest") or "") != digest_w8:
                raise AssertionError(f"{exe_path.name} universal dry_run sweep mutated fx_scene_digest")
            if int(sum_w8_after_dr.get("weather_preset_id", -1)) != weather_id_w8_before:
                raise AssertionError(f"{exe_path.name} universal dry_run sweep mutated weather_preset_id")
            if len(client_sc.list_pitch_zones().get("zones") or []) != len(zones_w8_before):
                raise AssertionError(f"{exe_path.name} universal dry_run sweep mutated pitch_zones")
            pass_w8_1 = int((client_sc.get_telemetry().get("hot_reload") or {}).get("dry_run_passed_count", 0))
            if pass_w8_1 != pass_w8_0 + len(dry_probes):
                raise AssertionError(f"{exe_path.name} expected +{len(dry_probes)} universal dry_run passes ({pass_w8_0}->{pass_w8_1})")

            fog_res = client_sc.set_weather("fog_derby", intensity=0.85)
            if not fog_res.get("accepted") or fog_res.get("weather") != "fog_derby":
                raise AssertionError(f"{exe_path.name} live set_weather(fog_derby) rejected: {fog_res}")
            if int(client_sc.get_ecs_entity_summary().get("weather_preset_id", -1)) != 7:
                raise AssertionError(f"{exe_path.name} ecs_summary weather_preset_id expected 7 (fog_derby)")

            try:
                client_sc.add_pitch_zone("bad_inv_zone", 180, 80, 60, 160, priority=100)
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} inverted pitch zone expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted inverted pitch zone bounds")

            pz_prio = client_sc.add_pitch_zone("prio_fog_box", 40, 110, 60, 170, archetype="overdrive_aura", priority=500)
            if not pz_prio.get("accepted"):
                raise AssertionError(f"{exe_path.name} prioritized add_pitch_zone failed: {pz_prio}")
            client_sc.reset_fx_scene()
            results["fog_derby_priority_and_universal_dry_run_verified"] = True

            # Sprint 8 Wave B (13A-13B): arena high-water marks, rule_diagnostics telemetry, and read-only diff_fx_scene
            telem_13 = client_sc.get_telemetry()
            ab_13 = telem_13.get("arena_telemetry") or {}
            for hk in ("scratch_high_water_pct", "match_arena_peak_bytes"):
                if hk not in ab_13:
                    raise AssertionError(f"{exe_path.name} arena_telemetry missing '{hk}': {ab_13}")
            for diag_name, diag_obj in (
                ("get_telemetry", telem_13.get("rule_diagnostics") or {}),
                ("get_ecs_entity_summary", client_sc.get_ecs_entity_summary().get("rule_diagnostics") or {}),
                ("get_event_trace", client_sc.get_event_trace().get("rule_diagnostics") or {}),
            ):
                for rk in ("suppressed_cooldown_count", "priority_preempt_count", "last_fired_rule_priority"):
                    if rk not in diag_obj:
                        raise AssertionError(f"{exe_path.name} {diag_name} rule_diagnostics missing '{rk}': {diag_obj}")

            exp_live = client_sc.export_fx_scene_json()
            live_json = str(exp_live.get("json") or "")
            diff_match_res = client_sc.diff_fx_scene(live_json)
            if not diff_match_res or not diff_match_res.get("digest_match") or diff_match_res.get("weather_changed") or diff_match_res.get("zones_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene(live_json) expected exact MATCH: {diff_match_res}")

            cand_doc = json.loads(live_json)
            cand_doc["weather"] = {"kind": "fog_derby", "intensity": 0.85}
            cand_zones = list(cand_doc.get("pitch_zones") or [])
            cand_zones.append({
                "id": "diff_cand_zone",
                "min_x": 80,
                "max_x": 160,
                "min_y": 60,
                "max_y": 160,
                "require_possession": False,
                "cooldown_frames": 90,
                "archetype": "overdrive_aura",
                "enabled": True,
                "priority": 400,
            })
            cand_doc["pitch_zones"] = cand_zones
            digest_before_diff = str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "")
            diff_delta_res = client_sc.diff_fx_scene(json.dumps(cand_doc))
            if (
                not diff_delta_res
                or diff_delta_res.get("digest_match")
                or not diff_delta_res.get("weather_changed")
                or not diff_delta_res.get("zones_changed")
            ):
                raise AssertionError(f"{exe_path.name} diff_fx_scene(cand_doc) expected weather_changed & zones_changed: {diff_delta_res}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_before_diff:
                raise AssertionError(f"{exe_path.name} diff_fx_scene mutated live fx_scene_digest")

            for bad_diff_label, bad_diff_payload in (
                ("malformed_json", "{broken_scene"),
                ("forbidden_glsl", json.dumps({"schema_version": 1, "custom_shader": {"active": True, "source": "#version 330 core\nvoid main(){while(true){}}"}})),
            ):
                try:
                    client_sc.diff_fx_scene(bad_diff_payload)
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} diff_fx_scene({bad_diff_label}) expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} diff_fx_scene accepted invalid {bad_diff_label}")

            client_sc.reset_profiler_metrics()
            ab_after_rst = (client_sc.get_telemetry().get("arena_telemetry") or {})
            if float(ab_after_rst.get("scratch_high_water_pct", 0.0)) < 0.0:
                raise AssertionError(f"{exe_path.name} invalid scratch_high_water_pct after reset: {ab_after_rst}")
            results["sprint8_wave_b_verified"] = True

            # Sprint 8 Wave C (13C-14A): stage_cache + hot_reload.poll_count/reload_count,
            # shader_morph + morph_frames validation/dry_run/live + ambient_rig weather parity
            for src_name, src_obj in (
                ("get_telemetry", telem_13),
                ("get_ecs_entity_summary", client_sc.get_ecs_entity_summary()),
            ):
                sc_obj = src_obj.get("stage_cache") or {}
                hr_obj = src_obj.get("hot_reload") or {}
                sm_obj = src_obj.get("shader_morph") or {}
                ar_obj = src_obj.get("ambient_rig") or {}
                for k in ("populated_stage_count", "cache_hits", "cache_misses", "stage_switches", "active_stage_id"):
                    if k not in sc_obj:
                        raise AssertionError(f"{exe_path.name} {src_name} stage_cache missing '{k}': {sc_obj}")
                for k in ("poll_count", "reload_count"):
                    if k not in hr_obj:
                        raise AssertionError(f"{exe_path.name} {src_name} hot_reload missing '{k}': {hr_obj}")
                for k in ("active", "remaining_frames", "total_frames", "progress_pct"):
                    if k not in sm_obj:
                        raise AssertionError(f"{exe_path.name} {src_name} shader_morph missing '{k}': {sm_obj}")
                if "id" not in ar_obj or "floodlight_count" not in ar_obj:
                    raise AssertionError(f"{exe_path.name} {src_name} ambient_rig missing keys: {ar_obj}")

            for bad_label, bad_mf in (("neg", -1), ("over_max", 301), ("bool", True)):
                try:
                    client_sc.call(
                        "set_shader_uniforms",
                        {"bloom_boost": 0.9, "morph_frames": bad_mf, "dry_run": True},
                    )
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} morph_frames={bad_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid morph_frames={bad_label}")

            morph_dr = client_sc.set_shader_uniforms(bloom_boost=1.0, morph_frames=45, dry_run=True)
            if not morph_dr.get("dry_run") or morph_dr.get("accepted") is not False or morph_dr.get("morph_frames") != 45:
                raise AssertionError(f"{exe_path.name} set_shader_uniforms(morph_frames=45, dry_run=True) unexpected: {morph_dr}")
            if (client_sc.get_telemetry().get("shader_morph") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} set_shader_uniforms(dry_run=True) activated shader_morph")

            morph_live = client_sc.set_shader_uniforms(bloom_boost=1.0, vignette_strength=0.35, morph_frames=45)
            if not morph_live.get("accepted") or morph_live.get("morph_frames") != 45:
                raise AssertionError(f"{exe_path.name} live set_shader_uniforms(morph_frames=45) failed: {morph_live}")
            time.sleep(0.05)
            sm_after = (client_sc.get_telemetry().get("shader_morph") or {})
            if int(sm_after.get("total_frames", 0) or 0) != 45:
                raise AssertionError(f"{exe_path.name} expected shader_morph.total_frames==45, got {sm_after}")

            client_sc.set_weather("night_championship", intensity=0.85)
            ar_deadline = time.monotonic() + 2.0
            ar_night = (client_sc.get_ecs_entity_summary().get("ambient_rig") or {})
            while ar_night.get("id") != "floodlight_night" and time.monotonic() < ar_deadline:
                time.sleep(0.05)
                ar_night = (client_sc.get_ecs_entity_summary().get("ambient_rig") or {})
            if ar_night.get("id") != "floodlight_night" or int(ar_night.get("floodlight_count", 0) or 0) < 1:
                raise AssertionError(f"{exe_path.name} expected ambient_rig floodlight_night for night_championship: {ar_night}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            if (client_sc.get_telemetry().get("shader_morph") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not clear shader_morph")
            if ((client_sc.get_telemetry().get("ambient_rig") or {}).get("id")) != "daylight":
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore daylight ambient_rig")
            results["sprint8_wave_c_verified"] = True

            # Sprint 8 Wave D (14B): set_environment_lighting(ambient_rig, morph_frames) +
            # export_fx_scene_json / diff_fx_scene ambient_rig_changed & shader_morph_changed
            for bad_env_label, bad_env_call in (
                ("invalid_rig", lambda: client_sc.set_environment_lighting(ambient_rig="invalid_rig", dry_run=True)),
                ("over_max_morph", lambda: client_sc.set_environment_lighting(ambient_rig="sunset_amber", morph_frames=301, dry_run=True)),
            ):
                try:
                    bad_env_call()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} env_{bad_env_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid set_environment_lighting {bad_env_label}")

            digest_w8d0 = str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "")
            env_dr = client_sc.set_environment_lighting(ambient_rig="sunset_amber", morph_frames=24, dry_run=True)
            if (
                not env_dr.get("dry_run")
                or env_dr.get("accepted") is not False
                or env_dr.get("ambient_rig") != "sunset_amber"
                or env_dr.get("morph_frames") != 24
            ):
                raise AssertionError(f"{exe_path.name} set_environment_lighting(dry_run=True) unexpected: {env_dr}")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_w8d0:
                raise AssertionError(f"{exe_path.name} set_environment_lighting(dry_run=True) mutated fx_scene_digest")

            env_live = client_sc.set_environment_lighting(ambient_rig="sunset_amber", morph_frames=0)
            if not env_live.get("accepted") or env_live.get("ambient_rig") != "sunset_amber" or env_live.get("morph_frames") != 0:
                raise AssertionError(f"{exe_path.name} live set_environment_lighting(sunset_amber) failed: {env_live}")
            time.sleep(0.05)
            exp_w8d = client_sc.export_fx_scene_json()
            if (exp_w8d.get("ambient_rig") or {}).get("id") != "sunset_amber":
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing sunset_amber ambient_rig: {exp_w8d}")
            live_w8d_json = str(exp_w8d.get("json") or "")
            diff_w8d_match = client_sc.diff_fx_scene(live_w8d_json)
            if (
                not diff_w8d_match.get("digest_match")
                or diff_w8d_match.get("ambient_rig_changed")
                or diff_w8d_match.get("shader_morph_changed")
            ):
                raise AssertionError(f"{exe_path.name} diff_fx_scene roundtrip expected match: {diff_w8d_match}")

            cand_w8d = json.loads(live_w8d_json)
            cand_w8d.pop("hd2d_look_bundle", None)
            cand_w8d["ambient_rig"] = "floodlight_night"
            cand_w8d["shader_morph"] = {"active": True, "remaining_frames": 20, "total_frames": 24, "progress_pct": 16.7}
            diff_w8d_delta = client_sc.diff_fx_scene(json.dumps(cand_w8d))
            if (
                diff_w8d_delta.get("digest_match")
                or not diff_w8d_delta.get("ambient_rig_changed")
                or not diff_w8d_delta.get("shader_morph_changed")
            ):
                raise AssertionError(f"{exe_path.name} diff_fx_scene expected ambient_rig_changed & shader_morph_changed: {diff_w8d_delta}")
            client_sc.reset_fx_scene()
            time.sleep(0.05)
            results["sprint8_wave_d_verified"] = True

            # Sprint 9 Wave A (14C-14D): rule_diagnostics rig/morph counters & set_hd2d_camera
            telem_w9a = client_sc.get_telemetry()
            ecs_w9a = client_sc.get_ecs_entity_summary()
            for rd_src_name, rd_obj in (
                ("get_telemetry", telem_w9a.get("rule_diagnostics") or {}),
                ("get_ecs_entity_summary", ecs_w9a.get("rule_diagnostics") or {}),
            ):
                for rk in ("ambient_rig_transitions", "shader_morph_triggers"):
                    if rk not in rd_obj:
                        raise AssertionError(f"{exe_path.name} {rd_src_name} rule_diagnostics missing '{rk}': {rd_obj}")

            for bad_hd_label, bad_hd_payload in (
                ("empty", {"dry_run": True}),
                ("tilt_over_max", {"pitch_tilt_deg": 60.0, "dry_run": True}),
                ("fov_below_min", {"fov_deg": 10.0, "dry_run": True}),
                ("dof_over_max", {"dof_strength": 1.5, "dry_run": True}),
                ("unknown_key", {"unknown_cam_key": 1.0, "dry_run": True}),
            ):
                try:
                    client_sc.call("set_hd2d_camera", bad_hd_payload)
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} set_hd2d_camera({bad_hd_label}) expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid set_hd2d_camera({bad_hd_label})")

            digest_hd0 = str(ecs_w9a.get("fx_scene_digest") or "")
            hd_dr = client_sc.set_hd2d_camera(
                pitch_tilt_deg=18.0,
                fov_deg=36.0,
                camera_height=220.0,
                dof_focal_distance=200.0,
                dof_strength=0.45,
                dry_run=True,
            )
            if not hd_dr.get("dry_run") or hd_dr.get("accepted") is not False or not (hd_dr.get("hd2d_camera") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} set_hd2d_camera(dry_run=True) unexpected: {hd_dr}")
            if (client_sc.get_telemetry().get("hd2d_camera") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} set_hd2d_camera(dry_run=True) activated hd2d_camera")
            if str(client_sc.get_ecs_entity_summary().get("fx_scene_digest") or "") != digest_hd0:
                raise AssertionError(f"{exe_path.name} set_hd2d_camera(dry_run=True) mutated fx_scene_digest")

            hd_live = client_sc.set_hd2d_camera(
                pitch_tilt_deg=18.0,
                fov_deg=36.0,
                camera_height=220.0,
                dof_focal_distance=200.0,
                dof_strength=0.45,
            )
            if not hd_live.get("accepted") or not (hd_live.get("hd2d_camera") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} live set_hd2d_camera failed: {hd_live}")
            time.sleep(0.05)
            for hd_src_name, hd_obj in (
                ("get_telemetry", (client_sc.get_telemetry().get("hd2d_camera") or {})),
                ("get_ecs_entity_summary", (client_sc.get_ecs_entity_summary().get("hd2d_camera") or {})),
            ):
                if not hd_obj.get("active") or abs(float(hd_obj.get("pitch_tilt_deg", 0.0)) - 18.0) > 0.01:
                    raise AssertionError(f"{exe_path.name} {hd_src_name} hd2d_camera mismatch: {hd_obj}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            if (client_sc.get_telemetry().get("hd2d_camera") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not clear hd2d_camera")
            results["sprint9_wave_a_verified"] = True

            # Sprint 9 Wave B (15A-15B): HD-2D horizon_fog_density, ground_shadow_strength,
            # rule_diagnostics.hd2d_camera_triggers, diff_fx_scene.hd2d_camera_changed & PitchTriggerZone.hd2d_camera
            for rd_name, rd_node in (
                ("get_telemetry", (client_sc.get_telemetry().get("rule_diagnostics") or {})),
                ("get_ecs_entity_summary", (client_sc.get_ecs_entity_summary().get("rule_diagnostics") or {})),
            ):
                if "hd2d_camera_triggers" not in rd_node:
                    raise AssertionError(f"{exe_path.name} {rd_name} rule_diagnostics missing hd2d_camera_triggers: {rd_node}")

            for bad_label, bad_fn in (
                ("fog_over_max", lambda: client_sc.set_hd2d_camera(horizon_fog_density=1.5, dry_run=True)),
                ("shadow_below_min", lambda: client_sc.set_hd2d_camera(ground_shadow_strength=-0.1, dry_run=True)),
                ("zone_hd2d_bad_tilt", lambda: client_sc.set_pitch_zone("bad_hd_z", 40, 100, 50, 140, hd2d_camera={"pitch_tilt_deg": 75.0}, dry_run=True)),
            ):
                try:
                    bad_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_label}")

            hd2_dr = client_sc.set_hd2d_camera(
                pitch_tilt_deg=20.0,
                horizon_fog_density=0.35,
                ground_shadow_strength=0.55,
                dry_run=True,
            )
            if not hd2_dr.get("dry_run") or abs(float((hd2_dr.get("hd2d_camera") or {}).get("horizon_fog_density", 0.0)) - 0.35) > 1e-3:
                raise AssertionError(f"{exe_path.name} set_hd2d_camera(fog/shadow, dry_run=True) unexpected: {hd2_dr}")
            if (client_sc.get_telemetry().get("hd2d_camera") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} dry_run fog/shadow mutated live hd2d_camera")

            hd2_live = client_sc.set_hd2d_camera(
                pitch_tilt_deg=20.0,
                horizon_fog_density=0.35,
                ground_shadow_strength=0.55,
            )
            if not hd2_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} live set_hd2d_camera(fog/shadow) rejected: {hd2_live}")
            pz_hd = client_sc.add_pitch_zone(
                "w9b_hd2d_zone", 48, 120, 60, 160,
                priority=350,
                hd2d_camera={"pitch_tilt_deg": 24.0, "horizon_fog_density": 0.45, "ground_shadow_strength": 0.65},
            )
            if not pz_hd.get("accepted"):
                raise AssertionError(f"{exe_path.name} add_pitch_zone(hd2d_camera) failed: {pz_hd}")
            time.sleep(0.05)

            exp_w9b = client_sc.export_fx_scene_json()
            live_w9b_json = str(exp_w9b.get("json") or "")
            exp_w9b_doc = json.loads(live_w9b_json)
            if abs(float((exp_w9b_doc.get("hd2d_camera") or {}).get("horizon_fog_density", 0.0)) - 0.35) > 1e-3:
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing fog=0.35: {exp_w9b_doc.get('hd2d_camera')}")
            diff_w9b_match = client_sc.diff_fx_scene(live_w9b_json)
            if not diff_w9b_match.get("digest_match") or diff_w9b_match.get("hd2d_camera_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene roundtrip mismatch: {diff_w9b_match}")

            cand_w9b = json.loads(live_w9b_json)
            cand_w9b.pop("hd2d_look_bundle", None)
            cand_w9b["hd2d_camera"] = {"pitch_tilt_deg": 32.0, "horizon_fog_density": 0.70, "ground_shadow_strength": 0.80}
            diff_w9b_delta = client_sc.diff_fx_scene(json.dumps(cand_w9b))
            if diff_w9b_delta.get("digest_match") or not diff_w9b_delta.get("hd2d_camera_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene expected hd2d_camera_changed=True: {diff_w9b_delta}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            results["sprint9_wave_b_verified"] = True

            # Sprint 9 Wave C (15C): 60Hz HD-2D camera smoothstep morphing (`set_hd2d_camera` morph_frames,
            # `hd2d_camera_morph` telemetry/export/diff, and `PitchTriggerZone.hd2d_morph_frames`)
            for bad_label, bad_fn in (
                ("hd2d_morph_over_max", lambda: client_sc.set_hd2d_camera(pitch_tilt_deg=20.0, morph_frames=301, dry_run=True)),
                ("zone_hd2d_morph_over_max", lambda: client_sc.set_pitch_zone("bad_hm", 40, 100, 50, 140, hd2d_camera={"pitch_tilt_deg": 20.0}, hd2d_morph_frames=301, dry_run=True)),
                ("zone_hd2d_morph_conflict", lambda: client_sc.set_pitch_zone("conflict_hm", 40, 100, 50, 140, hd2d_camera={"pitch_tilt_deg": 20.0, "morph_frames": 20}, hd2d_morph_frames=10, dry_run=True)),
            ):
                try:
                    bad_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_label} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_label}")

            hm_dr = client_sc.set_hd2d_camera(
                pitch_tilt_deg=22.0,
                horizon_fog_density=0.40,
                ground_shadow_strength=0.60,
                morph_frames=30,
                dry_run=True,
            )
            if not hm_dr.get("dry_run") or int(hm_dr.get("morph_frames", -1)) != 30:
                raise AssertionError(f"{exe_path.name} set_hd2d_camera(morph_frames=30, dry_run=True) unexpected: {hm_dr}")
            if (client_sc.get_telemetry().get("hd2d_camera_morph") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} dry_run activated hd2d_camera_morph")

            hm_live = client_sc.set_hd2d_camera(
                pitch_tilt_deg=22.0,
                horizon_fog_density=0.40,
                ground_shadow_strength=0.60,
                morph_frames=30,
            )
            if not hm_live.get("accepted") or int(hm_live.get("morph_frames", -1)) != 30:
                raise AssertionError(f"{exe_path.name} live set_hd2d_camera(morph_frames=30) failed: {hm_live}")
            time.sleep(0.10)
            hm_tel = client_sc.get_telemetry().get("hd2d_camera_morph") or {}
            hm_sum = client_sc.get_ecs_entity_summary().get("hd2d_camera_morph") or {}
            if int(hm_tel.get("total_frames", 0) or 0) != 30 or int(hm_sum.get("total_frames", 0) or 0) != 30:
                raise AssertionError(f"{exe_path.name} hd2d_camera_morph total_frames mismatch: tel={hm_tel} sum={hm_sum}")
            if int(hm_tel.get("remaining_frames", 30) or 30) >= 30:
                raise AssertionError(f"{exe_path.name} 60Hz hd2d_camera_morph did not advance after 100ms: {hm_tel}")

            pz_hm = client_sc.add_pitch_zone(
                "w9c_hd2d_morph_zone", 48, 120, 60, 160,
                priority=400,
                hd2d_camera={"pitch_tilt_deg": 24.0, "horizon_fog_density": 0.45, "ground_shadow_strength": 0.65},
                hd2d_morph_frames=24,
            )
            if not pz_hm.get("accepted"):
                raise AssertionError(f"{exe_path.name} add_pitch_zone(hd2d_morph_frames=24) failed: {pz_hm}")

            exp_w9c = client_sc.export_fx_scene_json()
            live_w9c_json = str(exp_w9c.get("json") or "")
            exp_w9c_doc = json.loads(live_w9c_json)
            if int((exp_w9c_doc.get("hd2d_camera_morph") or {}).get("total_frames", 0) or 0) != 30:
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing hd2d_camera_morph total_frames=30: {exp_w9c_doc.get('hd2d_camera_morph')}")
            if not any(
                isinstance(z, dict) and z.get("id") == "w9c_hd2d_morph_zone" and int(z.get("hd2d_morph_frames", 0) or 0) == 24
                for z in (exp_w9c_doc.get("pitch_zones") or [])
            ):
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing w9c_hd2d_morph_zone hd2d_morph_frames=24")

            cand_w9c = json.loads(live_w9c_json)
            cand_w9c["hd2d_camera_morph"] = {"active": True, "remaining_frames": 15, "total_frames": 60, "progress_pct": 75.0}
            diff_w9c = client_sc.diff_fx_scene(json.dumps(cand_w9c))
            if not diff_w9c.get("hd2d_camera_morph_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene expected hd2d_camera_morph_changed=True: {diff_w9c}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            if (client_sc.get_telemetry().get("hd2d_camera_morph") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not clear hd2d_camera_morph")
            results["sprint9_wave_c_verified"] = True

            # Sprint 9 Wave D (15D + 16A): get_event_trace unified rule_diagnostics, set_hd2d_camera preset,
            # hd2d_camera_preset telemetry/export/import(-32602 rollback)/diff_fx_scene
            sc_trace = client_sc.get_event_trace()
            sc_td = sc_trace.get("rule_diagnostics") or {}
            for dk in ("rule_fire_count", "last_triggered_zone_priority", "ambient_rig_transitions", "shader_morph_triggers", "hd2d_camera_triggers"):
                if dk not in sc_td:
                    raise AssertionError(f"{exe_path.name} Rebirth get_event_trace missing rule_diagnostics.{dk}: {sc_td}")

            try:
                client_sc.set_hd2d_camera(preset="unknown_preset", dry_run=True)
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} invalid preset expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted unknown set_hd2d_camera preset")

            p_dr = client_sc.set_hd2d_camera(preset="hd2d_diorama", dry_run=True)
            if not p_dr.get("dry_run") or p_dr.get("preset") != "hd2d_diorama":
                raise AssertionError(f"{exe_path.name} set_hd2d_camera(preset='hd2d_diorama', dry_run=True) unexpected: {p_dr}")
            if client_sc.get_telemetry().get("hd2d_camera_preset") != "classic_flat":
                raise AssertionError(f"{exe_path.name} dry_run preset mutated hd2d_camera_preset")

            p_live = client_sc.set_hd2d_camera(preset="hd2d_diorama")
            if not p_live.get("accepted") or p_live.get("preset") != "hd2d_diorama":
                raise AssertionError(f"{exe_path.name} live set_hd2d_camera(preset='hd2d_diorama') failed: {p_live}")
            time.sleep(0.05)
            if (
                client_sc.get_telemetry().get("hd2d_camera_preset") != "hd2d_diorama"
                or client_sc.get_ecs_entity_summary().get("hd2d_camera_preset") != "hd2d_diorama"
            ):
                raise AssertionError(
                    f"{exe_path.name} hd2d_camera_preset mismatch: tel={client_sc.get_telemetry().get('hd2d_camera_preset')} "
                    f"sum={client_sc.get_ecs_entity_summary().get('hd2d_camera_preset')}"
                )

            exp_w9d = client_sc.export_fx_scene_json()
            if exp_w9d.get("hd2d_camera_preset") != "hd2d_diorama":
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing hd2d_camera_preset=hd2d_diorama: {exp_w9d}")
            live_w9d_json = str(exp_w9d.get("json") or "")
            diff_w9d_match = client_sc.diff_fx_scene(live_w9d_json)
            if not diff_w9d_match.get("digest_match") or diff_w9d_match.get("hd2d_camera_preset_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene preset roundtrip mismatch: {diff_w9d_match}")

            cand_w9d = json.loads(live_w9d_json)
            cand_w9d.pop("hd2d_look_bundle", None)
            cand_w9d["hd2d_camera_preset"] = "hd2d_night_rain"
            cand_w9d.pop("hd2d_camera", None)
            diff_w9d_delta = client_sc.diff_fx_scene(json.dumps(cand_w9d))
            if diff_w9d_delta.get("digest_match") or not diff_w9d_delta.get("hd2d_camera_preset_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene expected hd2d_camera_preset_changed=True: {diff_w9d_delta}")

            bad_imp_w9d = dict(cand_w9d)
            bad_imp_w9d["hd2d_camera_preset"] = "bogus_preset"
            try:
                client_sc.import_fx_scene_json(json.dumps(bad_imp_w9d))
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602 or "hd2d_camera_preset" not in str(exc):
                    raise AssertionError(f"{exe_path.name} invalid import preset expected -32602 hd2d_camera_preset, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted bogus hd2d_camera_preset in import_fx_scene_json")
            if client_sc.get_telemetry().get("hd2d_camera_preset") != "hd2d_diorama":
                raise AssertionError(f"{exe_path.name} invalid import_fx_scene_json did not roll back hd2d_camera_preset")

            imp_w9d = client_sc.import_fx_scene_json(json.dumps(cand_w9d))
            if not imp_w9d.get("accepted"):
                raise AssertionError(f"{exe_path.name} valid import_fx_scene_json(hd2d_night_rain) rejected: {imp_w9d}")
            time.sleep(0.05)
            if client_sc.get_telemetry().get("hd2d_camera_preset") != "hd2d_night_rain":
                raise AssertionError(f"{exe_path.name} import_fx_scene_json did not apply hd2d_night_rain")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            if client_sc.get_telemetry().get("hd2d_camera_preset") != "classic_flat":
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore classic_flat preset")
            results["sprint9_wave_d_verified"] = True

            # Sprint 10 Wave A (16B + 16C): hd2d_shadow_count, pitch_zone hd2d_camera_preset, and replay hd2d_camera_change
            tel_w10_flat = client_sc.get_telemetry()
            sum_w10_flat = client_sc.get_ecs_entity_summary()
            if int(tel_w10_flat.get("hd2d_shadow_count", -1)) != 0 or int(sum_w10_flat.get("hd2d_shadow_count", -1)) != 0:
                raise AssertionError(f"{exe_path.name} classic_flat hd2d_shadow_count expected 0: tel={tel_w10_flat.get('hd2d_shadow_count')} sum={sum_w10_flat.get('hd2d_shadow_count')}")

            client_sc.set_hd2d_camera(preset="hd2d_diorama")
            time.sleep(0.08)
            tel_w10_dio = client_sc.get_telemetry()
            sum_w10_dio = client_sc.get_ecs_entity_summary()
            sc_dio = tel_w10_dio.get("hd2d_shadow_count")
            sc_dio_sum = sum_w10_dio.get("hd2d_shadow_count")
            if isinstance(sc_dio, bool) or not isinstance(sc_dio, int) or not (0 <= sc_dio <= 24) or sc_dio != sc_dio_sum:
                raise AssertionError(f"{exe_path.name} hd2d_diorama hd2d_shadow_count invalid: tel={sc_dio} sum={sc_dio_sum}")

            for bad_zp_fn_name, bad_zp_fn in (
                ("unknown_zone_preset", lambda: client_sc.set_pitch_zone("bad_zp", 40, 100, 50, 140, hd2d_camera_preset="bogus_preset", dry_run=True)),
                ("conflict_zone_preset", lambda: client_sc.set_pitch_zone("bad_zc", 40, 100, 50, 140, hd2d_camera={"preset": "hd2d_diorama"}, hd2d_camera_preset="hd2d_night_rain", dry_run=True)),
            ):
                try:
                    bad_zp_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_zp_fn_name} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_zp_fn_name}")

            zp_w10 = client_sc.add_pitch_zone(
                "w10a_preset_zone", 48, 120, 60, 160,
                priority=420,
                hd2d_camera_preset="hd2d_night_rain",
                hd2d_morph_frames=24,
            )
            if not zp_w10.get("accepted"):
                raise AssertionError(f"{exe_path.name} add_pitch_zone(hd2d_camera_preset='hd2d_night_rain') failed: {zp_w10}")
            zones_w10 = client_sc.list_pitch_zones().get("zones") or []
            if not any(isinstance(z, dict) and z.get("id") == "w10a_preset_zone" and z.get("hd2d_camera_preset") == "hd2d_night_rain" for z in zones_w10):
                raise AssertionError(f"{exe_path.name} list_pitch_zones missing w10a_preset_zone hd2d_camera_preset: {zones_w10}")

            rfx_hd2d = client_sc.export_replay_fx(kind="hd2d_camera_change")
            rfx_doc = json.loads(str(rfx_hd2d.get("json") or "{}"))
            hd2d_kfs = [
                k for k in (rfx_doc.get("keyframes") or [])
                if isinstance(k, dict) and "hd2d_camera_change" in (k.get("reasons") or [])
            ]
            if not hd2d_kfs or hd2d_kfs[-1].get("hd2d_camera_preset") != "hd2d_diorama":
                raise AssertionError(f"{exe_path.name} export_replay_fx(kind='hd2d_camera_change') missing hd2d_diorama keyframe: {rfx_doc}")
            for req_k in ("hd2d_pitch_tilt_deg", "hd2d_dof_strength", "hd2d_ground_shadow_strength"):
                if req_k not in hd2d_kfs[-1]:
                    raise AssertionError(f"{exe_path.name} replay hd2d_camera_change keyframe missing {req_k}: {hd2d_kfs[-1]}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            results["sprint10_wave_a_verified"] = True

            # Sprint 10 Wave B: 16C/16D Replay FX hd2d_camera_change keyframe fields & Look Preset round-trip
            look_live = client_sc.set_hd2d_camera(
                pitch_tilt_deg=24.5,
                fov_deg=33.5,
                camera_height=245.0,
                dof_focal_distance=215.0,
                dof_strength=0.55,
                horizon_fog_density=0.32,
                ground_shadow_strength=0.68,
            )
            if not look_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} Wave B custom look apply failed: {look_live}")
            time.sleep(0.06)
            rfx_w10b = client_sc.export_replay_fx(kind="hd2d_camera_change")
            rfx_w10b_doc = json.loads(str(rfx_w10b.get("json") or "{}"))
            hd_kfs_b = [
                k for k in (rfx_w10b_doc.get("keyframes") or [])
                if isinstance(k, dict) and "hd2d_camera_change" in (k.get("reasons") or [])
            ]
            if not hd_kfs_b or abs(float(hd_kfs_b[-1].get("hd2d_pitch_tilt_deg", 0.0)) - 24.5) > 0.05:
                raise AssertionError(f"{exe_path.name} Wave B replay hd2d_camera_change keyframe missing custom look tilt=24.5: {hd_kfs_b}")
            client_sc.reset_fx_scene()
            time.sleep(0.05)
            results["sprint10_wave_b_verified"] = True

            # Sprint 10 Wave C (17A): shadow_softness (0..1) and ambient_contrast (0.5..1.5)
            dio_cam_17a = client_sc.set_hd2d_camera(preset="hd2d_diorama")
            hd_dio = dio_cam_17a.get("hd2d_camera") or {}
            if abs(float(hd_dio.get("shadow_softness", -1.0)) - 0.35) > 0.01 or abs(float(hd_dio.get("ambient_contrast", -1.0)) - 1.08) > 0.01:
                raise AssertionError(f"{exe_path.name} hd2d_diorama missing Sprint 17A shadow_softness=0.35 / ambient_contrast=1.08: {hd_dio}")

            for bad_17a_name, bad_17a_fn in (
                ("shadow_softness_over_max", lambda: client_sc.set_hd2d_camera(shadow_softness=1.5, dry_run=True)),
                ("ambient_contrast_under_min", lambda: client_sc.set_hd2d_camera(ambient_contrast=0.25, dry_run=True)),
            ):
                try:
                    bad_17a_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_17a_name} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_17a_name}")

            cust_17a = client_sc.set_hd2d_camera(
                pitch_tilt_deg=22.0,
                ground_shadow_strength=0.55,
                shadow_softness=0.45,
                ambient_contrast=1.22,
            )
            if not cust_17a.get("accepted"):
                raise AssertionError(f"{exe_path.name} custom Sprint 17A camera failed: {cust_17a}")
            time.sleep(0.05)
            tel_17a = client_sc.get_telemetry().get("hd2d_camera") or {}
            sum_17a = client_sc.get_ecs_entity_summary().get("hd2d_camera") or {}
            if (
                abs(float(tel_17a.get("shadow_softness", -1.0)) - 0.45) > 0.01
                or abs(float(tel_17a.get("ambient_contrast", -1.0)) - 1.22) > 0.01
                or abs(float(sum_17a.get("shadow_softness", -1.0)) - 0.45) > 0.01
                or abs(float(sum_17a.get("ambient_contrast", -1.0)) - 1.22) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} Sprint 17A telemetry/summary mismatch: tel={tel_17a} sum={sum_17a}")

            exp_17a = client_sc.export_fx_scene_json()
            if not client_sc.diff_fx_scene(exp_17a["json"]).get("digest_match"):
                raise AssertionError(f"{exe_path.name} Sprint 17A export->diff roundtrip mismatch")
            cand_17a = json.loads(str(exp_17a.get("json") or "{}"))
            cand_17a.pop("hd2d_look_bundle", None)
            cand_17a.setdefault("hd2d_camera", {})["shadow_softness"] = 0.75
            if not client_sc.diff_fx_scene(json.dumps(cand_17a)).get("hd2d_camera_changed"):
                raise AssertionError(f"{exe_path.name} Sprint 17A diff_fx_scene did not detect shadow_softness change")
            client_sc.reset_fx_scene()
            time.sleep(0.05)
            tel_17a_rst = client_sc.get_telemetry().get("hd2d_camera") or {}
            if abs(float(tel_17a_rst.get("shadow_softness", -1.0))) > 0.01 or abs(float(tel_17a_rst.get("ambient_contrast", -1.0)) - 1.0) > 0.01:
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore default 0.0 / 1.0 lookdev: {tel_17a_rst}")
            results["sprint10_wave_c_verified"] = True

            # Sprint 10 Wave D (17B + 14D): sprite_rim RPC/telemetry/diff/reset + --sprite-pack-self-check JSON parity
            for bad_rim_name, bad_rim_payload in (
                ("rim_intensity_over_max", {"intensity": 1.5}),
                ("rim_thickness_under_min", {"thickness_px": 0.2}),
                ("rim_unknown_key", {"unknown_rim_key": 0.5}),
            ):
                try:
                    client_sc.set_hd2d_camera(sprite_rim=bad_rim_payload, dry_run=True)
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_rim_name} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_rim_name}")

            rim_dr = client_sc.set_hd2d_camera(
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0},
                dry_run=True,
            )
            if not rim_dr.get("dry_run") or abs(float((client_sc.get_telemetry().get("sprite_rim") or {}).get("intensity", -1.0))) > 0.01:
                raise AssertionError(f"{exe_path.name} dry_run sprite_rim mutated telemetry: {rim_dr}")

            rim_live = client_sc.set_hd2d_camera(
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0},
            )
            if not rim_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} live sprite_rim apply failed: {rim_live}")
            time.sleep(0.05)
            tel_rim = client_sc.get_telemetry().get("sprite_rim") or {}
            sum_rim = client_sc.get_ecs_entity_summary().get("sprite_rim") or {}
            if (
                abs(float(tel_rim.get("intensity", -1.0)) - 0.65) > 0.01
                or abs(float(tel_rim.get("thickness_px", -1.0)) - 2.5) > 0.01
                or abs(float(tel_rim.get("angle_deg", -1.0)) - 120.0) > 0.1
                or abs(float(sum_rim.get("intensity", -1.0)) - 0.65) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} Sprint 17B sprite_rim telemetry/summary mismatch: tel={tel_rim} sum={sum_rim}")

            exp_17b = client_sc.export_fx_scene_json()
            if not client_sc.diff_fx_scene(exp_17b["json"]).get("digest_match"):
                raise AssertionError(f"{exe_path.name} Sprint 17B export->diff roundtrip mismatch")
            cand_17b = json.loads(str(exp_17b.get("json") or "{}"))
            cand_17b.pop("hd2d_look_bundle", None)
            cand_17b.setdefault("sprite_rim", {})["intensity"] = 0.25
            if not client_sc.diff_fx_scene(json.dumps(cand_17b)).get("sprite_rim_changed"):
                raise AssertionError(f"{exe_path.name} Sprint 17B diff_fx_scene did not detect sprite_rim_changed")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            tel_rim_rst = client_sc.get_telemetry().get("sprite_rim") or {}
            if abs(float(tel_rim_rst.get("intensity", -1.0))) > 0.01:
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore sprite_rim.intensity=0.0: {tel_rim_rst}")

            sc_proc = subprocess.run(
                [
                    str(exe_path),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--mod-pack",
                    str(showcase_dir),
                    "--no-audio",
                    "--sprite-pack-self-check",
                ],
                cwd=build_dir,
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if sc_proc.returncode != 0:
                raise AssertionError(f"{exe_path.name} --sprite-pack-self-check failed ({sc_proc.returncode}): {sc_proc.stderr}")
            sc_doc = json.loads(sc_proc.stdout.strip().splitlines()[-1])
            for req_top_key in ("frames_progressed", "bgra_rgba_roundtrip_exact", "frame_hashes_rgba", "frame_hashes_bgra", "character_assets"):
                if req_top_key not in sc_doc:
                    raise AssertionError(f"{exe_path.name} --sprite-pack-self-check missing '{req_top_key}': {sc_doc}")
            if not sc_doc.get("frames_progressed") or not sc_doc.get("bgra_rgba_roundtrip_exact"):
                raise AssertionError(f"{exe_path.name} --sprite-pack-self-check pixel check failed: {sc_doc}")
            sc_assets = sc_doc.get("character_assets")
            if not isinstance(sc_assets, dict):
                raise AssertionError(f"{exe_path.name} --sprite-pack-self-check character_assets not dict: {sc_doc}")
            for req_sc_key in ("companion_profile_count", "actor_clip_count", "portrait_clip_count", "unresolved_character_asset_count", "loaded_sprite_count", "reload_fail_count"):
                if req_sc_key not in sc_assets:
                    raise AssertionError(f"{exe_path.name} --sprite-pack-self-check character_assets missing '{req_sc_key}': {sc_doc}")
            results["sprite_pack_self_check_json"] = sc_proc.stdout.strip().splitlines()[-1]
            results["sprint10_wave_d_verified"] = True

            # Sprint 11 Wave A (17C + 15A): timed rim/look-dev morph on PitchZone + Replay FX keyframe fields + --audio-pack-self-check parity
            try:
                client_sc.set_pitch_zone(
                    "bad_rim_morph_conflict",
                    40,
                    100,
                    50,
                    140,
                    sprite_rim={"intensity": 0.65, "morph_frames": 20},
                    hd2d_morph_frames=10,
                    dry_run=True,
                )
            except studio.SupervisoryRpcError as exc:
                if exc.code != -32602:
                    raise AssertionError(f"{exe_path.name} pitch_zone sprite_rim.morph_frames conflict expected -32602, got {exc}") from exc
            else:
                raise AssertionError(f"{exe_path.name} accepted conflicting pitch_zone sprite_rim.morph_frames vs hd2d_morph_frames")

            pz_rim_live = client_sc.set_pitch_zone(
                "e2e_rim_morph_zone",
                48,
                128,
                48,
                148,
                hd2d_camera={"shadow_softness": 0.45, "ambient_contrast": 1.18, "pitch_tilt_deg": 18.0},
                sprite_rim={"intensity": 0.72, "thickness_px": 2.6, "r": 1.0, "g": 0.9, "b": 0.55, "angle_deg": 135.0},
                hd2d_morph_frames=24,
            )
            if not pz_rim_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} live Sprint 17C set_pitch_zone failed: {pz_rim_live}")
            pz_list_11a = client_sc.list_pitch_zones().get("zones") or []
            matched_11a = [z for z in pz_list_11a if isinstance(z, dict) and z.get("id") == "e2e_rim_morph_zone"]
            if (
                not matched_11a
                or int(matched_11a[0].get("hd2d_morph_frames", 0) or 0) != 24
                or abs(float((matched_11a[0].get("sprite_rim") or {}).get("intensity", -1.0)) - 0.72) > 0.02
            ):
                raise AssertionError(f"{exe_path.name} list_pitch_zones missing Sprint 17C rim/morph fields: {matched_11a}")

            cam_morph_11a = client_sc.set_hd2d_camera(
                shadow_softness=0.45,
                ambient_contrast=1.18,
                sprite_rim={"intensity": 0.72, "thickness_px": 2.6, "r": 1.0, "g": 0.9, "b": 0.55, "angle_deg": 135.0},
                morph_frames=24,
            )
            if not cam_morph_11a.get("accepted") or int(cam_morph_11a.get("morph_frames", 0) or 0) != 24:
                raise AssertionError(f"{exe_path.name} live Sprint 17C morph set_hd2d_camera failed: {cam_morph_11a}")
            time.sleep(0.06)
            rfx_11a = client_sc.get_replay_fx_keyframes()
            kfs_11a = rfx_11a.get("keyframes") if isinstance(rfx_11a, dict) and isinstance(rfx_11a.get("keyframes"), list) else []
            if not kfs_11a or not any(
                all(
                    fk in kf
                    for fk in (
                        "hd2d_shadow_softness",
                        "hd2d_ambient_contrast",
                        "sprite_rim_intensity",
                        "sprite_rim_thickness_px",
                        "sprite_rim_angle_deg",
                    )
                )
                for kf in kfs_11a
                if isinstance(kf, dict)
            ):
                raise AssertionError(f"{exe_path.name} Replay FX keyframes missing Sprint 17C lookdev/rim fields: {kfs_11a[-2:] if kfs_11a else []}")
            client_sc.reset_fx_scene()

            ac_proc = subprocess.run(
                [
                    str(exe_path),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--mod-pack",
                    str(showcase_dir),
                    "--no-audio",
                    "--audio-pack-self-check",
                ],
                cwd=build_dir,
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if ac_proc.returncode != 0:
                raise AssertionError(f"{exe_path.name} --audio-pack-self-check failed ({ac_proc.returncode}): {ac_proc.stderr}")
            ac_line = ac_proc.stdout.strip().splitlines()[-1]
            ac_doc = json.loads(ac_line)
            _validate_audio_pack_self_check_doc(ac_doc, exe_path.name)
            results["audio_pack_self_check_json"] = ac_line
            results["sprint11_wave_a_verified"] = True

            # Sprint 11 Wave B (17D + 15B): hd2d_look_bundle name/diff/export + --mod-pack-self-check cross-host parity
            for bad_bn in ("", "x" * 48):
                try:
                    client_sc.set_hd2d_camera(look_bundle_name=bad_bn, dry_run=True)
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} invalid look_bundle_name {bad_bn!r} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid look_bundle_name {bad_bn!r}")

            bn_dr = client_sc.set_hd2d_camera(
                preset="hd2d_diorama",
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0},
                look_bundle_name="derby_night_look",
                dry_run=True,
            )
            if not bn_dr.get("dry_run") or bn_dr.get("look_bundle_name") != "derby_night_look":
                raise AssertionError(f"{exe_path.name} dry_run set_hd2d_camera look_bundle_name failed: {bn_dr}")

            bn_live = client_sc.set_hd2d_camera(
                preset="hd2d_diorama",
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0},
                look_bundle_name="derby_night_look",
            )
            if not bn_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} set_hd2d_camera look_bundle_name failed: {bn_live}")
            time.sleep(0.05)
            exp_17d = client_sc.export_fx_scene_json()
            exp_bundle = exp_17d.get("hd2d_look_bundle") if isinstance(exp_17d, dict) else None
            if not isinstance(exp_bundle, dict) or exp_bundle.get("name") != "derby_night_look":
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing hd2d_look_bundle name: {exp_17d}")
            cand_17d = json.loads(str(exp_17d.get("json") or "{}"))
            cand_17d.setdefault("hd2d_look_bundle", {})["name"] = "renamed_look_bundle"
            diff_17d = client_sc.diff_fx_scene(json.dumps(cand_17d))
            if not diff_17d.get("look_bundle_changed") or not diff_17d.get("look_bundle_name_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene did not report look_bundle_changed/name_changed: {diff_17d}")
            client_sc.reset_fx_scene()

            mod_sc_proc = subprocess.run(
                [
                    str(exe_path),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--mod-pack",
                    str(showcase_dir),
                    "--no-audio",
                    "--mod-pack-self-check",
                ],
                cwd=build_dir,
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if mod_sc_proc.returncode != 0:
                raise AssertionError(f"{exe_path.name} --mod-pack-self-check failed ({mod_sc_proc.returncode}): {mod_sc_proc.stderr}")
            mod_sc_line = mod_sc_proc.stdout.strip().splitlines()[-1]
            mod_sc_doc = json.loads(mod_sc_line)
            _validate_mod_pack_self_check_doc(mod_sc_doc, exe_path.name)
            results["mod_pack_self_check_json"] = mod_sc_line
            results["sprint11_wave_b_verified"] = True

            # Sprint 11 Wave C (18A + 15D): dof_bloom focal-band/HDR bloom controls, Replay FX/bundle diff & --story-self-check parity
            for bad_db_name, bad_db_fn in (
                ("focal_y_over_max", lambda: client_sc.set_hd2d_camera(focal_y=0.95, dry_run=True)),
                ("focal_band_under_min", lambda: client_sc.set_hd2d_camera(focal_band=0.05, dry_run=True)),
                ("bloom_threshold_under_min", lambda: client_sc.set_hd2d_camera(bloom_threshold=0.20, dry_run=True)),
                ("bloom_knee_over_max", lambda: client_sc.set_hd2d_camera(bloom_knee=0.60, dry_run=True)),
                ("empty_dof_bloom", lambda: client_sc.set_hd2d_camera(dof_bloom={}, dry_run=True)),
                ("conflict_dof_bloom", lambda: client_sc.set_hd2d_camera(dof_bloom={"focal_y": 0.25}, focal_y=0.75, dry_run=True)),
            ):
                try:
                    bad_db_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_db_name} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_db_name}")

            db_dr = client_sc.set_hd2d_camera(
                dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
                morph_frames=24,
                dry_run=True,
            )
            if not db_dr.get("dry_run") or abs(float((db_dr.get("dof_bloom") or {}).get("focal_y", -1.0)) - 0.24) > 0.01:
                raise AssertionError(f"{exe_path.name} dry_run dof_bloom failed: {db_dr}")
            if abs(float((client_sc.get_telemetry().get("dof_bloom") or {}).get("focal_y", -1.0)) - 0.50) > 0.01:
                raise AssertionError(f"{exe_path.name} dry_run dof_bloom mutated live telemetry")

            db_morph = client_sc.set_hd2d_camera(
                dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
                morph_frames=24,
            )
            if not db_morph.get("accepted") or int(db_morph.get("morph_frames", -1)) != 24:
                raise AssertionError(f"{exe_path.name} live dof_bloom morph failed: {db_morph}")
            db_live = client_sc.set_hd2d_camera(
                dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
            )
            if not db_live.get("accepted"):
                raise AssertionError(f"{exe_path.name} immediate dof_bloom apply failed: {db_live}")
            time.sleep(0.06)
            tel_db = client_sc.get_telemetry().get("dof_bloom") or {}
            sum_db = client_sc.get_ecs_entity_summary().get("dof_bloom") or {}
            if (
                not tel_db.get("active")
                or abs(float(tel_db.get("focal_y", -1.0)) - 0.24) > 0.01
                or abs(float(tel_db.get("focal_band", -1.0)) - 0.18) > 0.01
                or abs(float(tel_db.get("bloom_threshold", -1.0)) - 0.42) > 0.01
                or abs(float(tel_db.get("bloom_knee", -1.0)) - 0.36) > 0.01
                or abs(float(sum_db.get("focal_y", -1.0)) - 0.24) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} Sprint 18A dof_bloom telemetry/summary mismatch: tel={tel_db} sum={sum_db}")

            rfx_18a = client_sc.get_replay_fx_keyframes()
            kfs_18a = rfx_18a.get("keyframes") if isinstance(rfx_18a, dict) and isinstance(rfx_18a.get("keyframes"), list) else []
            if not kfs_18a or not any(
                isinstance(kf, dict)
                and abs(float(kf.get("hd2d_focal_y", -1.0)) - 0.24) < 0.02
                and abs(float(kf.get("hd2d_focal_band", -1.0)) - 0.18) < 0.02
                and abs(float(kf.get("bloom_threshold", -1.0)) - 0.42) < 0.02
                and abs(float(kf.get("bloom_knee", -1.0)) - 0.36) < 0.02
                for kf in kfs_18a
            ):
                raise AssertionError(f"{exe_path.name} Replay FX keyframes missing Sprint 18A dof_bloom fields: {kfs_18a[-2:] if kfs_18a else []}")

            exp_18a = client_sc.export_fx_scene_json()
            exp_db = exp_18a.get("dof_bloom") if isinstance(exp_18a, dict) else None
            exp_bundle_db = ((exp_18a.get("hd2d_look_bundle") or {}).get("dof_bloom")) if isinstance(exp_18a, dict) else None
            if (
                not isinstance(exp_db, dict)
                or abs(float(exp_db.get("focal_y", -1.0)) - 0.24) > 0.01
                or not isinstance(exp_bundle_db, dict)
                or abs(float(exp_bundle_db.get("bloom_knee", -1.0)) - 0.36) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing dof_bloom / hd2d_look_bundle.dof_bloom: {exp_18a}")
            if not client_sc.diff_fx_scene(exp_18a["json"]).get("digest_match"):
                raise AssertionError(f"{exe_path.name} Sprint 18A export->diff roundtrip mismatch")
            cand_18a = json.loads(str(exp_18a.get("json") or "{}"))
            cand_18a.pop("hd2d_look_bundle", None)
            cand_18a.setdefault("dof_bloom", {})["focal_y"] = 0.75
            diff_18a = client_sc.diff_fx_scene(json.dumps(cand_18a))
            if not diff_18a.get("dof_bloom_changed") or not diff_18a.get("look_bundle_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene did not report dof_bloom_changed/look_bundle_changed: {diff_18a}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            tel_db_rst = client_sc.get_telemetry().get("dof_bloom") or {}
            if tel_db_rst.get("active") or abs(float(tel_db_rst.get("focal_y", -1.0)) - 0.50) > 0.01:
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore neutral dof_bloom: {tel_db_rst}")

            story_sc_proc = subprocess.run(
                [
                    str(exe_path),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--no-audio",
                    "--story-self-check",
                ],
                cwd=build_dir,
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if story_sc_proc.returncode != 0:
                raise AssertionError(f"{exe_path.name} --story-self-check failed ({story_sc_proc.returncode}): {story_sc_proc.stderr}")
            story_sc_line = story_sc_proc.stdout.strip().splitlines()[-1]
            story_sc_doc = json.loads(story_sc_line)
            _validate_story_self_check_doc(story_sc_doc, exe_path.name)
            results["story_self_check_json"] = story_sc_line
            results["sprint11_wave_c_verified"] = True

            # Sprint 11 Wave D (18B + 18C + 16A/B): color_grade & atmosphere RPC/ReplayFX/diff/reset + --campaign-self-check & --self-check-all parity
            for bad_18bc_name, bad_18bc_fn in (
                ("cg_vignette_over_max", lambda: client_sc.set_hd2d_camera(vignette_strength=0.90, dry_run=True)),
                ("cg_saturation_over_max", lambda: client_sc.set_hd2d_camera(saturation=2.50, dry_run=True)),
                ("cg_contrast_under_min", lambda: client_sc.set_hd2d_camera(contrast=0.30, dry_run=True)),
                ("cg_rgb_out_of_range", lambda: client_sc.set_hd2d_camera(color_grade={"shadow_tint_rgb": [1.2, 0.5, 0.5]}, dry_run=True)),
                ("cg_rgb_scalar_conflict", lambda: client_sc.set_hd2d_camera(color_grade={"shadow_tint_rgb": [0.75, 0.85, 1.0], "shadow_tint_r": 0.25}, dry_run=True)),
                ("cg_nested_flat_conflict", lambda: client_sc.set_hd2d_camera(color_grade={"vignette_strength": 0.30}, vignette_strength=0.60, dry_run=True)),
                ("empty_color_grade", lambda: client_sc.set_hd2d_camera(color_grade={}, dry_run=True)),
                ("at_sky_over_max", lambda: client_sc.set_hd2d_camera(sky_horizon_mix=1.20, dry_run=True)),
                ("at_azimuth_over_max", lambda: client_sc.set_hd2d_camera(sun_azimuth_deg=400.0, dry_run=True)),
                ("at_nested_flat_conflict", lambda: client_sc.set_hd2d_camera(atmosphere={"sky_horizon_mix": 0.20}, sky_horizon_mix=0.70, dry_run=True)),
                ("empty_atmosphere", lambda: client_sc.set_hd2d_camera(atmosphere={}, dry_run=True)),
            ):
                try:
                    bad_18bc_fn()
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} {bad_18bc_name} expected -32602, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} accepted invalid {bad_18bc_name}")

            dr_18bc = client_sc.set_hd2d_camera(
                color_grade={"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18},
                atmosphere={"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48},
                morph_frames=24,
                dry_run=True,
            )
            if (
                not dr_18bc.get("dry_run")
                or abs(float((dr_18bc.get("color_grade") or {}).get("vignette_strength", -1.0)) - 0.42) > 0.01
                or abs(float((dr_18bc.get("atmosphere") or {}).get("sky_horizon_mix", -1.0)) - 0.62) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} dry_run color_grade/atmosphere failed: {dr_18bc}")
            if (
                abs(float((client_sc.get_telemetry().get("color_grade") or {}).get("vignette_strength", -1.0))) > 0.01
                or abs(float((client_sc.get_telemetry().get("atmosphere") or {}).get("sky_horizon_mix", -1.0))) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} dry_run color_grade/atmosphere mutated telemetry")

            morph_18bc = client_sc.set_hd2d_camera(
                color_grade={"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18},
                atmosphere={"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48},
                morph_frames=24,
            )
            if not morph_18bc.get("accepted") or int(morph_18bc.get("morph_frames", -1)) != 24:
                raise AssertionError(f"{exe_path.name} morph color_grade/atmosphere failed: {morph_18bc}")
            live_18bc = client_sc.set_hd2d_camera(
                color_grade={"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18},
                atmosphere={"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48},
            )
            if not live_18bc.get("accepted"):
                raise AssertionError(f"{exe_path.name} immediate color_grade/atmosphere failed: {live_18bc}")
            time.sleep(0.06)
            tel_18bc = client_sc.get_telemetry()
            sum_18bc = client_sc.get_ecs_entity_summary()
            tel_cg = tel_18bc.get("color_grade") or {}
            sum_cg = sum_18bc.get("color_grade") or {}
            tel_at = tel_18bc.get("atmosphere") or {}
            sum_at = sum_18bc.get("atmosphere") or {}
            if (
                not tel_cg.get("active")
                or abs(float(tel_cg.get("vignette_strength", -1.0)) - 0.42) > 0.01
                or abs(float(tel_cg.get("shadow_tint_r", -1.0)) - 0.75) > 0.01
                or abs(float(tel_cg.get("saturation", -1.0)) - 1.35) > 0.01
                or abs(float(sum_cg.get("contrast", -1.0)) - 1.18) > 0.01
                or not tel_at.get("active")
                or abs(float(tel_at.get("sky_horizon_mix", -1.0)) - 0.62) > 0.01
                or abs(float(tel_at.get("sun_shaft_intensity", -1.0)) - 0.55) > 0.01
                or abs(float(tel_at.get("sun_azimuth_deg", -1.0)) - 135.0) > 0.2
                or abs(float(sum_at.get("weather_sheen", -1.0)) - 0.48) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} Sprint 18B/18C telemetry/summary mismatch: tel=({tel_cg},{tel_at}) sum=({sum_cg},{sum_at})")

            rfx_18bc = client_sc.get_replay_fx_keyframes()
            kfs_18bc = rfx_18bc.get("keyframes") if isinstance(rfx_18bc, dict) and isinstance(rfx_18bc.get("keyframes"), list) else []
            if not kfs_18bc or not any(
                isinstance(kf, dict)
                and abs(float(kf.get("hd2d_vignette_strength", -1.0)) - 0.42) < 0.02
                and abs(float(kf.get("hd2d_color_saturation", -1.0)) - 1.35) < 0.02
                and abs(float(kf.get("hd2d_sky_horizon_mix", -1.0)) - 0.62) < 0.02
                and abs(float(kf.get("hd2d_sun_azimuth_deg", -1.0)) - 135.0) < 0.5
                for kf in kfs_18bc
            ):
                raise AssertionError(f"{exe_path.name} Replay FX keyframes missing Sprint 18B/18C fields: {kfs_18bc[-2:] if kfs_18bc else []}")

            exp_18bc = client_sc.export_fx_scene_json()
            exp_cg = exp_18bc.get("color_grade") if isinstance(exp_18bc, dict) else None
            exp_at = exp_18bc.get("atmosphere") if isinstance(exp_18bc, dict) else None
            exp_bundle = exp_18bc.get("hd2d_look_bundle") if isinstance(exp_18bc, dict) and isinstance(exp_18bc.get("hd2d_look_bundle"), dict) else {}
            if (
                not isinstance(exp_cg, dict)
                or abs(float(exp_cg.get("vignette_strength", -1.0)) - 0.42) > 0.01
                or abs(float(((exp_bundle.get("color_grade") or {}).get("contrast", -1.0))) - 1.18) > 0.01
                or not isinstance(exp_at, dict)
                or abs(float(exp_at.get("sky_horizon_mix", -1.0)) - 0.62) > 0.01
                or abs(float(((exp_bundle.get("atmosphere") or {}).get("weather_sheen", -1.0))) - 0.48) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} export_fx_scene_json missing color_grade/atmosphere: {exp_18bc}")
            if not client_sc.diff_fx_scene(exp_18bc["json"]).get("digest_match"):
                raise AssertionError(f"{exe_path.name} Sprint 18B/18C export->diff roundtrip mismatch")
            cand_cg = json.loads(str(exp_18bc.get("json") or "{}"))
            cand_cg.pop("hd2d_look_bundle", None)
            cand_cg.setdefault("color_grade", {})["vignette_strength"] = 0.65
            diff_cg = client_sc.diff_fx_scene(json.dumps(cand_cg))
            if not diff_cg.get("color_grade_changed") or not diff_cg.get("look_bundle_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene did not report color_grade_changed: {diff_cg}")
            cand_at = json.loads(str(exp_18bc.get("json") or "{}"))
            cand_at.pop("hd2d_look_bundle", None)
            cand_at.setdefault("atmosphere", {})["sky_horizon_mix"] = 0.90
            diff_at = client_sc.diff_fx_scene(json.dumps(cand_at))
            if not diff_at.get("atmosphere_changed") or not diff_at.get("look_bundle_changed"):
                raise AssertionError(f"{exe_path.name} diff_fx_scene did not report atmosphere_changed: {diff_at}")

            client_sc.reset_fx_scene()
            time.sleep(0.05)
            tel_18bc_rst = client_sc.get_telemetry()
            if (tel_18bc_rst.get("color_grade") or {}).get("active") or (tel_18bc_rst.get("atmosphere") or {}).get("active"):
                raise AssertionError(f"{exe_path.name} reset_fx_scene did not restore neutral color_grade/atmosphere: {tel_18bc_rst}")

            for bad_b_kwargs in (
                {"preset": "tsubasa_hd2d_unknown"},
                {"preset": "tsubasa_hd2d_noon", "look_bundle_name": "tsubasa_hd2d_rain_derby"},
                {"preset": "hd2d_broadcast", "look_bundle_name": "tsubasa_hd2d_noon"},
                {"look_bundle_name": "tsubasa_hd2d_noon", "weather_sheen": 1.8},
            ):
                try:
                    client_sc.set_hd2d_camera(**bad_b_kwargs, dry_run=True)
                except studio.SupervisoryRpcError as exc:
                    if exc.code != -32602:
                        raise AssertionError(f"{exe_path.name} expected -32602 for {bad_b_kwargs}, got {exc}") from exc
                else:
                    raise AssertionError(f"{exe_path.name} failed to reject {bad_b_kwargs}")

            dr_noon = client_sc.set_hd2d_camera(preset="tsubasa_hd2d_noon", dry_run=True)
            if (
                not dr_noon.get("dry_run")
                or dr_noon.get("look_bundle_name") != "tsubasa_hd2d_noon"
                or (client_sc.get_telemetry().get("hd2d_camera") or {}).get("active")
            ):
                raise AssertionError(f"{exe_path.name} Sprint 18D dry_run bundle check failed: {dr_noon}")

            res_noon = client_sc.set_hd2d_camera(preset="tsubasa_hd2d_noon")
            time.sleep(0.05)
            tel_noon = client_sc.get_telemetry()
            exp_noon = client_sc.export_fx_scene_json()
            if (
                not res_noon.get("accepted")
                or res_noon.get("look_bundle_name") != "tsubasa_hd2d_noon"
                or ((exp_noon.get("hd2d_look_bundle") or {}).get("name")) != "tsubasa_hd2d_noon"
                or abs(float((tel_noon.get("atmosphere") or {}).get("sun_shaft_intensity", -1.0)) - 0.58) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} tsubasa_hd2d_noon preset failed: res={res_noon} exp={exp_noon} tel={tel_noon}")

            res_night = client_sc.set_hd2d_camera(look_bundle_name="tsubasa_hd2d_night_floodlight")
            time.sleep(0.05)
            tel_night = client_sc.get_telemetry()
            exp_night = client_sc.export_fx_scene_json()
            if (
                not res_night.get("accepted")
                or res_night.get("look_bundle_name") != "tsubasa_hd2d_night_floodlight"
                or ((exp_night.get("hd2d_look_bundle") or {}).get("name")) != "tsubasa_hd2d_night_floodlight"
                or abs(float((tel_night.get("sprite_rim") or {}).get("intensity", -1.0)) - 0.82) > 0.01
            ):
                raise AssertionError(f"{exe_path.name} tsubasa_hd2d_night_floodlight failed: res={res_night} exp={exp_night} tel={tel_night}")

            imp_rain = client_sc.import_fx_scene_json(
                json.dumps({
                    "schema_version": 1,
                    "rules": [],
                    "hd2d_look_bundle": {"preset": "tsubasa_hd2d_rain_derby"},
                })
            )
            time.sleep(0.05)
            tel_rain = client_sc.get_telemetry()
            exp_rain = client_sc.export_fx_scene_json()
            if (
                not imp_rain.get("accepted")
                or ((exp_rain.get("hd2d_look_bundle") or {}).get("name")) != "tsubasa_hd2d_rain_derby"
                or abs(float((tel_rain.get("atmosphere") or {}).get("weather_sheen", -1.0)) - 0.82) > 0.01
                or not client_sc.diff_fx_scene(exp_rain["json"]).get("digest_match")
            ):
                raise AssertionError(f"{exe_path.name} tsubasa_hd2d_rain_derby import/telemetry mismatch: exp={exp_rain} tel={tel_rain}")

            diff_noon = client_sc.diff_fx_scene(
                json.dumps({
                    "schema_version": 1,
                    "rules": [],
                    "hd2d_look_bundle": {"name": "tsubasa_hd2d_noon"},
                })
            )
            if not diff_noon.get("look_bundle_changed") or not diff_noon.get("atmosphere_changed") or not diff_noon.get("color_grade_changed"):
                raise AssertionError(f"{exe_path.name} Sprint 18D diff_fx_scene mismatch: {diff_noon}")

            res_flat = client_sc.set_hd2d_camera(look_bundle_name="classic_flat")
            time.sleep(0.05)
            tel_flat = client_sc.get_telemetry()
            if (
                not res_flat.get("accepted")
                or (tel_flat.get("hd2d_camera") or {}).get("active")
                or (tel_flat.get("color_grade") or {}).get("active")
                or (tel_flat.get("atmosphere") or {}).get("active")
            ):
                raise AssertionError(f"{exe_path.name} classic_flat bundle restore failed: {tel_flat}")
            results["sprint12_wave_a_verified"] = True

            camp_sc_proc = subprocess.run(
                [
                    str(exe_path),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--no-audio",
                    "--campaign-self-check",
                ],
                cwd=build_dir,
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if camp_sc_proc.returncode != 0:
                raise AssertionError(f"{exe_path.name} --campaign-self-check failed ({camp_sc_proc.returncode}): {camp_sc_proc.stderr}")
            camp_sc_line = camp_sc_proc.stdout.strip().splitlines()[-1]
            _validate_campaign_self_check_doc(json.loads(camp_sc_line), exe_path.name)
            results["campaign_self_check_json"] = camp_sc_line

            all_sc_proc = subprocess.run(
                [
                    str(exe_path),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--mod-pack",
                    str(showcase_dir),
                    "--no-audio",
                    "--self-check-all",
                ],
                cwd=build_dir,
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            if all_sc_proc.returncode != 0:
                raise AssertionError(f"{exe_path.name} --self-check-all failed ({all_sc_proc.returncode}): {all_sc_proc.stderr}")
            all_sc_line = all_sc_proc.stdout.strip().splitlines()[-1]
            _validate_all_self_checks_doc(json.loads(all_sc_line), exe_path.name)
            results["self_check_all_json"] = all_sc_line
            results["sprint11_wave_d_verified"] = True
            results["universal_dry_run_and_emitter_overrides_verified"] = True
            results["dry_run_counters_verified"] = True
            results["dry_run_validation_supported"] = True
            results["ecs_entity_summary_supported"] = True
            results["fx_scene_digest_verified"] = True
            results["manifest_presets_discovered"] = True
            results["showcase_direct_auto_attach"] = True
            results["showcase_direct_rules_loaded"] = rules_sc
            results["showcase_direct_emitters"] = len(em_profs_sc)
            results["showcase_direct_zones"] = len(pz_list_sc)
        finally:
            if client_sc is not None:
                client_sc.disconnect()
            proc_sc.terminate()
            try:
                proc_sc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                proc_sc.kill()
                proc_sc.wait(timeout=2.0)

    return results


def _validate_audio_pack_self_check_doc(doc: Any, label: str = "host") -> None:
    if not isinstance(doc, dict):
        raise AssertionError(f"{label} --audio-pack-self-check output not a JSON object: {doc}")
    for req_key in (
        "total_cue_count",
        "bgm_cue_count",
        "sfx_cue_count",
        "custom_wav_cue_count",
        "synth_fallback_cue_count",
        "unresolved_cue_count",
        "sample_rate",
        "peak_pcm_abs",
        "peak_limit_valid",
        "deterministic_pcm_match",
        "pcm_digest",
    ):
        if req_key not in doc:
            raise AssertionError(f"{label} --audio-pack-self-check missing '{req_key}': {doc}")
    if int(doc["total_cue_count"]) != 26:
        raise AssertionError(f"{label} --audio-pack-self-check expected total_cue_count==26, got {doc['total_cue_count']}")
    if int(doc["bgm_cue_count"]) + int(doc["sfx_cue_count"]) != 26:
        raise AssertionError(f"{label} --audio-pack-self-check cue split != 26: {doc}")
    if not doc.get("peak_limit_valid") or not doc.get("deterministic_pcm_match"):
        raise AssertionError(f"{label} --audio-pack-self-check validity/determinism failed: {doc}")
    peak = int(doc["peak_pcm_abs"])
    if not (0 < peak <= 32767):
        raise AssertionError(f"{label} --audio-pack-self-check peak_pcm_abs out of bounds: {peak}")
    digest = str(doc["pcm_digest"])
    if len(digest) != 16 or any(ch not in "0123456789abcdef" for ch in digest):
        raise AssertionError(f"{label} --audio-pack-self-check invalid pcm_digest: {digest!r}")


def _validate_mod_pack_self_check_doc(doc: Any, label: str = "host") -> None:
    if not isinstance(doc, dict):
        raise AssertionError(f"{label} --mod-pack-self-check output not a JSON object: {doc}")
    for req_key in ("all_checks_passed", "manifest", "sprite_pack", "audio_pack", "shader_presets"):
        if req_key not in doc:
            raise AssertionError(f"{label} --mod-pack-self-check missing '{req_key}': {doc}")
    if not doc.get("all_checks_passed"):
        raise AssertionError(f"{label} --mod-pack-self-check all_checks_passed is False: {doc}")
    man = doc["manifest"]
    if not isinstance(man, dict) or not man.get("valid"):
        raise AssertionError(f"{label} --mod-pack-self-check manifest invalid: {man}")
    sp = doc["sprite_pack"]
    if not isinstance(sp, dict) or not sp.get("bgra_rgba_roundtrip_exact"):
        raise AssertionError(f"{label} --mod-pack-self-check sprite_pack failed: {sp}")
    _validate_audio_pack_self_check_doc(doc["audio_pack"], f"{label}.audio_pack")
    sh = doc["shader_presets"]
    if not isinstance(sh, dict) or not sh.get("all_builtin_valid") or int(sh.get("builtin_count", 0) or 0) < 1:
        raise AssertionError(f"{label} --mod-pack-self-check shader_presets invalid: {sh}")
    s_dig = str(sh.get("shader_inventory_digest") or "")
    if len(s_dig) != 16 or any(ch not in "0123456789abcdef" for ch in s_dig):
        raise AssertionError(f"{label} --mod-pack-self-check invalid shader_inventory_digest: {s_dig!r}")


def _validate_story_self_check_doc(doc: Any, label: str = "host") -> None:
    if not isinstance(doc, dict):
        raise AssertionError(f"{label} --story-self-check output not a JSON object: {doc}")
    for req_key in (
        "all_checks_passed",
        "script_valid",
        "stage_count",
        "covered_stage_count",
        "halftime_cutscene_stage_count",
        "scene_count",
        "total_line_count",
        "canonical_expressions",
        "invalid_expression_count",
        "missing_en_count",
        "missing_ar_count",
        "missing_ja_count",
        "story_digest",
    ):
        if req_key not in doc:
            raise AssertionError(f"{label} --story-self-check missing '{req_key}': {doc}")
    if not doc.get("all_checks_passed") or not doc.get("script_valid"):
        raise AssertionError(f"{label} --story-self-check failed flags: {doc}")
    if int(doc["stage_count"]) != 34 or int(doc["covered_stage_count"]) != 34:
        raise AssertionError(f"{label} --story-self-check expected 34/34 stages covered: {doc}")
    if int(doc["invalid_expression_count"]) != 0:
        raise AssertionError(f"{label} --story-self-check invalid_expression_count != 0: {doc}")
    for mkey in ("missing_en_count", "missing_ar_count", "missing_ja_count"):
        if int(doc[mkey]) != 0:
            raise AssertionError(f"{label} --story-self-check {mkey} != 0: {doc}")
    exprs = doc["canonical_expressions"]
    if not isinstance(exprs, list) or len(exprs) < 4:
        raise AssertionError(f"{label} --story-self-check canonical_expressions invalid: {exprs}")
    s_dig = str(doc["story_digest"] or "")
    if len(s_dig) != 16 or any(ch not in "0123456789abcdef" for ch in s_dig):
        raise AssertionError(f"{label} --story-self-check invalid story_digest: {s_dig!r}")


def _validate_campaign_self_check_doc(doc: Any, label: str = "host") -> None:
    if not isinstance(doc, dict):
        raise AssertionError(f"{label} --campaign-self-check output not a JSON object: {doc}")
    if doc.get("schema") != "captain.classic.campaign_self_check.v1":
        raise AssertionError(f"{label} --campaign-self-check bad schema: {doc.get('schema')!r}")
    if not doc.get("all_checks_passed"):
        raise AssertionError(f"{label} --campaign-self-check all_checks_passed is False: {doc}")
    for ckey in ("stage_count", "covered_stage_count", "localized_en_count", "localized_ar_count", "localized_ja_count"):
        if int(doc.get(ckey, -1)) != 34:
            raise AssertionError(f"{label} --campaign-self-check expected {ckey}==34, got {doc.get(ckey)}")
    dig = str(doc.get("campaign_digest") or "")
    if not dig.startswith("0x") or len(dig) != 18 or any(ch not in "0123456789abcdef" for ch in dig[2:]):
        raise AssertionError(f"{label} --campaign-self-check invalid campaign_digest: {dig!r}")
    stages = doc.get("stages")
    if not isinstance(stages, list) or len(stages) != 34:
        raise AssertionError(f"{label} --campaign-self-check expected 34 stages array, got {len(stages) if isinstance(stages, list) else type(stages)}")


def _validate_all_self_checks_doc(doc: Any, label: str = "host") -> None:
    if not isinstance(doc, dict):
        raise AssertionError(f"{label} --self-check-all output not a JSON object: {doc}")
    if doc.get("schema") != "captain.classic.all_self_checks.v1":
        raise AssertionError(f"{label} --self-check-all bad schema: {doc.get('schema')!r}")
    if not doc.get("all_checks_passed"):
        raise AssertionError(f"{label} --self-check-all all_checks_passed is False: {doc}")
    udig = str(doc.get("unified_digest") or "")
    if not udig.startswith("0x") or len(udig) != 18 or any(ch not in "0123456789abcdef" for ch in udig[2:]):
        raise AssertionError(f"{label} --self-check-all invalid unified_digest: {udig!r}")
    cp = doc.get("checks_passed")
    if not isinstance(cp, dict) or not all(bool(cp.get(k)) for k in ("sprite_pack", "audio_pack", "mod_pack", "story", "campaign")):
        raise AssertionError(f"{label} --self-check-all checks_passed invalid: {cp}")
    _validate_audio_pack_self_check_doc(doc.get("audio_pack"), f"{label}.audio_pack")
    _validate_mod_pack_self_check_doc(doc.get("mod_pack"), f"{label}.mod_pack")
    _validate_story_self_check_doc(doc.get("story"), f"{label}.story")
    _validate_campaign_self_check_doc(doc.get("campaign"), f"{label}.campaign")


def run_supervisory_e2e(
    build_dir: pathlib.Path,
    *,
    require_live_hosts: bool = False,
    probe_wave2_rpc: bool = False,
) -> dict[str, object]:
    build_dir = build_dir.resolve()
    foundation_test = build_dir / _exe_name("classic-host-foundation-runtime-tests")
    foundation_status = "missing"
    if foundation_test.is_file():
        subprocess.run([str(foundation_test)], cwd=build_dir, check=True, capture_output=True, text=True, timeout=30)
        foundation_status = "pass"

    win32_host = build_dir / _exe_name("captain-match-window")
    sdl_host = build_dir / _exe_name("captain-classic-sdl")
    candidates = [("win32", win32_host), ("sdl", sdl_host)]
    live_results: list[dict[str, object]] = []
    skipped_hosts: list[str] = []

    with tempfile.TemporaryDirectory() as tmp:
        scratch = pathlib.Path(tmp)
        pack_path, save_path = _prepare_synthetic_match(build_dir, scratch)
        mod_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        for kind, exe in candidates:
            if not exe.is_file():
                skipped_hosts.append(f"{exe.name}:missing")
                continue
            if not _host_supports_supervisory_port(
                exe,
                host_kind=kind,
                build_dir=build_dir,
                pack_path=pack_path,
                save_path=save_path,
                scratch=scratch,
            ):
                if require_live_hosts:
                    raise AssertionError(f"{exe.name} in {build_dir} does not support --supervisory-port")
                skipped_hosts.append(f"{exe.name}:pending_host_wiring")
                continue
            live_results.append(
                verify_live_host(
                    exe,
                    host_kind=kind,
                    build_dir=build_dir,
                    pack_path=pack_path,
                    save_path=save_path,
                    mod_pack_dir=mod_kit,
                    probe_wave2_rpc=probe_wave2_rpc,
                )
            )
        sc_jsons = [str(r.pop("sprite_pack_self_check_json", "") or "") for r in live_results]
        if len([s for s in sc_jsons if s]) == 2:
            if sc_jsons[0] != sc_jsons[1]:
                raise AssertionError(f"Cross-host --sprite-pack-self-check parity mismatch:\n{sc_jsons[0]}\nvs\n{sc_jsons[1]}")
            for r in live_results:
                r["sprite_pack_self_check_parity"] = True
        ac_jsons = [str(r.pop("audio_pack_self_check_json", "") or "") for r in live_results]
        if len([s for s in ac_jsons if s]) == 2:
            if ac_jsons[0] != ac_jsons[1]:
                raise AssertionError(f"Cross-host --audio-pack-self-check parity mismatch:\n{ac_jsons[0]}\nvs\n{ac_jsons[1]}")
            for r in live_results:
                r["audio_pack_self_check_parity"] = True
        mod_sc_jsons = [str(r.pop("mod_pack_self_check_json", "") or "") for r in live_results]
        if len([s for s in mod_sc_jsons if s]) == 2:
            if mod_sc_jsons[0] != mod_sc_jsons[1]:
                raise AssertionError(f"Cross-host --mod-pack-self-check parity mismatch:\n{mod_sc_jsons[0]}\nvs\n{mod_sc_jsons[1]}")
            for r in live_results:
                r["mod_pack_self_check_parity"] = True
        story_sc_jsons = [str(r.pop("story_self_check_json", "") or "") for r in live_results]
        if len([s for s in story_sc_jsons if s]) == 2:
            if story_sc_jsons[0] != story_sc_jsons[1]:
                raise AssertionError(f"Cross-host --story-self-check parity mismatch:\n{story_sc_jsons[0]}\nvs\n{story_sc_jsons[1]}")
            for r in live_results:
                r["story_self_check_parity"] = True
        camp_sc_jsons = [str(r.pop("campaign_self_check_json", "") or "") for r in live_results]
        if len([s for s in camp_sc_jsons if s]) == 2:
            if camp_sc_jsons[0] != camp_sc_jsons[1]:
                raise AssertionError(f"Cross-host --campaign-self-check parity mismatch:\n{camp_sc_jsons[0]}\nvs\n{camp_sc_jsons[1]}")
            for r in live_results:
                r["campaign_self_check_parity"] = True
        all_sc_jsons = [str(r.pop("self_check_all_json", "") or "") for r in live_results]
        if len([s for s in all_sc_jsons if s]) == 2:
            if all_sc_jsons[0] != all_sc_jsons[1]:
                raise AssertionError(f"Cross-host --self-check-all parity mismatch:\n{all_sc_jsons[0]}\nvs\n{all_sc_jsons[1]}")
            for r in live_results:
                r["self_check_all_parity"] = True

    return {
        "ok": True,
        "build_dir": str(build_dir),
        "foundation_runtime_test": foundation_status,
        "live_hosts": live_results,
        "skipped_hosts": skipped_hosts,
    }


class SupervisoryE2ESelfTests(unittest.TestCase):
    def test_client_against_cpp_supervisory_protocol_contract(self):
        # Exercises real LiveEngineSupervisorClient against local loopback mock in self-test mode
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(original_rules_locked=True)
        client = studio.LiveEngineSupervisorClient()
        try:
            ping = client.connect("127.0.0.1", srv.port)
            self.assertTrue(ping["pong"])
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.trigger_particle_burst(x=64.0, y=64.0, count=8)
            self.assertTrue(ctx.exception.is_original_locked_out)
            srv.original_rules_locked = False
            self.assertTrue(client.set_environment_lighting(ambient_r=0.7).get("accepted"))
            self.assertTrue(client.trigger_particle_burst(x=64.0, y=64.0, count=8).get("accepted"))
        finally:
            client.disconnect()
            srv.close()

    def test_wave2_profiler_reload_and_ring_buffer_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            supports_reload_mod_pack=True,
        )
        client = studio.LiveEngineSupervisorClient()
        ring = studio.SupervisoryTelemetryRingBuffer(maxlen=120)
        try:
            client.connect("127.0.0.1", srv.port)
            snap = client.get_telemetry()
            prof = _validate_profiler_payload(snap.get("profiler"))
            self.assertGreater(prof["frame_total_us"], 0.0)
            self.assertGreaterEqual(len(prof["frame_history_us"]), 4)

            summary = ring.push(snap)
            self.assertTrue(summary["has_profiler"])
            self.assertEqual(summary["sample_count"], 1)
            self.assertGreaterEqual(summary["profiler_sample_count"], 4)
            self.assertGreater(summary["latest_fs_pct"], 0.0)
            self.assertGreater(summary["latest_mp_pct"], 0.0)

            sub = client.subscribe_telemetry(interval_frames=1)
            self.assertTrue(sub["subscribed"])
            client.poll_notifications()
            for note in client.notifications:
                _validate_profiler_payload(note.get("profiler"))
                ring.push(note)
            self.assertGreaterEqual(ring.summary()["sample_count"], 2)
            client.unsubscribe_telemetry()

            # Reset clears all ring history & profiler state cleanly
            ring.clear()
            reset_summary = ring.summary()
            self.assertEqual(reset_summary["sample_count"], 0)
            self.assertEqual(reset_summary["profiler_sample_count"], 0)
            self.assertFalse(reset_summary["has_profiler"])
            self.assertEqual(reset_summary["latest_frame_total_us"], 0.0)

            # reload_mod_pack success, rollback, and -32001 lockout
            ok_res = client.reload_mod_pack(REPO_ROOT / "examples" / "classic_mod_kit", force=False)
            self.assertTrue(ok_res["reloaded"])
            self.assertFalse(ok_res["rolled_back"])
            self.assertEqual(ok_res["error"], "")
            self.assertIsInstance(ok_res.get("changed_files"), list)

            srv.reload_response = {
                "reloaded": False,
                "rolled_back": True,
                "error": "validation failed: malformed scripts.json",
                "changed_files": ["scripts.json"],
            }
            rb_res = client.reload_mod_pack(REPO_ROOT / "examples" / "classic_mod_kit", force=True)
            self.assertFalse(rb_res["reloaded"])
            self.assertTrue(rb_res["rolled_back"])
            self.assertIn("validation failed", rb_res["error"])

            srv.reload_response = None
            srv.original_rules_locked = True
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.reload_mod_pack(REPO_ROOT / "examples" / "classic_mod_kit")
            self.assertTrue(ctx.exception.is_original_locked_out)
            self.assertEqual(ctx.exception.code, -32001)
        finally:
            client.disconnect()
            srv.close()

    def test_wave_c_weather_spotlight_and_hot_reload_telemetry_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            snap_locked = client.get_telemetry()
            hr = snap_locked.get("hot_reload")
            self.assertIsInstance(hr, dict)
            for key in ("attached", "pack_id", "generation", "rollback_count", "last_error"):
                self.assertIn(key, hr)

            for fn in (
                lambda: client.trigger_weather("stadium_snow"),
                lambda: client.spawn_spot_light(entity_id=100002, x=64.0, y=24.0),
                lambda: client.clear_spot_lights(),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertTrue(ctx.exception.is_original_locked_out)
                self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            for wmode in ("stadium_snow", "night_championship", "clear"):
                wres = client.trigger_weather(wmode, intensity=0.9 if wmode != "clear" else 0.0)
                self.assertTrue(wres["accepted"])
                self.assertEqual(wres["weather"], wmode)
            self.assertTrue(client.spawn_spot_light(entity_id=100002, x=64.0, y=24.0, range=220.0)["accepted"])
            self.assertTrue(client.clear_spot_lights()["accepted"])
        finally:
            client.disconnect()
            srv.close()

    def test_wave_d_custom_shader_arena_and_sim_events_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
        )
        client = studio.LiveEngineSupervisorClient()
        bloom = REPO_ROOT / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl"
        try:
            client.connect("127.0.0.1", srv.port)
            snap = client.get_telemetry()
            for ak in ("scratch_peak_bytes", "scratch_capacity_bytes", "overflow_count", "frame_budget_overrun_count"):
                self.assertIn(ak, snap["arena_telemetry"])
            for ck in ("active", "path", "rollback_count", "validation_ok", "last_error"):
                self.assertIn(ck, snap["custom_shader"])
            for sk in ("total_emitted", "last_step_count", "counts_by_kind", "recent"):
                self.assertIn(sk, snap["recent_sim_events"])

            for fn in (
                lambda: client.set_custom_shader(path=bloom),
                lambda: client.clear_custom_shader(),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertTrue(ctx.exception.is_original_locked_out)
                self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            sres = client.set_custom_shader(path=bloom)
            self.assertTrue(sres["accepted"])
            self.assertTrue(sres["validation_ok"])
            snap2 = client.get_telemetry()
            self.assertTrue(snap2["custom_shader"]["active"])
            self.assertIn("night_stadium_bloom.glsl", snap2["custom_shader"]["path"])
            cres = client.clear_custom_shader()
            self.assertTrue(cres["accepted"])
            self.assertTrue(cres["cleared"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint3_wave_a_event_trace_and_script_hooks_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            snap = client.get_telemetry()
            sh = snap.get("script_hooks")
            self.assertIsInstance(sh, dict)
            for key in ("rules_loaded", "triggers_fired", "last_triggered_archetype", "last_event_kind"):
                self.assertIn(key, sh)

            trace_all = client.get_event_trace()
            for key in ("since_sequence", "total_emitted", "returned_count", "events", "script_hooks"):
                self.assertIn(key, trace_all)
            self.assertEqual(trace_all["returned_count"], 16)
            trace_tail = client.get_event_trace(since_sequence=12)
            self.assertEqual(trace_tail["returned_count"], 4)
            self.assertEqual([e["sequence"] for e in trace_tail["events"]], [13, 14, 15, 16])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint3_wave_b_camera_ecs_manifest_and_reset_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            manifest = client.get_foundation_manifest()
            self.assertIn("max_lighting_keyframes", manifest)
            ecs = client.inspect_ecs_entities()
            self.assertFalse(ecs["camera_override_active"])
            kfs = client.get_replay_fx_keyframes()
            self.assertEqual(kfs["total_recorded"], 4)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.set_camera_override(zoom=1.2, pan_x=10.0, pan_y=-5.0)
            self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            self.assertTrue(client.set_camera_override(zoom=1.25, pan_x=12.0, pan_y=-8.0)["accepted"])
            self.assertTrue(client.inspect_ecs_entities()["camera_override_active"])
            self.assertTrue(client.clear_camera_override()["cleared"])
            self.assertFalse(client.inspect_ecs_entities()["camera_override_active"])
            self.assertTrue(client.reset_fx_scene()["reset"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint3_wave_c_shader_uniforms_and_emitter_reload_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            u_orig = client.get_active_shader_uniforms()
            self.assertEqual(u_orig["active_emitter_count"], 0)
            self.assertEqual(u_orig["chromatic_pulse"], 0.0)
            srv.original_rules_locked = False
            u_mod = client.get_active_shader_uniforms()
            self.assertEqual(u_mod["active_emitter_count"], 2)
            self.assertAlmostEqual(u_mod["u_boss_intensity"], 0.85, places=2)
            showcase_kit = REPO_ROOT / "examples" / "rebirth_showcase_kit"
            r_res = client.reload_mod_pack(showcase_kit, force=True)
            self.assertTrue(r_res["reloaded"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint3_wave_d_emitter_profiles_and_trigger_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            profs = client.list_emitter_profiles()
            self.assertEqual(profs["count"], 2)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.trigger_particle_emitter("gold_spark_burst")
            self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            res = client.trigger_particle_emitter("gold_spark_burst", x=128.0, y=120.0, attached_player_id=10)
            self.assertTrue(res["accepted"])
            self.assertEqual(res["emitter_id"], "gold_spark_burst")
            with self.assertRaises(studio.SupervisoryRpcError) as ctx2:
                client.trigger_particle_emitter("unknown_id")
            self.assertEqual(ctx2.exception.code, -32602)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint4_wave_a_pitch_zones_and_weather_crossfade_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            self.assertEqual(client.list_pitch_zones()["count"], 1)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.set_pitch_zone("z1", 96, 160, 72, 168)
            self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            self.assertTrue(
                client.set_pitch_zone(
                    "z1", 96, 160, 72, 168, archetype="overdrive_aura", emitter_id="gold_spark_burst"
                )["accepted"]
            )
            self.assertEqual(client.list_pitch_zones()["count"], 2)
            for w_next in ("stadium_snow", "dusk_sunset", "night_championship", "clear"):
                self.assertTrue(client.trigger_weather(w_next, intensity=0.8 if w_next != "clear" else 0.0)["accepted"])
            self.assertTrue(client.clear_pitch_zones()["cleared"])
            self.assertEqual(client.list_pitch_zones()["count"], 0)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint4_wave_b_export_fx_scene_and_weather_blend_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            snap = client.get_telemetry()
            self.assertAlmostEqual(float(snap["weather_blend_pct"]), 85.0, places=1)
            self.assertEqual(snap["script_hooks"]["last_triggered_pitch_zone"], "penalty_box_surge")
            exp = client.export_fx_scene_json()
            doc = json.loads(exp["json"])
            self.assertEqual(doc["schema_version"], 1)
            self.assertEqual(doc["pitch_zones"][0]["id"], "penalty_box_surge")
        finally:
            client.disconnect()
            srv.close()

    def test_sprint4_wave_c_6502_diff_scripts_skip_cleanly_offline(self):
        missing_rom = REPO_ROOT / "nonexistent_offline_rom_check.nes"
        for script_name in (
            "check_aerial_and_cancellations_original.py",
            "check_subs_fouls_xp_original.py",
            "check_keeper_and_special_power_original.py",
            "check_ai_and_outlet_original.py",
            "check_tactics_and_formations_original.py",
            "check_collisions_and_stuns_original.py",
            "check_stamina_and_fatigue_original.py",
            "check_penalty_and_campaign_original.py",
            "check_special_combos_original.py",
            "check_movement_and_intercept_original.py",
            "check_shot_and_duel_timings_original.py",
            "check_restarts_and_formations_original.py",
            "check_cards_clock_and_conditions_original.py",
            "check_keeper_clearance_and_flow_original.py",
            "check_ai_strategy_and_half_end_original.py",
            "check_keeper_rebound_and_cross_stage_original.py",
            "check_postmatch_and_special_encounters_original.py",
            "check_post_bar_and_boundary_edges_original.py",
            "check_tactics_subs_and_condition_edges_original.py",
            "check_aerial_volleys_and_keeper_charge_original.py",
            "check_wall_block_and_added_time_original.py",
            "check_keeper_catch_crit_and_fatigue_decay_original.py",
            "check_shot_block_rebound_and_ai_counter_original.py",
            "check_one_two_interceptions_and_halftime_flow_original.py",
            "check_campaign_password_edges_and_late_whistle_original.py",
            "check_cpu_ai_movement_and_match_stats_original.py",
            "check_keeper_divergence_and_combo_shots_original.py",
            "check_aerial_shots_wall_blocks_and_captain_morale_original.py",
            "check_extra_time_substitution_fatigue_and_restart_clock_original.py",
        ):
            proc = subprocess.run(
                [sys.executable, str(REPO_ROOT / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=REPO_ROOT,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name} failed offline skip: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint4_wave_d_import_fx_scene_and_tension_profiler_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            snap = client.get_telemetry()
            self.assertIn("p99_frame_us", snap["profiler"])
            self.assertIn("within_60hz_budget_pct", snap["profiler"])
            self.assertAlmostEqual(float(snap["tension_scalar"]), 1.24, places=2)
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.import_fx_scene_json("{invalid")
            self.assertEqual(bad_ctx.exception.code, -32602)
            exp = client.export_fx_scene_json()
            doc = json.loads(exp["json"])
            doc["pitch_zones"].append({
                "id": "e2e_contract_zone",
                "min_x": 40,
                "max_x": 100,
                "min_y": 50,
                "max_y": 150,
                "require_possession": False,
                "cooldown_frames": 15,
                "archetype": "overdrive_aura",
                "emitter_id": "goal_fountain_gold",
                "enabled": True,
            })
            imp = client.import_fx_scene_json(json.dumps(doc))
            self.assertTrue(imp["accepted"])
            self.assertEqual(imp["pitch_zones_count"], 2)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint5_wave_a_showcase_launch_profile_contract(self):
        showcase_dir = REPO_ROOT / "examples" / "rebirth_showcase_kit"
        self.assertTrue(showcase_dir.is_dir())
        gl_cmd = studio.build_supervisory_launch_command(
            showcase_dir,
            port=47820,
            host="win32",
            renderer="gl",
            difficulty="story",
            repo_root=REPO_ROOT,
            allow_missing_binaries=True,
        )
        self.assertEqual(gl_cmd["difficulty"], "story")
        self.assertEqual(gl_cmd["renderer"], "gl")
        self.assertIn("--renderer", gl_cmd["command"])
        self.assertIn("gl", gl_cmd["command"])
        self.assertIn("--mod-pack", gl_cmd["command"])
        self.assertIn(str(showcase_dir), gl_cmd["command"])

    def test_sprint5_wave_b_render_layers_and_conditional_rules_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            res = client.set_render_layers(lights=False, weather=False)
            self.assertTrue(res["accepted"])
            self.assertEqual(
                res["render_layers"],
                {"lights": False, "particles": True, "shockwaves": True, "weather": False, "custom_shader": True},
            )
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_render_layers()
            self.assertEqual(bad_ctx.exception.code, -32602)
            client.reset_fx_scene()
            self.assertTrue(all(client.get_telemetry()["render_layers"].values()))
        finally:
            client.disconnect()
            srv.close()

    def test_sprint5_wave_c_export_replay_fx_and_render_layer_preset_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            rfx = client.export_replay_fx_json()
            self.assertEqual(rfx["schema_version"], 1)
            self.assertEqual(rfx["keyframe_count"], 4)
            doc = json.loads(rfx["json"])
            self.assertEqual(len(doc["keyframes"]), 4)
            res = client.set_render_layers(preset="lights_only")
            self.assertEqual(
                res["render_layers"],
                {"lights": True, "particles": False, "shockwaves": False, "weather": False, "custom_shader": False},
            )
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_render_layers(preset="bogus_preset")
            self.assertEqual(bad_ctx.exception.code, -32602)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint5_wave_d_mod_shaders_swap_and_reset_profiler_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            ms = client.list_mod_shaders()
            names = [s["name"] for s in ms["shaders"]]
            self.assertEqual(names, ["night_stadium_bloom", "retro_scanlines_vignette", "stadium_golden_hour"])
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_custom_shader(shader_name="../bad.glsl")
            self.assertEqual(bad_ctx.exception.code, -32602)
            sw_res = client.set_custom_shader(shader_name="retro_scanlines_vignette.glsl")
            self.assertTrue(sw_res["accepted"])
            sw_gold = client.set_custom_shader(shader_name="stadium_golden_hour.glsl")
            self.assertTrue(sw_gold["accepted"])
            rst = client.reset_profiler_metrics()
            self.assertTrue(rst["accepted"])
            snap = client.get_telemetry()
            self.assertEqual(snap["arena_telemetry"]["peak_lights"], 0)
            self.assertEqual(snap["profiler"]["min_frame_us"], 0)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint6_wave_a_ecs_summary_digest_and_manifest_presets_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            mf = client.get_foundation_manifest()
            self.assertEqual(len(mf["available_weather_presets"]), 8)
            self.assertIn("fog_derby", mf["available_weather_presets"])
            self.assertEqual(mf["available_render_layer_presets"], ["full", "lights_only", "clean_fx", "particles_only"])
            s0 = client.get_ecs_entity_summary()
            d0 = s0["fx_scene_digest"]
            self.assertEqual(client.get_telemetry()["arena_telemetry"]["fx_scene_digest"], d0)
            client.set_render_layers(preset="clean_fx")
            d1 = client.get_ecs_entity_summary()["fx_scene_digest"]
            self.assertNotEqual(d1, d0)
            trace = client.get_event_trace()
            self.assertIn("rule_diagnostics", trace)
            self.assertEqual(trace["rule_diagnostics"]["last_fired_rule_id"], "late_clutch_overdrive")
        finally:
            client.disconnect()
            srv.close()

    def test_sprint6_wave_c_dry_run_replay_fx_and_manifest_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            mf = client.get_foundation_manifest()
            self.assertEqual(mf["replay_fx_capacity"], 128)
            self.assertEqual(mf["rule_count"], 8)
            self.assertEqual(mf["required_zone_rule_count"], 1)
            self.assertIsInstance(mf["pool_caps"], dict)
            self.assertIsInstance(mf["sandbox_shader_uniforms"], list)

            rfx = client.export_replay_fx_json(since_sequence=10, limit=1)
            self.assertEqual(rfx["replay_fx_capacity"], 128)
            self.assertEqual(rfx["keyframe_count"], 1)
            self.assertEqual(json.loads(rfx["json"])["keyframes"][0]["sequence"], 20)

            d0 = client.get_ecs_entity_summary()["fx_scene_digest"]
            dr_sc = client.import_fx_scene_json('{"schema_version": 1, "pitch_zones": []}', dry_run=True)
            self.assertTrue(dr_sc["dry_run"])
            self.assertFalse(dr_sc["accepted"])
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)

            sh_dr = client.set_custom_shader(shader_name="night_stadium_bloom.glsl", dry_run=True)
            self.assertTrue(sh_dr["dry_run"])
            self.assertFalse(sh_dr["accepted"])
            self.assertFalse(client.get_telemetry()["custom_shader"]["active"])

            gen0 = client.get_telemetry()["hot_reload"]["generation"]
            rl_dr = client.reload_mod_pack(REPO_ROOT / "examples" / "rebirth_showcase_kit", dry_run=True)
            self.assertTrue(rl_dr["dry_run"])
            self.assertEqual(client.get_telemetry()["hot_reload"]["generation"], gen0)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint6_wave_d_dry_run_counters_and_delta_pull_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            sh_ok = client.set_custom_shader(shader_name="night_stadium_bloom.glsl", dry_run=True)
            self.assertTrue(sh_ok["dry_run"])
            self.assertTrue(sh_ok["validation_ok"])
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_custom_shader(shader_name="../escape.glsl", dry_run=True)
            self.assertEqual(bad_ctx.exception.code, -32602)
            hr = client.get_telemetry()["hot_reload"]
            self.assertEqual(hr["dry_run_passed_count"], 1)
            self.assertEqual(hr["dry_run_rejected_count"], 1)
            self.assertFalse(client.get_telemetry()["custom_shader"]["active"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint7_wave_a_emitter_overrides_and_universal_dry_run_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            ecs_sum = client.get_ecs_entity_summary()
            for key in ("custom_glsl_active", "weather_preset_id", "camera_zoom"):
                self.assertIn(key, ecs_sum)
            pt0 = srv.ecs_particle_count
            dr_sl = client.set_spot_light(x=128.0, y=32.0, dry_run=True)
            dr_wt = client.set_weather("stadium_snow", intensity=0.6, dry_run=True)
            dr_em = client.trigger_emitter("gold_spark_burst", x=180.0, y=96.0, intensity=2.0, dry_run=True)
            self.assertTrue(dr_sl["dry_run"] and dr_wt["dry_run"] and dr_em["dry_run"])
            self.assertEqual(srv.ecs_particle_count, pt0)
            self.assertEqual(srv.active_weather, "clear")

            with self.assertRaises(studio.SupervisoryRpcError) as bad_em:
                client.trigger_emitter("gold_spark_burst", x=300.0, y=100.0, dry_run=True)
            self.assertEqual(bad_em.exception.code, -32602)

            live_em = client.trigger_emitter("gold_spark_burst", x=180.0, y=96.0, intensity=2.0)
            self.assertTrue(live_em["accepted"])
            self.assertGreater(srv.ecs_particle_count, pt0)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint7_wave_c_shader_uniforms_and_replay_fx_filtering_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            d0 = client.get_ecs_entity_summary()["fx_scene_digest"]
            dr_su = client.set_shader_uniforms(bloom_boost=1.0, vignette_strength=0.4, grade_warmth=-0.2, dry_run=True)
            self.assertTrue(dr_su["dry_run"])
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)

            ok_su = client.set_shader_uniforms(bloom_boost=1.0, vignette_strength=0.4, grade_warmth=-0.2)
            self.assertTrue(ok_su["accepted"])
            self.assertAlmostEqual(client.get_active_shader_uniforms()["u_bloom_boost"], 1.0, places=2)
            self.assertNotEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)

            rfx = client.export_replay_fx(min_frame=10, max_frame=35, kind="boss_moment")
            self.assertEqual([k["sequence"] for k in json.loads(rfx["json"])["keyframes"]], [10, 30])
            with self.assertRaises(studio.SupervisoryRpcError) as bad_rfx:
                client.export_replay_fx(min_frame=40, max_frame=10)
            self.assertEqual(bad_rfx.exception.code, -32602)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint7_wave_d_pool_eviction_and_camera_director_bounds_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            self.assertEqual(client.get_telemetry()["arena_telemetry"]["pool_eviction_count"], 0)
            for _ in range(3):
                client.trigger_emitter("goal_fountain_gold", x=128.0, y=112.0, intensity=2.0)
            self.assertGreater(client.get_telemetry()["arena_telemetry"]["pool_eviction_count"], 0)
            client.reset_profiler_metrics()
            self.assertEqual(client.get_telemetry()["arena_telemetry"]["pool_eviction_count"], 0)

            d0 = client.get_ecs_entity_summary()["fx_scene_digest"]
            dr = client.set_camera_director(camera_zoom=1.25, pan_x=12.0, pan_y=-8.0, dry_run=True)
            self.assertTrue(dr["dry_run"])
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)
            with self.assertRaises(studio.SupervisoryRpcError) as bad_cam:
                client.set_camera_director(camera_zoom=2.5, dry_run=True)
            self.assertEqual(bad_cam.exception.code, -32602)
            live = client.set_camera_director(camera_zoom=1.25, pan_x=12.0, pan_y=-8.0)
            self.assertTrue(live["accepted"])
            self.assertNotEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint8_wave_a_fog_derby_prioritized_zones_and_universal_dry_run_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            mf = client.get_foundation_manifest()
            self.assertEqual(len(mf["available_weather_presets"]), 8)
            self.assertIn("fog_derby", mf["available_weather_presets"])

            d0 = client.get_ecs_entity_summary()["fx_scene_digest"]
            for fn in (
                lambda: client.set_environment_lighting(ambient_r=0.5, dry_run=True),
                lambda: client.spawn_point_light(x=128.0, y=120.0, dry_run=True),
                lambda: client.clear_point_lights(dry_run=True),
                lambda: client.clear_spot_lights(dry_run=True),
                lambda: client.trigger_particle_burst(x=128.0, y=120.0, dry_run=True),
                lambda: client.set_shader_preset("crt_scanlines", dry_run=True),
                lambda: client.clear_custom_shader(dry_run=True),
                lambda: client.trigger_boss_moment("overdrive_aura", dry_run=True),
                lambda: client.clear_camera_override(dry_run=True),
                lambda: client.reset_fx_scene(dry_run=True),
                lambda: client.add_pitch_zone("p1", 40, 100, 60, 160, priority=500, dry_run=True),
                lambda: client.clear_pitch_zones(dry_run=True),
                lambda: client.set_render_layers(preset="clean_fx", dry_run=True),
                lambda: client.reset_profiler_metrics(dry_run=True),
                lambda: client.set_weather("fog_derby", intensity=0.8, dry_run=True),
            ):
                res = fn()
                self.assertTrue(res["dry_run"])
                self.assertFalse(res["accepted"])
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)
            self.assertEqual(srv.active_weather, "clear")

            with self.assertRaises(studio.SupervisoryRpcError) as bad_z:
                client.add_pitch_zone("bad_inv", 160, 60, 40, 120, priority=10)
            self.assertEqual(bad_z.exception.code, -32602)

            pz = client.add_pitch_zone("prio_mid", 60, 140, 70, 170, priority=450)
            self.assertTrue(pz["accepted"])
            self.assertEqual(pz["priority"], 450)

            fog = client.set_weather("fog_derby", intensity=0.85)
            self.assertTrue(fog["accepted"])
            self.assertEqual(srv.active_weather, "fog_derby")
            self.assertEqual(client.get_ecs_entity_summary()["weather_preset_id"], 7)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint8_wave_b_arena_highwater_rule_diag_and_diff_fx_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            d_orig = c_orig.diff_fx_scene(json.dumps({
                "schema_version": 1,
                "rules": [],
                "weather": {"kind": "fog_derby", "intensity": 0.85},
            }))
            self.assertTrue(d_orig["original_rules_locked"])
            self.assertFalse(d_orig["digest_match"])
            self.assertTrue(d_orig["weather_changed"])
            self.assertEqual(c_orig.get_telemetry()["rule_diagnostics"]["suppressed_cooldown_count"], 0)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            telem = client.get_telemetry()
            self.assertIn("scratch_high_water_pct", telem["arena_telemetry"])
            self.assertIn("match_arena_peak_bytes", telem["arena_telemetry"])
            self.assertEqual(telem["rule_diagnostics"]["suppressed_cooldown_count"], 2)
            self.assertEqual(telem["rule_diagnostics"]["priority_preempt_count"], 1)
            self.assertEqual(telem["rule_diagnostics"]["last_fired_rule_priority"], 500)
            self.assertEqual(client.get_ecs_entity_summary()["rule_diagnostics"]["last_triggered_zone_priority"], 250)

            exp_raw = client.export_fx_scene_json()["json"]
            m_res = client.diff_fx_scene(exp_raw)
            self.assertTrue(m_res["digest_match"])
            self.assertFalse(m_res["weather_changed"])

            cand = json.loads(exp_raw)
            cand["weather"] = {"kind": "fog_derby", "intensity": 0.85}
            d_res = client.diff_fx_scene(json.dumps(cand))
            self.assertFalse(d_res["digest_match"])
            self.assertTrue(d_res["weather_changed"])
            self.assertEqual(srv.active_weather, "clear")

            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.diff_fx_scene("{bad_json")
            self.assertEqual(bad_ctx.exception.code, -32602)

            with self.assertRaises(studio.SupervisoryRpcError) as bad_glsl:
                client.diff_fx_scene(json.dumps({"schema_version": 1, "custom_shader": {"active": True, "source": "#version 330 core\nvoid main(){while(true){}}"}}))
            self.assertEqual(bad_glsl.exception.code, -32602)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint8_wave_c_stage_cache_hot_reload_morph_frames_and_ambient_rig_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            snap_o = c_orig.get_telemetry()
            ecs_o = c_orig.get_ecs_entity_summary()
            for obj in (snap_o, ecs_o):
                self.assertEqual(obj["hot_reload"]["poll_count"], 5)
                self.assertEqual(obj["hot_reload"]["reload_count"], 1)
                self.assertEqual(obj["stage_cache"]["populated_stage_count"], 3)
                self.assertFalse(obj["shader_morph"]["active"])
                self.assertEqual(obj["ambient_rig"]["id"], "daylight")
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_shader_uniforms(bloom_boost=0.8, morph_frames=30)
            self.assertEqual(lock_ctx.exception.code, -32001)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_dr_ctx:
                c_orig.set_shader_uniforms(bloom_boost=0.8, morph_frames=30, dry_run=True)
            self.assertEqual(lock_dr_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_mf in (-1, 301, True):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.call("set_shader_uniforms", {"bloom_boost": 0.9, "morph_frames": bad_mf, "dry_run": True})
                self.assertEqual(bad_ctx.exception.code, -32602)
            self.assertFalse(srv.shader_morph["active"])

            dr_res = client.set_shader_uniforms(bloom_boost=1.0, morph_frames=45, dry_run=True)
            self.assertTrue(dr_res["dry_run"])
            self.assertFalse(dr_res["accepted"])
            self.assertEqual(dr_res["morph_frames"], 45)
            self.assertFalse(client.get_telemetry()["shader_morph"]["active"])

            live_res = client.set_shader_uniforms(bloom_boost=1.0, vignette_strength=0.4, morph_frames=45)
            self.assertTrue(live_res["accepted"])
            self.assertEqual(live_res["morph_frames"], 45)
            sm = client.get_telemetry()["shader_morph"]
            self.assertTrue(sm["active"])
            self.assertEqual(sm["total_frames"], 45)

            client.set_weather("dusk_floodlights", intensity=0.85)
            ar = client.get_ecs_entity_summary()["ambient_rig"]
            self.assertEqual(ar["id"], "floodlight_night")
            self.assertEqual(ar["floodlight_count"], 4)

            client.reset_fx_scene()
            self.assertFalse(client.get_telemetry()["shader_morph"]["active"])
            self.assertEqual(client.get_telemetry()["ambient_rig"]["id"], "daylight")
        finally:
            client.disconnect()
            srv.close()

    def test_sprint8_wave_d_ambient_rig_lighting_morph_and_diff_fx_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            for fn in (
                lambda: c_orig.set_environment_lighting(ambient_rig="floodlight_night", morph_frames=30),
                lambda: c_orig.set_environment_lighting(ambient_rig="floodlight_night", morph_frames=30, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_kw in (
                {"ambient_rig": "unknown_rig"},
                {"ambient_rig": "sunset_amber", "morph_frames": 301},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.set_environment_lighting(dry_run=True, **bad_kw)
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr_res = client.set_environment_lighting(ambient_rig="sunset_amber", morph_frames=24, dry_run=True)
            self.assertTrue(dr_res["dry_run"])
            self.assertFalse(dr_res["accepted"])
            self.assertEqual(dr_res["ambient_rig"], "sunset_amber")
            self.assertEqual(dr_res["morph_frames"], 24)
            self.assertEqual(client.get_telemetry()["ambient_rig"]["id"], "daylight")

            live_res = client.set_environment_lighting(ambient_rig="sunset_amber", morph_frames=0)
            self.assertTrue(live_res["accepted"])
            self.assertEqual(live_res["ambient_rig"], "sunset_amber")
            exp = client.export_fx_scene_json()
            self.assertEqual(exp["ambient_rig"]["id"], "sunset_amber")
            d_match = client.diff_fx_scene(exp["json"])
            self.assertTrue(d_match["digest_match"])
            self.assertFalse(d_match["ambient_rig_changed"])
            self.assertFalse(d_match["shader_morph_changed"])

            cand = json.loads(exp["json"])
            cand["ambient_rig"] = "floodlight_night"
            cand["shader_morph"] = {"active": True, "remaining_frames": 15, "total_frames": 30, "progress_pct": 50.0}
            d_delta = client.diff_fx_scene(json.dumps(cand))
            self.assertFalse(d_delta["digest_match"])
            self.assertTrue(d_delta["ambient_rig_changed"])
            self.assertTrue(d_delta["shader_morph_changed"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint9_wave_a_hd2d_camera_and_rule_diag_rig_morph_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            t_o = c_orig.get_telemetry()
            e_o = c_orig.get_ecs_entity_summary()
            self.assertFalse(t_o["hd2d_camera"]["active"])
            self.assertFalse(e_o["hd2d_camera"]["active"])
            self.assertEqual(t_o["rule_diagnostics"]["ambient_rig_transitions"], 0)
            self.assertEqual(t_o["rule_diagnostics"]["shader_morph_triggers"], 0)
            for fn in (
                lambda: c_orig.set_hd2d_camera(pitch_tilt_deg=18.0, dof_strength=0.45),
                lambda: c_orig.set_hd2d_camera(pitch_tilt_deg=18.0, dof_strength=0.45, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            t_r = client.get_telemetry()
            self.assertEqual(t_r["rule_diagnostics"]["ambient_rig_transitions"], 2)
            self.assertEqual(t_r["rule_diagnostics"]["shader_morph_triggers"], 4)
            for bad_payload in (
                {"dry_run": True},
                {"pitch_tilt_deg": 60.0, "dry_run": True},
                {"dof_strength": 1.5, "dry_run": True},
                {"unknown_param": 1.0, "dry_run": True},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.call("set_hd2d_camera", bad_payload)
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr_res = client.set_hd2d_camera(pitch_tilt_deg=18.0, fov_deg=36.0, dof_strength=0.45, dry_run=True)
            self.assertTrue(dr_res["dry_run"])
            self.assertFalse(dr_res["accepted"])
            self.assertTrue(dr_res["hd2d_camera"]["active"])
            self.assertFalse(client.get_telemetry()["hd2d_camera"]["active"])

            live_res = client.set_hd2d_camera(pitch_tilt_deg=18.0, fov_deg=36.0, camera_height=220.0, dof_focal_distance=200.0, dof_strength=0.45)
            self.assertTrue(live_res["accepted"])
            self.assertTrue(client.get_telemetry()["hd2d_camera"]["active"])
            self.assertAlmostEqual(client.get_ecs_entity_summary()["hd2d_camera"]["pitch_tilt_deg"], 18.0, places=2)

            client.reset_fx_scene()
            self.assertFalse(client.get_telemetry()["hd2d_camera"]["active"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint9_wave_b_hd2d_fog_shadow_diff_and_zone_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            self.assertEqual(c_orig.get_telemetry()["rule_diagnostics"]["hd2d_camera_triggers"], 0)
            for fn in (
                lambda: c_orig.set_hd2d_camera(horizon_fog_density=0.35, ground_shadow_strength=0.55),
                lambda: c_orig.set_pitch_zone("z_o", 60, 120, 60, 140, hd2d_camera={"pitch_tilt_deg": 20.0}, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            self.assertEqual(client.get_telemetry()["rule_diagnostics"]["hd2d_camera_triggers"], 3)
            for bad_fn in (
                lambda: client.set_hd2d_camera(horizon_fog_density=1.4, dry_run=True),
                lambda: client.set_pitch_zone("z_bad", 40, 100, 50, 140, hd2d_camera={"pitch_tilt_deg": 75.0}, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    bad_fn()
                self.assertEqual(bad_ctx.exception.code, -32602)

            live = client.set_hd2d_camera(pitch_tilt_deg=20.0, horizon_fog_density=0.35, ground_shadow_strength=0.55)
            self.assertTrue(live["accepted"])
            self.assertAlmostEqual(client.get_telemetry()["hd2d_camera"]["horizon_fog_density"], 0.35, places=2)
            pz = client.add_pitch_zone("z_hd", 48, 120, 60, 160, hd2d_camera={"pitch_tilt_deg": 24.0, "horizon_fog_density": 0.45})
            self.assertTrue(pz["accepted"])
            exp = client.export_fx_scene_json()
            self.assertTrue(client.diff_fx_scene(exp["json"])["digest_match"])
            cand = json.loads(exp["json"])
            cand["hd2d_camera"] = {"pitch_tilt_deg": 32.0, "horizon_fog_density": 0.70, "ground_shadow_strength": 0.80}
            d_res = client.diff_fx_scene(json.dumps(cand))
            self.assertFalse(d_res["digest_match"])
            self.assertTrue(d_res["hd2d_camera_changed"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint9_wave_c_hd2d_camera_morph_and_zone_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            self.assertFalse(c_orig.get_telemetry()["hd2d_camera_morph"]["active"])
            self.assertFalse(c_orig.get_ecs_entity_summary()["hd2d_camera_morph"]["active"])
            for fn in (
                lambda: c_orig.set_hd2d_camera(pitch_tilt_deg=20.0, morph_frames=45),
                lambda: c_orig.set_hd2d_camera(pitch_tilt_deg=20.0, morph_frames=45, dry_run=True),
                lambda: c_orig.set_pitch_zone("z_o_hm", 60, 120, 60, 140, hd2d_camera={"pitch_tilt_deg": 20.0}, hd2d_morph_frames=30, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_fn in (
                lambda: client.set_hd2d_camera(pitch_tilt_deg=20.0, morph_frames=301, dry_run=True),
                lambda: client.set_pitch_zone("z_bad_hm", 40, 100, 50, 140, hd2d_camera={"pitch_tilt_deg": 20.0}, hd2d_morph_frames=301, dry_run=True),
                lambda: client.set_pitch_zone("z_conf_hm", 40, 100, 50, 140, hd2d_camera={"pitch_tilt_deg": 20.0, "morph_frames": 20}, hd2d_morph_frames=10, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    bad_fn()
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr_res = client.set_hd2d_camera(pitch_tilt_deg=22.0, morph_frames=45, dry_run=True)
            self.assertTrue(dr_res["dry_run"])
            self.assertEqual(dr_res["morph_frames"], 45)
            self.assertFalse(client.get_telemetry()["hd2d_camera_morph"]["active"])

            live = client.set_hd2d_camera(pitch_tilt_deg=22.0, horizon_fog_density=0.40, ground_shadow_strength=0.60, morph_frames=45)
            self.assertTrue(live["accepted"])
            self.assertEqual(live["morph_frames"], 45)
            self.assertTrue(client.get_telemetry()["hd2d_camera_morph"]["active"])
            self.assertEqual(client.get_ecs_entity_summary()["hd2d_camera_morph"]["total_frames"], 45)

            pz = client.add_pitch_zone("z_hd_m", 48, 120, 60, 160, hd2d_camera={"pitch_tilt_deg": 24.0}, hd2d_morph_frames=24)
            self.assertTrue(pz["accepted"])
            exp = client.export_fx_scene_json()
            self.assertTrue(exp["hd2d_camera_morph"]["active"])
            self.assertTrue(client.diff_fx_scene(exp["json"])["digest_match"])
            cand = json.loads(exp["json"])
            cand["hd2d_camera_morph"] = {"active": True, "remaining_frames": 10, "total_frames": 60, "progress_pct": 83.3}
            d_res = client.diff_fx_scene(json.dumps(cand))
            self.assertFalse(d_res["digest_match"])
            self.assertTrue(d_res["hd2d_camera_morph_changed"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint9_wave_d_hd2d_preset_persistence_and_trace_diag_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            self.assertEqual(c_orig.get_telemetry()["hd2d_camera_preset"], "classic_flat")
            self.assertEqual(c_orig.get_ecs_entity_summary()["hd2d_camera_preset"], "classic_flat")
            tr_o = c_orig.get_event_trace()
            self.assertEqual(tr_o["rule_diagnostics"]["hd2d_camera_triggers"], 0)
            for fn in (
                lambda: c_orig.set_hd2d_camera(preset="hd2d_diorama"),
                lambda: c_orig.set_hd2d_camera(preset="hd2d_diorama", dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            tr = client.get_event_trace()
            for dk in ("ambient_rig_transitions", "shader_morph_triggers", "hd2d_camera_triggers"):
                self.assertIn(dk, tr["rule_diagnostics"])

            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_hd2d_camera(preset="bad_preset", dry_run=True)
            self.assertEqual(bad_ctx.exception.code, -32602)

            dr_res = client.set_hd2d_camera(preset="hd2d_diorama", dry_run=True)
            self.assertTrue(dr_res["dry_run"])
            self.assertEqual(dr_res["preset"], "hd2d_diorama")
            self.assertEqual(client.get_telemetry()["hd2d_camera_preset"], "classic_flat")

            live = client.set_hd2d_camera(preset="hd2d_diorama")
            self.assertTrue(live["accepted"])
            self.assertEqual(client.get_telemetry()["hd2d_camera_preset"], "hd2d_diorama")

            exp = client.export_fx_scene_json()
            self.assertEqual(exp["hd2d_camera_preset"], "hd2d_diorama")
            self.assertFalse(client.diff_fx_scene(exp["json"])["hd2d_camera_preset_changed"])

            d_res = client.diff_fx_scene('{"schema_version": 1, "rules": [], "hd2d_camera_preset": "hd2d_night_rain"}')
            self.assertFalse(d_res["digest_match"])
            self.assertTrue(d_res["hd2d_camera_preset_changed"])

            with self.assertRaises(studio.SupervisoryRpcError) as bad_imp:
                client.import_fx_scene_json('{"schema_version": 1, "rules": [], "hd2d_camera_preset": "bad_preset"}')
            self.assertEqual(bad_imp.exception.code, -32602)
            self.assertEqual(client.get_telemetry()["hd2d_camera_preset"], "hd2d_diorama")

            self.assertTrue(client.import_fx_scene_json('{"schema_version": 1, "rules": [], "hd2d_camera_preset": "hd2d_night_rain"}')["accepted"])
            self.assertEqual(client.get_telemetry()["hd2d_camera_preset"], "hd2d_night_rain")
        finally:
            client.disconnect()
            srv.close()

    def test_sprint10_wave_a_shadows_zone_preset_and_replay_hd2d_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            self.assertEqual(c_orig.get_telemetry()["hd2d_shadow_count"], 0)
            self.assertEqual(c_orig.get_ecs_entity_summary()["hd2d_shadow_count"], 0)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_pitch_zone("orig_zp", 40, 100, 50, 140, hd2d_camera_preset="hd2d_diorama", dry_run=True)
            self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            self.assertEqual(client.get_telemetry()["hd2d_shadow_count"], 0)
            client.set_hd2d_camera(preset="hd2d_diorama")
            self.assertGreater(client.get_telemetry()["hd2d_shadow_count"], 0)
            self.assertEqual(client.get_telemetry()["hd2d_shadow_count"], client.get_ecs_entity_summary()["hd2d_shadow_count"])

            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_pitch_zone(
                    "bad_conflict", 40, 100, 50, 140,
                    hd2d_camera={"preset": "hd2d_diorama"},
                    hd2d_camera_preset="hd2d_night_rain",
                    dry_run=True,
                )
            self.assertEqual(bad_ctx.exception.code, -32602)

            self.assertTrue(client.add_pitch_zone("z_p", 48, 120, 60, 160, hd2d_camera_preset="hd2d_night_rain", hd2d_morph_frames=24)["accepted"])
            self.assertEqual(client.list_pitch_zones()["zones"][-1]["hd2d_camera_preset"], "hd2d_night_rain")

            rfx = client.export_replay_fx(kind="hd2d_camera_change")
            doc = json.loads(rfx["json"])
            self.assertGreaterEqual(len(doc["keyframes"]), 1)
            self.assertIn("hd2d_camera_change", doc["keyframes"][-1]["reasons"])
            self.assertEqual(doc["keyframes"][-1]["hd2d_camera_preset"], "hd2d_diorama")
        finally:
            client.disconnect()
            srv.close()

    def test_sprint10_wave_b_look_json_schema_and_replay_inspector_contract(self):
        import test_classic_creator_studio as tcs

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            res = client.set_hd2d_camera(
                pitch_tilt_deg=24.5,
                fov_deg=33.5,
                camera_height=245.0,
                dof_focal_distance=215.0,
                dof_strength=0.55,
                horizon_fog_density=0.32,
                ground_shadow_strength=0.68,
            )
            self.assertTrue(res["accepted"])
            kfs = client.get_replay_fx_keyframes()
            hd_kfs = [k for k in kfs["keyframes"] if "hd2d_camera_change" in (k.get("reasons") or [])]
            self.assertGreaterEqual(len(hd_kfs), 1)
            self.assertAlmostEqual(float(hd_kfs[-1]["hd2d_pitch_tilt_deg"]), 24.5, places=2)
            self.assertAlmostEqual(float(hd_kfs[-1]["hd2d_dof_strength"]), 0.55, places=2)
            self.assertAlmostEqual(float(hd_kfs[-1]["hd2d_ground_shadow_strength"]), 0.68, places=2)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint10_wave_c_shadow_softness_and_ambient_contrast_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_hd2d_camera(shadow_softness=0.45, ambient_contrast=1.22, dry_run=True)
            self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            dio = client.set_hd2d_camera(preset="hd2d_diorama")
            self.assertAlmostEqual(float(dio["hd2d_camera"]["shadow_softness"]), 0.35, places=2)
            self.assertAlmostEqual(float(dio["hd2d_camera"]["ambient_contrast"]), 1.08, places=2)
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_hd2d_camera(ambient_contrast=2.0, dry_run=True)
            self.assertEqual(bad_ctx.exception.code, -32602)
            live = client.set_hd2d_camera(shadow_softness=0.45, ambient_contrast=1.22)
            self.assertTrue(live["accepted"])
            self.assertAlmostEqual(float(client.get_telemetry()["hd2d_camera"]["shadow_softness"]), 0.45, places=2)
            self.assertAlmostEqual(float(client.get_ecs_entity_summary()["hd2d_camera"]["ambient_contrast"]), 1.22, places=2)
        finally:
            client.disconnect()
            srv.close()

    def test_sprint10_wave_d_sprite_rim_and_look_json_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_hd2d_camera(
                    sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "angle_deg": 120.0},
                    dry_run=True,
                )
            self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_hd2d_camera(sprite_rim={"intensity": 1.5}, dry_run=True)
            self.assertEqual(bad_ctx.exception.code, -32602)

            live = client.set_hd2d_camera(
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0}
            )
            self.assertTrue(live["accepted"])
            self.assertAlmostEqual(float(client.get_telemetry()["sprite_rim"]["intensity"]), 0.65, places=2)
            self.assertAlmostEqual(float(client.get_ecs_entity_summary()["sprite_rim"]["angle_deg"]), 120.0, places=1)

            exp = client.export_fx_scene_json()
            cand = json.loads(exp["json"])
            cand["sprite_rim"]["intensity"] = 0.25
            d_res = client.diff_fx_scene(json.dumps(cand))
            self.assertFalse(d_res["digest_match"])
            self.assertTrue(d_res["sprite_rim_changed"])
        finally:
            client.disconnect()
            srv.close()

    def test_sprint11_wave_a_morph_rim_zone_replay_and_audio_self_check_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_pitch_zone(
                    "orig_rim_morph",
                    40,
                    100,
                    50,
                    140,
                    sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "angle_deg": 120.0},
                    hd2d_morph_frames=24,
                    dry_run=True,
                )
            self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            with self.assertRaises(studio.SupervisoryRpcError) as conf_ctx:
                client.set_pitch_zone(
                    "bad_rim_morph",
                    40,
                    100,
                    50,
                    140,
                    sprite_rim={"intensity": 0.65, "morph_frames": 20},
                    hd2d_morph_frames=10,
                    dry_run=True,
                )
            self.assertEqual(conf_ctx.exception.code, -32602)

            pz = client.set_pitch_zone(
                "wave_a_z",
                48,
                128,
                48,
                148,
                hd2d_camera={"shadow_softness": 0.45, "ambient_contrast": 1.18},
                sprite_rim={"intensity": 0.72, "thickness_px": 2.6, "angle_deg": 135.0},
                hd2d_morph_frames=24,
            )
            self.assertTrue(pz["accepted"])
            zones = client.list_pitch_zones()["zones"]
            zmatch = [z for z in zones if z.get("id") == "wave_a_z"][0]
            self.assertEqual(int(zmatch["hd2d_morph_frames"]), 24)
            self.assertAlmostEqual(float(zmatch["sprite_rim"]["intensity"]), 0.72, places=2)

            cam = client.set_hd2d_camera(
                shadow_softness=0.45,
                ambient_contrast=1.18,
                sprite_rim={"intensity": 0.72, "thickness_px": 2.6, "angle_deg": 135.0},
                morph_frames=24,
            )
            self.assertTrue(cam["accepted"])
            self.assertEqual(int(cam["morph_frames"]), 24)
            kfs = client.get_replay_fx_keyframes()["keyframes"]
            latest_hd = [k for k in kfs if "hd2d_camera_change" in (k.get("reasons") or [])][-1]
            self.assertAlmostEqual(float(latest_hd["hd2d_shadow_softness"]), 0.45, places=2)
            self.assertAlmostEqual(float(latest_hd["hd2d_ambient_contrast"]), 1.18, places=2)
            self.assertAlmostEqual(float(latest_hd["sprite_rim_intensity"]), 0.72, places=2)
            self.assertAlmostEqual(float(latest_hd["sprite_rim_thickness_px"]), 2.6, places=2)
            self.assertAlmostEqual(float(latest_hd["sprite_rim_angle_deg"]), 135.0, places=1)
        finally:
            client.disconnect()
            srv.close()

        valid_ac = {
            "total_cue_count": 26,
            "bgm_cue_count": 10,
            "sfx_cue_count": 16,
            "custom_wav_cue_count": 0,
            "synth_fallback_cue_count": 26,
            "unresolved_cue_count": 0,
            "sample_rate": 44100,
            "peak_pcm_abs": 32767,
            "peak_limit_valid": True,
            "deterministic_pcm_match": True,
            "pcm_digest": "1f88e69ca3d32a2e",
            "pack_name": "",
        }
        _validate_audio_pack_self_check_doc(valid_ac, "self_test")
        with self.assertRaises(AssertionError):
            _validate_audio_pack_self_check_doc({**valid_ac, "total_cue_count": 25}, "bad_count")
        with self.assertRaises(AssertionError):
            _validate_audio_pack_self_check_doc({**valid_ac, "peak_limit_valid": False}, "bad_peak")
        with self.assertRaises(AssertionError):
            _validate_audio_pack_self_check_doc({**valid_ac, "deterministic_pcm_match": False}, "bad_det")

    def test_sprint11_wave_b_gate50_and_look_bundle_mod_self_check_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_hd2d_camera(look_bundle_name="orig_bundle", dry_run=True)
            self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_bn in ("", "x" * 48):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.set_hd2d_camera(look_bundle_name=bad_bn, dry_run=True)
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr_res = client.set_hd2d_camera(
                preset="hd2d_diorama",
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "angle_deg": 120.0},
                look_bundle_name="derby_night_look",
                dry_run=True,
            )
            self.assertTrue(dr_res["dry_run"])
            self.assertEqual(dr_res.get("look_bundle_name"), "derby_night_look")

            res = client.set_hd2d_camera(
                preset="hd2d_diorama",
                sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "angle_deg": 120.0},
                look_bundle_name="derby_night_look",
            )
            self.assertTrue(res["accepted"])

            exp = client.export_fx_scene_json()
            self.assertEqual((exp.get("hd2d_look_bundle") or {}).get("name"), "derby_night_look")
            cand = json.loads(exp["json"])
            cand.setdefault("hd2d_look_bundle", {})["name"] = "renamed_look_bundle"
            diff = client.diff_fx_scene(json.dumps(cand))
            self.assertTrue(diff["look_bundle_changed"])
            self.assertTrue(diff["look_bundle_name_changed"])
        finally:
            client.disconnect()
            srv.close()

        sample_mod_sc = {
            "all_checks_passed": True,
            "manifest": {"has_mod": True, "valid": True, "pack_id": "example.rebirth.showcase"},
            "sprite_pack": {"frames_progressed": True, "bgra_rgba_roundtrip_exact": True},
            "audio_pack": {
                "total_cue_count": 26,
                "bgm_cue_count": 10,
                "sfx_cue_count": 16,
                "custom_wav_cue_count": 0,
                "synth_fallback_cue_count": 26,
                "unresolved_cue_count": 0,
                "sample_rate": 44100,
                "peak_pcm_abs": 32767,
                "peak_limit_valid": True,
                "deterministic_pcm_match": True,
                "pcm_digest": "1f88e69ca3d32a2e",
            },
            "shader_presets": {
                "builtin_count": 4,
                "all_builtin_valid": True,
                "shader_inventory_digest": "0123456789abcdef",
            },
        }
        _validate_mod_pack_self_check_doc(sample_mod_sc, "self_test")
        with self.assertRaises(AssertionError):
            _validate_mod_pack_self_check_doc({**sample_mod_sc, "all_checks_passed": False}, "bad_mod")

    def test_sprint11_wave_c_gate51_dof_bloom_and_story_self_check_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                c_orig.set_hd2d_camera(
                    dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
                    dry_run=True,
                )
            self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_kwargs in (
                {"focal_y": 0.95},
                {"focal_band": 0.05},
                {"bloom_threshold": 0.20},
                {"bloom_knee": 0.60},
                {"dof_bloom": {}},
                {"dof_bloom": {"focal_y": 0.25}, "focal_y": 0.75},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.set_hd2d_camera(**bad_kwargs, dry_run=True)
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr = client.set_hd2d_camera(
                dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
                morph_frames=24,
                dry_run=True,
            )
            self.assertTrue(dr["dry_run"])
            self.assertAlmostEqual(float((dr.get("dof_bloom") or {}).get("focal_y", -1.0)), 0.24, places=2)
            self.assertAlmostEqual(float((client.get_telemetry().get("dof_bloom") or {}).get("focal_y", -1.0)), 0.50, places=2)

            res = client.set_hd2d_camera(
                dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
                morph_frames=24,
            )
            self.assertTrue(res["accepted"])
            kfs = client.get_replay_fx_keyframes()["keyframes"]
            latest_hd = [k for k in kfs if "hd2d_camera_change" in (k.get("reasons") or [])][-1]
            self.assertAlmostEqual(float(latest_hd["hd2d_focal_y"]), 0.24, places=2)
            self.assertAlmostEqual(float(latest_hd["hd2d_focal_band"]), 0.18, places=2)
            self.assertAlmostEqual(float(latest_hd["bloom_threshold"]), 0.42, places=2)
            self.assertAlmostEqual(float(latest_hd["bloom_knee"]), 0.36, places=2)

            exp = client.export_fx_scene_json()
            self.assertAlmostEqual(float(((exp.get("hd2d_look_bundle") or {}).get("dof_bloom") or {}).get("focal_y", -1.0)), 0.24, places=2)
            cand = json.loads(exp["json"])
            cand.pop("dof_bloom", None)
            cand.setdefault("hd2d_look_bundle", {}).setdefault("dof_bloom", {})["focal_y"] = 0.75
            diff = client.diff_fx_scene(json.dumps(cand))
            self.assertTrue(diff["dof_bloom_changed"])
            self.assertTrue(diff["look_bundle_changed"])
        finally:
            client.disconnect()
            srv.close()

        sample_story = {
            "all_checks_passed": True,
            "script_valid": True,
            "script_id": "builtin.classic.34stage",
            "entry_scene_id": "stage01_pre",
            "stage_count": 34,
            "covered_stage_count": 34,
            "halftime_cutscene_stage_count": 34,
            "scene_count": 68,
            "total_line_count": 204,
            "choice_count": 34,
            "branch_target_count": 34,
            "canonical_expressions": ["determined", "focused", "confident", "shocked"],
            "invalid_expression_count": 0,
            "missing_en_count": 0,
            "missing_ar_count": 0,
            "missing_ja_count": 0,
            "story_digest": "0123456789abcdef",
        }
        _validate_story_self_check_doc(sample_story, "self_test")
        with self.assertRaises(AssertionError):
            _validate_story_self_check_doc({**sample_story, "covered_stage_count": 33}, "bad_stages")
        with self.assertRaises(AssertionError):
            _validate_story_self_check_doc({**sample_story, "invalid_expression_count": 1}, "bad_expr")

    def test_sprint11_wave_d_gate52_color_grade_atmosphere_and_self_check_all_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            for lock_kwargs in (
                {"color_grade": {"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18}},
                {"atmosphere": {"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48}},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    c_orig.set_hd2d_camera(**lock_kwargs, dry_run=True)
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_kwargs in (
                {"vignette_strength": 0.90},
                {"saturation": 2.50},
                {"contrast": 0.30},
                {"color_grade": {"shadow_tint_rgb": [1.2, 0.5, 0.5]}},
                {"color_grade": {"vignette_strength": 0.30}, "vignette_strength": 0.60},
                {"sky_horizon_mix": 1.20},
                {"sun_azimuth_deg": 400.0},
                {"atmosphere": {"sky_horizon_mix": 0.20}, "sky_horizon_mix": 0.70},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.set_hd2d_camera(**bad_kwargs, dry_run=True)
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr = client.set_hd2d_camera(
                color_grade={"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18},
                atmosphere={"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48},
                morph_frames=24,
                dry_run=True,
            )
            self.assertTrue(dr["dry_run"])
            self.assertAlmostEqual(float((dr.get("color_grade") or {}).get("vignette_strength", -1.0)), 0.42, places=2)
            self.assertAlmostEqual(float((dr.get("atmosphere") or {}).get("sky_horizon_mix", -1.0)), 0.62, places=2)
            self.assertAlmostEqual(float((client.get_telemetry().get("color_grade") or {}).get("vignette_strength", -1.0)), 0.00, places=2)

            res = client.set_hd2d_camera(
                color_grade={"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18},
                atmosphere={"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48},
                morph_frames=24,
            )
            self.assertTrue(res["accepted"])
            kfs = client.get_replay_fx_keyframes()["keyframes"]
            latest_hd = [k for k in kfs if "hd2d_camera_change" in (k.get("reasons") or [])][-1]
            self.assertAlmostEqual(float(latest_hd["hd2d_vignette_strength"]), 0.42, places=2)
            self.assertAlmostEqual(float(latest_hd["hd2d_color_saturation"]), 1.35, places=2)
            self.assertAlmostEqual(float(latest_hd["hd2d_sky_horizon_mix"]), 0.62, places=2)
            self.assertAlmostEqual(float(latest_hd["hd2d_sun_azimuth_deg"]), 135.0, places=1)

            exp = client.export_fx_scene_json()
            self.assertAlmostEqual(float(((exp.get("hd2d_look_bundle") or {}).get("color_grade") or {}).get("vignette_strength", -1.0)), 0.42, places=2)
            self.assertAlmostEqual(float(((exp.get("hd2d_look_bundle") or {}).get("atmosphere") or {}).get("sky_horizon_mix", -1.0)), 0.62, places=2)
            cand_cg = json.loads(exp["json"])
            cand_cg.pop("color_grade", None)
            cand_cg.setdefault("hd2d_look_bundle", {}).setdefault("color_grade", {})["vignette_strength"] = 0.65
            diff_cg = client.diff_fx_scene(json.dumps(cand_cg))
            self.assertTrue(diff_cg["color_grade_changed"])
            self.assertTrue(diff_cg["look_bundle_changed"])
            cand_at = json.loads(exp["json"])
            cand_at.pop("atmosphere", None)
            cand_at.setdefault("hd2d_look_bundle", {}).setdefault("atmosphere", {})["sky_horizon_mix"] = 0.90
            diff_at = client.diff_fx_scene(json.dumps(cand_at))
            self.assertTrue(diff_at["atmosphere_changed"])
            self.assertTrue(diff_at["look_bundle_changed"])
        finally:
            client.disconnect()
            srv.close()

        sample_camp = {
            "schema": "captain.classic.campaign_self_check.v1",
            "all_checks_passed": True,
            "stage_count": 34,
            "covered_stage_count": 34,
            "localized_en_count": 34,
            "localized_ar_count": 34,
            "localized_ja_count": 34,
            "fixture_provider_loaded": True,
            "fixture_selected_stage_count": 0,
            "campaign_digest": "0x262106d6ec1e8d34",
            "stages": [{"stage": i + 1} for i in range(34)],
        }
        _validate_campaign_self_check_doc(sample_camp, "self_test")
        with self.assertRaises(AssertionError):
            _validate_campaign_self_check_doc({**sample_camp, "covered_stage_count": 33}, "bad_camp")

        sample_all = {
            "schema": "captain.classic.all_self_checks.v1",
            "all_checks_passed": True,
            "unified_digest": "0x831ce4e09d27375d",
            "checks_passed": {"sprite_pack": True, "audio_pack": True, "mod_pack": True, "story": True, "campaign": True},
            "sprite_pack": {"frames_progressed": True, "bgra_rgba_roundtrip_exact": True},
            "audio_pack": {
                "total_cue_count": 26,
                "bgm_cue_count": 10,
                "sfx_cue_count": 16,
                "custom_wav_cue_count": 0,
                "synth_fallback_cue_count": 26,
                "unresolved_cue_count": 0,
                "sample_rate": 44100,
                "peak_pcm_abs": 32767,
                "peak_limit_valid": True,
                "deterministic_pcm_match": True,
                "pcm_digest": "1f88e69ca3d32a2e",
            },
            "mod_pack": {
                "all_checks_passed": True,
                "manifest": {"valid": True},
                "sprite_pack": {"bgra_rgba_roundtrip_exact": True},
                "audio_pack": {
                    "total_cue_count": 26,
                    "bgm_cue_count": 10,
                    "sfx_cue_count": 16,
                    "custom_wav_cue_count": 0,
                    "synth_fallback_cue_count": 26,
                    "unresolved_cue_count": 0,
                    "sample_rate": 44100,
                    "peak_pcm_abs": 32767,
                    "peak_limit_valid": True,
                    "deterministic_pcm_match": True,
                    "pcm_digest": "1f88e69ca3d32a2e",
                },
                "shader_presets": {"builtin_count": 4, "all_builtin_valid": True, "shader_inventory_digest": "0123456789abcdef"},
            },
            "story": {
                "all_checks_passed": True,
                "script_valid": True,
                "stage_count": 34,
                "covered_stage_count": 34,
                "halftime_cutscene_stage_count": 34,
                "scene_count": 68,
                "total_line_count": 204,
                "canonical_expressions": ["determined", "focused", "confident", "shocked"],
                "invalid_expression_count": 0,
                "missing_en_count": 0,
                "missing_ar_count": 0,
                "missing_ja_count": 0,
                "story_digest": "0123456789abcdef",
            },
            "campaign": sample_camp,
        }
        _validate_all_self_checks_doc(sample_all, "self_test")
        with self.assertRaises(AssertionError):
            _validate_all_self_checks_doc({**sample_all, "all_checks_passed": False}, "bad_all")

    def test_sprint12_wave_a_gate53_and_look_bundle_presets_contract(self):
        import test_classic_creator_studio as tcs

        srv_orig = tcs._MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        c_orig = studio.LiveEngineSupervisorClient()
        try:
            c_orig.connect("127.0.0.1", srv_orig.port)
            for lock_kwargs in (
                {"preset": "tsubasa_hd2d_noon"},
                {"look_bundle_name": "tsubasa_hd2d_rain_derby"},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    c_orig.set_hd2d_camera(**lock_kwargs, dry_run=True)
                self.assertEqual(lock_ctx.exception.code, -32001)
        finally:
            c_orig.disconnect()
            srv_orig.close()

        srv = tcs._MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_kwargs in (
                {"preset": "tsubasa_hd2d_unknown"},
                {"preset": "tsubasa_hd2d_noon", "look_bundle_name": "tsubasa_hd2d_rain_derby"},
                {"preset": "hd2d_broadcast", "look_bundle_name": "tsubasa_hd2d_noon"},
                {"look_bundle_name": "tsubasa_hd2d_noon", "weather_sheen": 1.8},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.set_hd2d_camera(**bad_kwargs, dry_run=True)
                self.assertEqual(bad_ctx.exception.code, -32602)

            dr = client.set_hd2d_camera(preset="tsubasa_hd2d_noon", dry_run=True)
            self.assertTrue(dr["dry_run"])
            self.assertEqual(dr["look_bundle_name"], "tsubasa_hd2d_noon")
            self.assertFalse(client.get_telemetry()["hd2d_camera"]["active"])

            r_noon = client.set_hd2d_camera(preset="tsubasa_hd2d_noon")
            self.assertTrue(r_noon["accepted"])
            self.assertEqual(client.get_telemetry()["look_bundle_name"], "tsubasa_hd2d_noon")

            r_night = client.set_hd2d_camera(look_bundle_name="tsubasa_hd2d_night_floodlight")
            self.assertTrue(r_night["accepted"])
            self.assertAlmostEqual(float(client.get_telemetry()["sprite_rim"]["intensity"]), 0.82, places=2)

            r_rain = client.import_fx_scene_json(
                json.dumps({"schema_version": 1, "rules": [], "hd2d_look_bundle": {"preset": "tsubasa_hd2d_rain_derby"}})
            )
            self.assertTrue(r_rain["accepted"])
            self.assertAlmostEqual(float(client.get_telemetry()["atmosphere"]["weather_sheen"]), 0.82, places=2)
            diff_noon = client.diff_fx_scene(
                json.dumps({"schema_version": 1, "rules": [], "hd2d_look_bundle": {"name": "tsubasa_hd2d_noon"}})
            )
            self.assertTrue(diff_noon["look_bundle_changed"])
            self.assertTrue(diff_noon["color_grade_changed"])
            self.assertTrue(diff_noon["atmosphere_changed"])

            r_flat = client.set_hd2d_camera(look_bundle_name="classic_flat")
            self.assertTrue(r_flat["accepted"])
            self.assertFalse(client.get_telemetry()["hd2d_camera"]["active"])
        finally:
            client.disconnect()
            srv.close()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=REPO_ROOT / "build" / "task013-msvc-final",
        help="Build directory containing Classic hosts and foundation tests",
    )
    parser.add_argument(
        "--require-live-hosts",
        action="store_true",
        help="Fail if captain-match-window / captain-classic-sdl lack --supervisory-port",
    )
    parser.add_argument("--self-test", action="store_true", help="Run loopback unit self-test without requiring host binaries")
    parser.add_argument(
        "--probe-wave2-rpc",
        action="store_true",
        help="Require Wave 2 `profiler` telemetry and `reload_mod_pack` JSON-RPC 2.0 support on live hosts",
    )
    args = parser.parse_args(argv)

    if args.self_test:
        suite = unittest.defaultTestLoader.loadTestsFromTestCase(SupervisoryE2ESelfTests)
        res = unittest.TextTestRunner(verbosity=2).run(suite)
        return 0 if res.wasSuccessful() else 1

    summary = run_supervisory_e2e(
        args.build_dir,
        require_live_hosts=args.require_live_hosts,
        probe_wave2_rpc=args.probe_wave2_rpc,
    )
    print(f"PASS: supervisory_e2e_live ({json.dumps(summary)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
