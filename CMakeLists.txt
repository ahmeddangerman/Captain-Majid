cmake_minimum_required(VERSION 3.16)
project(CaptainMajid LANGUAGES CXX)

add_library(captain_core engine/src/action_strength.cpp engine/src/session.cpp
    engine/src/defender_contact.cpp engine/src/shot_power.cpp engine/src/goalkeeper.cpp
    engine/src/energy.cpp engine/src/defense_affordability.cpp engine/src/keeper_state.cpp engine/src/reference_random.cpp
    engine/src/shot_outcome.cpp engine/src/shot_sequence.cpp engine/src/defender_sequence.cpp
    engine/src/defender_outcome.cpp engine/src/ball_recovery.cpp engine/src/field_handoff.cpp
    engine/src/defender_selection.cpp engine/src/field_defender_preparation.cpp
    engine/src/field_player_profile.cpp engine/src/prepared_defender_sequence.cpp engine/src/prepared_field_shot.cpp engine/src/prepared_attack.cpp engine/src/prepared_keeper.cpp engine/src/complete_prepared_shot.cpp engine/src/field_comparison_content.cpp engine/src/field_interruption.cpp engine/src/shot_content.cpp engine/src/shot_scene.cpp)
target_include_directories(captain_core PUBLIC engine/include)
target_sources(captain_core PRIVATE engine/src/shot_approach.cpp engine/src/pass_distance.cpp engine/src/pass_target.cpp)
target_sources(captain_core PRIVATE engine/src/pass_distance_cpu.cpp engine/src/ball_velocity_cpu.cpp engine/src/reference_random_cpu.cpp engine/src/reference_save.cpp)
target_sources(captain_core PRIVATE engine/src/defensive_move_inspection.cpp engine/src/ai_action_candidate.cpp engine/src/area_ai_session.cpp)
target_sources(captain_core PRIVATE engine/src/flight_contact.cpp)
target_sources(captain_core PRIVATE engine/src/player_movement.cpp)
target_sources(captain_core PRIVATE engine/src/movement_profile.cpp engine/src/field_targets.cpp engine/src/field_phase.cpp)
target_sources(captain_core PRIVATE engine/src/field_state_io.cpp)
target_sources(captain_core PRIVATE engine/src/terminal_flight_phase.cpp)
target_sources(captain_core PRIVATE engine/src/match_clock.cpp engine/src/contact_prelude.cpp)
target_sources(captain_core PRIVATE engine/src/phase_session.cpp engine/src/phase_session_io.cpp)
target_sources(captain_core PRIVATE engine/src/area_shot_continuation.cpp engine/src/area_shot_terminal.cpp engine/src/area_shot_pipeline.cpp)
target_sources(captain_core PRIVATE engine/src/general_pass_session.cpp)
target_sources(captain_core PRIVATE engine/src/field_encounter_session.cpp)
target_sources(captain_core PRIVATE engine/src/special_move_content.cpp engine/src/special_move_selection.cpp engine/src/special_move_session.cpp)
target_sources(captain_core PRIVATE engine/src/special_move_phase.cpp)
target_sources(captain_core PRIVATE engine/src/special_shot_story.cpp)
target_sources(captain_core PRIVATE engine/src/home_area_shot_session.cpp)

target_sources(captain_core PRIVATE engine/src/opponent_area_shot_session.cpp)
target_sources(captain_core PRIVATE engine/src/special_flight_session.cpp)
target_sources(captain_core PRIVATE engine/src/boundary_restart_session.cpp engine/src/boundary_restart_content.cpp)
target_sources(captain_core PRIVATE engine/src/restart_execution_provider.cpp)
target_sources(captain_core PRIVATE engine/src/goal_foul_content.cpp engine/src/goal_foul_session.cpp)
target_sources(captain_core PRIVATE engine/src/foul_wall_session.cpp)
target_sources(captain_core PRIVATE engine/src/keeper_outcome_session.cpp)
target_sources(captain_core PRIVATE engine/src/period_session.cpp)
target_sources(captain_core PRIVATE engine/src/period_runtime.cpp)
target_sources(captain_core PRIVATE engine/src/completion_runtime.cpp)
target_sources(captain_core PRIVATE engine/src/classic_campaign_session.cpp)
target_sources(captain_core PRIVATE engine/src/classic_kickoff_session.cpp)
target_sources(captain_core PRIVATE engine/src/experience.cpp)
target_sources(captain_core PRIVATE engine/src/recovery_session.cpp engine/src/keeper_session.cpp engine/src/keeper_save_session.cpp engine/src/goal_session.cpp engine/src/kickoff_selection.cpp engine/src/kickoff_formation.cpp engine/src/kickoff_session.cpp)
target_sources(captain_core PRIVATE engine/src/control_session.cpp)
target_sources(captain_core PRIVATE engine/src/control_input.cpp engine/src/control_travel.cpp)
target_sources(captain_core PRIVATE engine/src/control_tick.cpp)
target_sources(captain_core PRIVATE engine/src/action_menu.cpp engine/src/session_shot.cpp engine/src/staged_shot.cpp engine/src/selected_dispatch.cpp engine/src/capture_clearance.cpp engine/src/clearance_race.cpp engine/src/clearance_handoff.cpp engine/src/restart_route.cpp engine/src/restart_options.cpp engine/src/attack_clock.cpp engine/src/approach_session.cpp engine/src/ball_velocity.cpp engine/src/ball_step.cpp engine/src/ball_flight_session.cpp)
target_compile_features(captain_core PUBLIC cxx_std_17)
set_target_properties(captain_core PROPERTIES CXX_EXTENSIONS OFF)

target_sources(captain_core PRIVATE engine/src/match_runtime.cpp engine/src/runtime_random.cpp engine/src/match_save.cpp engine/src/match_client.cpp
    engine/src/classic_localization.cpp engine/src/chr_tile.cpp engine/src/classic_result.cpp
    engine/src/classic_special_moves.cpp engine/src/classic_roster_setup.cpp engine/src/classic_wait_scheduler.cpp
    engine/src/classic_penalty_session.cpp engine/src/classic_campaign.cpp
    engine/src/classic_agy_tactics.cpp engine/src/classic_agy_password.cpp
    engine/src/classic_agy_match_stats.cpp engine/src/classic_agy_input_map.cpp
    engine/src/classic_agy_match_flow.cpp engine/src/classic_agy_match_clock_view.cpp)
set(CAPTAIN_TASK010_MODULES
    classic_level_progression classic_penalty_order classic_penalty_round
    classic_original_penalty_session
    classic_original_campaign_progression
    classic_progression_content
    classic_original_roster_progression
    classic_lifecycle
    classic_fixture_catalog
    classic_result_routes
    classic_campaign_cleanup
    classic_fixture_content
    classic_match_completion
    classic_fixture_roster
    classic_field_pass_session
    classic_home_pass_target_session
    classic_area_menu_session
    classic_away_area_menu_session
    initial_area_actions
    classic_keeper_event_tail
    classic_keeper_event_recovery
    classic_keeper_control_session
    classic_area_dribble_session
    classic_control_history
    classic_direct_keeper_session
    classic_direct_keeper_content
    classic_direct_keeper_result
    classic_penalty_launch
    classic_agy_audio_mixer classic_agy_event_triggers classic_agy_logic_rules
    classic_agy_mod_roster classic_agy_shader_presets classic_chr_catalog classic_agy_sprite_pack
    classic_agy_story_dialogue classic_agy_net_session classic_agy_difficulty_profiles
    classic_agy_frontend_shell classic_agy_replay_theater classic_agy_save_slots
    classic_agy_coop_participants classic_agy_touch_controls classic_agy_mod_manifest
    classic_agy_script_vm classic_agy_character_assets classic_agy_scene_director classic_agy_widescreen_layout)
foreach(task010_module IN LISTS CAPTAIN_TASK010_MODULES)
    target_sources(captain_core PRIVATE engine/src/${task010_module}.cpp)
    if(MSVC)
        set_property(SOURCE engine/src/${task010_module}.cpp APPEND PROPERTY
            COMPILE_OPTIONS /W4 /WX /permissive- /utf-8)
    endif()
endforeach()
target_sources(captain_core PRIVATE engine/src/classic_field_attack_choice.cpp engine/src/classic_original_password.cpp)
if(MSVC)
    set_property(SOURCE engine/src/classic_field_attack_choice.cpp engine/src/classic_original_password.cpp engine/src/classic_campaign.cpp APPEND PROPERTY
        COMPILE_OPTIONS /W4 /WX /permissive- /utf-8)
endif()

target_sources(captain_core PRIVATE engine/src/practice_match.cpp engine/src/practice_run.cpp engine/src/practice_catalog.cpp
    engine/src/practice_capture.cpp engine/src/practice_playback.cpp engine/src/practice_view.cpp engine/src/practice_peer.cpp
    engine/src/rebirth_scenario.cpp)
target_sources(captain_core PRIVATE
    engine/src/memory_arena.cpp
    engine/src/presentation_ecs.cpp
    engine/src/render_backend_software.cpp
    engine/src/render_backend_opengl33.cpp
    engine/src/supervisory_bridge.cpp
    engine/src/hot_reload_watcher.cpp
    engine/src/sim_presentation_events.cpp
    engine/src/classic_host_foundation_runtime.cpp
    engine/src/classic_chiptune_sequencer.cpp
    engine/src/classic_chiptune_host_bridge.cpp
    engine/src/classic_cinematic_choreography.cpp
    engine/src/classic_choreo_host_bridge.cpp
    engine/src/classic_campaign_story_catalog.cpp
    engine/src/classic_story_flow_bridge.cpp
    engine/src/classic_online_protocol.cpp
    engine/src/classic_online_transport.cpp
    engine/src/classic_online_match_bridge.cpp
    engine/src/classic_host_online_runtime.cpp
    engine/src/classic_host_self_checks.cpp
    engine/src/classic_sp_campaign_flow.cpp
    engine/src/classic_agy_tutorial.cpp
    engine/src/classic_sp_menu_polish.cpp
    engine/src/classic_agy_achievements.cpp
    engine/src/classic_match_weather_cycle.cpp
    engine/src/classic_pc_first_run_config.cpp
    engine/src/classic_match_audio_director.cpp
    engine/src/classic_sprite_animation_timeline.cpp
    engine/src/hd2d_cube_lut.cpp
    engine/src/hd2d_gl_postprocess.cpp
    engine/src/hd2d_toybox_session.cpp)
if(MSVC)
    set_property(SOURCE
        engine/src/memory_arena.cpp
        engine/src/presentation_ecs.cpp
        engine/src/render_backend_software.cpp
        engine/src/render_backend_opengl33.cpp
        engine/src/supervisory_bridge.cpp
        engine/src/hot_reload_watcher.cpp
        engine/src/sim_presentation_events.cpp
        engine/src/classic_host_foundation_runtime.cpp
        engine/src/classic_chiptune_sequencer.cpp
        engine/src/classic_chiptune_host_bridge.cpp
        engine/src/classic_cinematic_choreography.cpp
        engine/src/classic_choreo_host_bridge.cpp
        engine/src/classic_campaign_story_catalog.cpp
        engine/src/classic_story_flow_bridge.cpp
        engine/src/classic_online_protocol.cpp
        engine/src/classic_online_transport.cpp
        engine/src/classic_online_match_bridge.cpp
        engine/src/classic_host_online_runtime.cpp
        engine/src/classic_sp_campaign_flow.cpp
        engine/src/classic_agy_tutorial.cpp
        engine/src/classic_sp_menu_polish.cpp
        engine/src/classic_agy_achievements.cpp
        engine/src/classic_match_weather_cycle.cpp
        engine/src/classic_pc_first_run_config.cpp
        engine/src/classic_match_audio_director.cpp
        engine/src/classic_sprite_animation_timeline.cpp
        engine/src/hd2d_cube_lut.cpp
        engine/src/hd2d_gl_postprocess.cpp
        engine/src/hd2d_toybox_session.cpp
        APPEND PROPERTY COMPILE_OPTIONS /W4 /WX /permissive- /utf-8)
endif()
if(WIN32)
    target_link_libraries(captain_core PUBLIC ws2_32)
endif()
if(MSVC)
    set_property(SOURCE engine/src/practice_view.cpp engine/src/match_window_win32.cpp
        engine/src/classic_localization.cpp engine/src/classic_host_self_checks.cpp
        engine/tests/classic_localization_tests.cpp
        engine/tests/practice_match_tests.cpp APPEND PROPERTY COMPILE_OPTIONS /utf-8)
endif()
# Manual milestone acceptance; deliberately not registered as a passing CTest.
add_executable(match-possession-acceptance EXCLUDE_FROM_ALL engine/tests/match_possession_acceptance.cpp)
target_link_libraries(match-possession-acceptance PRIVATE captain_core)
add_executable(captain-match-lab engine/src/match_lab.cpp)
target_link_libraries(captain-match-lab PRIVATE captain_core)
if(MSVC)
    target_link_options(captain-match-lab PRIVATE /STACK:8388608)
endif()

if(WIN32)
    target_link_libraries(captain-match-lab PRIVATE shell32)
    add_executable(captain-match-window WIN32 engine/src/match_window_win32.cpp
        engine/src/classic_match_playback.cpp engine/src/practice_loopback.cpp)
    target_link_libraries(captain-match-window PRIVATE captain_core user32 gdi32 shell32 ws2_32)
    # Match stepping keeps several large state snapshots on the UI thread.
    if(MSVC)
        target_link_options(captain-match-window PRIVATE /STACK:8388608)
    elseif(MINGW)
        target_link_options(captain-match-window PRIVATE "-Wl,--stack,8388608")
    endif()
endif()

add_executable(captain-prototype engine/src/main.cpp engine/src/research_protocol.cpp)
target_link_libraries(captain-prototype PRIVATE captain_core)

add_executable(captain-shot-lab engine/src/shot_lab.cpp)
target_link_libraries(captain-shot-lab PRIVATE captain_core)

add_executable(captain-field-lab engine/src/field_lab.cpp)
target_link_libraries(captain-field-lab PRIVATE captain_core)

add_executable(captain-phase-session engine/src/phase_session_lab.cpp)
target_link_libraries(captain-phase-session PRIVATE captain_core)
if(MSVC)
    target_link_options(captain-phase-session PRIVATE /STACK:8388608)
elseif(MINGW)
    target_link_options(captain-phase-session PRIVATE "-Wl,--stack,8388608")
endif()

add_executable(captain-online-relay engine/src/online_relay_main.cpp)
target_link_libraries(captain-online-relay PRIVATE captain_core)
if(MSVC)
    target_compile_options(captain-online-relay PRIVATE /W4 /WX /permissive- /utf-8)
    target_link_options(captain-online-relay PRIVATE /STACK:8388608)
elseif(MINGW)
    target_link_options(captain-online-relay PRIVATE "-Wl,--stack,8388608")
endif()

add_executable(captain-hd2d-toybox engine/src/hd2d_toybox_main.cpp)
target_link_libraries(captain-hd2d-toybox PRIVATE captain_core)
if(MSVC)
    target_compile_options(captain-hd2d-toybox PRIVATE /W4 /WX /permissive- /utf-8)
    target_link_options(captain-hd2d-toybox PRIVATE /STACK:8388608)
elseif(MINGW)
    target_link_options(captain-hd2d-toybox PRIVATE "-Wl,--stack,8388608")
endif()

option(CAPTAIN_BUILD_SDL_SCENE "Build optional SDL2 development shot window" OFF)
option(CAPTAIN_BUILD_SDL_CLASSIC "Build the SDL2 Classic development match window" OFF)
option(CAPTAIN_BUILD_SDL_PRACTICE "Build optional SDL2 practice match window" OFF)
option(CAPTAIN_BUILD_REFERENCE_WINDOW "Build the original-game reference window" OFF)
option(CAPTAIN_BUILD_SDL_UNICODE "Enable Arabic and Japanese text in the SDL practice window" OFF)
if(CAPTAIN_BUILD_SDL_UNICODE AND NOT CAPTAIN_BUILD_SDL_PRACTICE)
    message(FATAL_ERROR "CAPTAIN_BUILD_SDL_UNICODE requires CAPTAIN_BUILD_SDL_PRACTICE")
endif()
if((CAPTAIN_BUILD_SDL_SCENE OR CAPTAIN_BUILD_SDL_PRACTICE OR CAPTAIN_BUILD_SDL_CLASSIC OR CAPTAIN_BUILD_REFERENCE_WINDOW) AND NOT TARGET SDL2::SDL2)
    find_package(SDL2 2.0.18 CONFIG REQUIRED)
endif()
if(CAPTAIN_BUILD_REFERENCE_WINDOW)
    add_executable(captain-reference engine/src/reference_window_sdl.cpp)
    target_compile_features(captain-reference PRIVATE cxx_std_17)
    target_include_directories(captain-reference PRIVATE engine/third_party/libretro)
    target_link_libraries(captain-reference PRIVATE captain_core SDL2::SDL2)
endif()
if(CAPTAIN_BUILD_SDL_CLASSIC)
    add_executable(captain-classic-sdl engine/src/classic_window_sdl.cpp engine/src/classic_match_playback.cpp)
    target_link_libraries(captain-classic-sdl PRIVATE captain_core SDL2::SDL2)
    if(MSVC)
        target_compile_options(captain-classic-sdl PRIVATE /utf-8)
        target_link_options(captain-classic-sdl PRIVATE /STACK:8388608)
    elseif(MINGW)
        target_link_options(captain-classic-sdl PRIVATE "-Wl,--stack,8388608")
    endif()
    if(WIN32)
        target_link_libraries(captain-classic-sdl PRIVATE gdi32)
        add_custom_command(TARGET captain-classic-sdl POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:captain-classic-sdl>)
    endif()
endif()
if(CAPTAIN_BUILD_SDL_SCENE)
    add_executable(captain-shot-scene engine/src/shot_scene_view.cpp)
    target_link_libraries(captain-shot-scene PRIVATE captain_core SDL2::SDL2)
endif()
if(CAPTAIN_BUILD_SDL_PRACTICE)
    if(ANDROID)
        add_library(captain-practice-sdl SHARED engine/src/practice_text_android.cpp)
        set_target_properties(captain-practice-sdl PROPERTIES OUTPUT_NAME main)
        set_target_properties(captain_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
    else()
        add_executable(captain-practice-sdl)
        if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            set_target_properties(captain-practice-sdl PROPERTIES MACOSX_BUNDLE TRUE
                MACOSX_BUNDLE_BUNDLE_NAME "Captain Majid Practice"
                MACOSX_BUNDLE_GUI_IDENTIFIER "org.captainmajid.practice")
        endif()
    endif()
    target_sources(captain-practice-sdl PRIVATE engine/src/practice_window_sdl.cpp
        engine/src/practice_text_sdl.cpp engine/src/practice_loopback.cpp)
    target_link_libraries(captain-practice-sdl PRIVATE captain_core SDL2::SDL2)
    if(CAPTAIN_BUILD_SDL_UNICODE)
        target_compile_definitions(captain-practice-sdl PRIVATE CAPTAIN_SDL_UNICODE)
        if(NOT ANDROID)
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(PANGOCAIRO REQUIRED IMPORTED_TARGET pangocairo)
            target_link_libraries(captain-practice-sdl PRIVATE PkgConfig::PANGOCAIRO)
        endif()
    endif()
    if(WIN32)
        target_link_libraries(captain-practice-sdl PRIVATE shell32 ws2_32)
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    foreach(period_test IN ITEMS period_session classic_period_runtime)
        string(REPLACE "_" "-" period_target ${period_test})
        add_executable(${period_target}-tests engine/tests/${period_test}_tests.cpp)
        target_link_libraries(${period_target}-tests PRIVATE captain_core)
        add_test(NAME ${period_test} COMMAND ${period_target}-tests)
        if(MSVC)
            target_link_options(${period_target}-tests PRIVATE /STACK:8388608)
        elseif(MINGW)
            target_link_options(${period_target}-tests PRIVATE -Wl,--stack,8388608)
        endif()
    endforeach()
    foreach(keeper_test IN ITEMS general_keeper keeper_outcome)
        string(REPLACE "_" "-" keeper_target ${keeper_test})
        add_executable(${keeper_target}-session-tests engine/tests/${keeper_test}_session_tests.cpp)
        target_link_libraries(${keeper_target}-session-tests PRIVATE captain_core)
        add_test(NAME ${keeper_test}_session COMMAND ${keeper_target}-session-tests)
        if(MSVC)
            target_link_options(${keeper_target}-session-tests PRIVATE /STACK:8388608)
        elseif(MINGW)
            target_link_options(${keeper_target}-session-tests PRIVATE -Wl,--stack,8388608)
        endif()
    endforeach()
    # ROM-free regressions run in CTest; differential drivers use private data.
    foreach(area_test IN ITEMS continuation terminal)
        add_executable(area-shot-${area_test}-tests engine/tests/area_shot_${area_test}_tests.cpp)
        target_link_libraries(area-shot-${area_test}-tests PRIVATE captain_core)
        add_test(NAME area_shot_${area_test} COMMAND area-shot-${area_test}-tests)
        if(MSVC)
            target_link_options(area-shot-${area_test}-tests PRIVATE /STACK:8388608)
        elseif(MINGW)
            target_link_options(area-shot-${area_test}-tests PRIVATE -Wl,--stack,8388608)
        endif()
    endforeach()
    add_executable(area-shot-continuation-original-driver EXCLUDE_FROM_ALL engine/tests/area_shot_continuation_original_driver.cpp)
    target_link_libraries(area-shot-continuation-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(area-shot-continuation-original-driver PRIVATE /STACK:8388608)
    elseif(MINGW)
        target_link_options(area-shot-continuation-original-driver PRIVATE -Wl,--stack,8388608)
    endif()
    add_executable(keeper-position-provenance-tests engine/tests/keeper_position_provenance_tests.cpp)
    target_link_libraries(keeper-position-provenance-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(keeper-position-provenance-tests PRIVATE /STACK:8388608)
    elseif(MINGW)
        target_link_options(keeper-position-provenance-tests PRIVATE -Wl,--stack,8388608)
    endif()
    add_test(NAME keeper_position_provenance COMMAND keeper-position-provenance-tests)
    add_executable(reference-save-tests engine/tests/reference_save_tests.cpp)
    target_link_libraries(reference-save-tests PRIVATE captain_core)
    add_test(NAME reference_save COMMAND reference-save-tests)
    add_executable(reference-random-cpu-tests engine/tests/reference_random_cpu_tests.cpp)
    target_link_libraries(reference-random-cpu-tests PRIVATE captain_core)
    add_test(NAME reference_random_cpu COMMAND reference-random-cpu-tests)
    if(CAPTAIN_BUILD_REFERENCE_WINDOW)
        add_library(reference-save-fake-core SHARED engine/tests/reference_save_fake_core.cpp)
        target_compile_features(reference-save-fake-core PRIVATE cxx_std_17)
        target_include_directories(reference-save-fake-core PRIVATE engine/third_party/libretro)
        target_link_libraries(reference-save-fake-core PRIVATE SDL2::SDL2)
    endif()
    if(CAPTAIN_BUILD_SDL_PRACTICE)
        add_executable(practice-sdl-input-tests engine/tests/practice_sdl_input_tests.cpp)
        target_include_directories(practice-sdl-input-tests PRIVATE engine/src)
        target_link_libraries(practice-sdl-input-tests PRIVATE captain_core SDL2::SDL2)
        add_test(NAME practice_sdl_input COMMAND practice-sdl-input-tests)
    endif()
    add_executable(match-client-tests engine/tests/match_client_tests.cpp)
    target_link_libraries(match-client-tests PRIVATE captain_core)
    add_executable(classic-recording-tests engine/tests/classic_recording_tests.cpp engine/src/classic_match_playback.cpp)
    target_include_directories(classic-recording-tests PRIVATE engine/src)
    target_link_libraries(classic-recording-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(classic-recording-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME classic_recording COMMAND classic-recording-tests)
    add_test(NAME match_client COMMAND match-client-tests)
    add_executable(practice-match-tests engine/tests/practice_match_tests.cpp)
    target_link_libraries(practice-match-tests PRIVATE captain_core)
    add_test(NAME practice_match COMMAND practice-match-tests)
    add_executable(practice-peer-tests engine/tests/practice_peer_tests.cpp)
    target_link_libraries(practice-peer-tests PRIVATE captain_core)
    add_test(NAME practice_peer COMMAND practice-peer-tests)
    if(WIN32)
        add_executable(practice-win32-input-tests engine/tests/practice_win32_input_tests.cpp)
        target_include_directories(practice-win32-input-tests PRIVATE engine/src)
        target_link_libraries(practice-win32-input-tests PRIVATE captain_core)
        add_test(NAME practice_win32_input COMMAND practice-win32-input-tests)
    endif()
    add_executable(runtime-random-tests engine/tests/runtime_random_tests.cpp)
    target_link_libraries(runtime-random-tests PRIVATE captain_core)
    add_test(NAME runtime_random COMMAND runtime-random-tests)
    add_executable(classic-localization-tests engine/tests/classic_localization_tests.cpp)
    target_link_libraries(classic-localization-tests PRIVATE captain_core)
    add_test(NAME classic_localization COMMAND classic-localization-tests)
    add_executable(chr-tile-tests engine/tests/chr_tile_tests.cpp)
    target_link_libraries(chr-tile-tests PRIVATE captain_core)
    add_test(NAME chr_tile COMMAND chr-tile-tests)
    add_executable(classic-result-tests engine/tests/classic_result_tests.cpp)
    target_link_libraries(classic-result-tests PRIVATE captain_core)
    add_test(NAME classic_result COMMAND classic-result-tests)
    add_executable(classic-special-moves-tests engine/tests/classic_special_moves_tests.cpp)
    target_link_libraries(classic-special-moves-tests PRIVATE captain_core)
    add_test(NAME classic_special_moves COMMAND classic-special-moves-tests)
    foreach(task010_module IN LISTS CAPTAIN_TASK010_MODULES)
        string(REPLACE "_" "-" task010_target ${task010_module})
        add_executable(${task010_target}-tests engine/tests/${task010_module}_tests.cpp)
        target_link_libraries(${task010_target}-tests PRIVATE captain_core)
        if(MSVC)
            target_compile_options(${task010_target}-tests PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
            target_link_options(${task010_target}-tests PRIVATE /STACK:8388608)
        else()
            target_compile_options(${task010_target}-tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${task010_module} COMMAND ${task010_target}-tests)
    endforeach()
    foreach(task010_integration IN ITEMS original_penalty_session_io original_penalty_runtime classic_lifecycle_session_io classic_lifecycle_runtime classic_campaign_session_io classic_completion_runtime classic_period_owner classic_home_area_runtime classic_away_area_runtime classic_keeper_position_runtime classic_keeper_event_runtime classic_scored_restart_runtime retained_area_counter classic_restart_area_handoff classic_keeper_reentry_runtime classic_ball_history_io classic_ball_history_retirement classic_direct_keeper_runtime classic_direct_keeper_outlet classic_all34_stages classic_endurance_stress)
        string(REPLACE "_" "-" task010_target ${task010_integration})
        add_executable(${task010_target}-tests engine/tests/${task010_integration}_tests.cpp)
        target_link_libraries(${task010_target}-tests PRIVATE captain_core)
        if(MSVC)
            target_compile_options(${task010_target}-tests PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
            target_link_options(${task010_target}-tests PRIVATE /STACK:8388608)
        else()
            target_compile_options(${task010_target}-tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${task010_integration} COMMAND ${task010_target}-tests)
    endforeach()
    foreach(foundation_test IN ITEMS memory_arena presentation_ecs render_backend supervisory_bridge hot_reload_watcher sim_presentation_events boss_moment_bindings classic_host_foundation_runtime foundation_benchmark classic_chiptune_sequencer classic_chiptune_host_bridge classic_cinematic_choreography classic_choreo_host_bridge classic_campaign_story_catalog classic_story_flow_bridge classic_online_protocol classic_online_transport classic_online_match_bridge classic_host_audio_chiptune classic_host_online classic_sp_campaign_flow classic_agy_tutorial classic_sp_menu_polish classic_agy_achievements classic_match_weather_cycle classic_pc_first_run_config classic_match_audio_director classic_sprite_animation_timeline classic_host_sp_runtime hd2d_cube_lut hd2d_gl_postprocess hd2d_toybox_session classic_ct2_8scenes)
        string(REPLACE "_" "-" foundation_target ${foundation_test})
        add_executable(${foundation_target}-tests engine/tests/${foundation_test}_tests.cpp)
        target_include_directories(${foundation_target}-tests PRIVATE engine/src)
        target_link_libraries(${foundation_target}-tests PRIVATE captain_core)
        if(MSVC)
            target_compile_options(${foundation_target}-tests PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
            target_link_options(${foundation_target}-tests PRIVATE /STACK:8388608)
        else()
            target_compile_options(${foundation_target}-tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${foundation_test} COMMAND ${foundation_target}-tests WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endforeach()
    add_executable(classic-original-penalty-original-driver EXCLUDE_FROM_ALL
        engine/tests/classic_original_penalty_original_driver.cpp)
    target_link_libraries(classic-original-penalty-original-driver PRIVATE captain_core)
    add_executable(classic-lifecycle-original-driver EXCLUDE_FROM_ALL
        engine/tests/classic_lifecycle_original_driver.cpp)
    target_link_libraries(classic-lifecycle-original-driver PRIVATE captain_core)
    add_executable(classic-fixture-original-driver EXCLUDE_FROM_ALL
        engine/tests/classic_fixture_original_driver.cpp)
    target_link_libraries(classic-fixture-original-driver PRIVATE captain_core)
    if(MSVC)
        target_compile_options(classic-fixture-original-driver PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
        target_link_options(classic-fixture-original-driver PRIVATE /STACK:8388608)
    else()
        target_compile_options(classic-fixture-original-driver PRIVATE -UNDEBUG)
    endif()
    if(MSVC)
        target_compile_options(classic-lifecycle-original-driver PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
        target_link_options(classic-lifecycle-original-driver PRIVATE /STACK:8388608)
    else()
        target_compile_options(classic-lifecycle-original-driver PRIVATE -UNDEBUG)
    endif()
    if(MSVC)
        target_compile_options(classic-original-penalty-original-driver PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
        target_link_options(classic-original-penalty-original-driver PRIVATE /STACK:8388608)
    endif()
    set(CAPTAIN_TEST_SCRATCH_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-scratch" CACHE PATH
        "Scratch directory for synthetic native test files")
    file(MAKE_DIRECTORY "${CAPTAIN_TEST_SCRATCH_DIR}/codex-scratch-task018-saves")
    set_tests_properties(classic_agy_save_slots PROPERTIES WORKING_DIRECTORY
        "${CAPTAIN_TEST_SCRATCH_DIR}/codex-scratch-task018-saves")
    set(CAPTAIN_AGY_PLATFORM_MODULES
        classic_agy_audio_mixer classic_agy_character_assets classic_agy_coop_participants
        classic_agy_difficulty_profiles classic_agy_event_triggers classic_agy_mod_manifest
        classic_agy_frontend_shell classic_agy_logic_rules classic_agy_mod_roster classic_agy_net_session
        classic_agy_replay_theater classic_agy_save_slots classic_agy_scene_director classic_agy_script_vm
        classic_agy_shader_presets classic_agy_story_dialogue classic_agy_touch_controls
        classic_agy_widescreen_layout classic_agy_sprite_pack)
    add_executable(classic-agy-platform-integration-tests engine/tests/classic_agy_platform_integration_tests.cpp)
    foreach(platform_module IN LISTS CAPTAIN_AGY_PLATFORM_MODULES)
        # Direct objects make the complete public-header/link composition a gate;
        # archive extraction alone can hide unused incompatible module objects.
        target_sources(classic-agy-platform-integration-tests PRIVATE engine/src/${platform_module}.cpp)
    endforeach()
    target_link_libraries(classic-agy-platform-integration-tests PRIVATE captain_core)
    target_compile_definitions(classic-agy-platform-integration-tests PRIVATE AGY_PLATFORM_WITH_SPRITES)
    if(MSVC)
        target_compile_options(classic-agy-platform-integration-tests PRIVATE /W4 /WX /permissive- /utf-8 /UNDEBUG)
        target_link_options(classic-agy-platform-integration-tests PRIVATE /STACK:8388608)
    else()
        target_compile_options(classic-agy-platform-integration-tests PRIVATE -UNDEBUG)
    endif()
    file(MAKE_DIRECTORY "${CAPTAIN_TEST_SCRATCH_DIR}/classic-platform")
    foreach(special_suite IN ITEMS content selection session execution phase runtime runtime_edge)
        add_executable(special-move-${special_suite}-tests engine/tests/special_move_${special_suite}_tests.cpp)
        target_link_libraries(special-move-${special_suite}-tests PRIVATE captain_core)
        if(MSVC)
            target_link_options(special-move-${special_suite}-tests PRIVATE /STACK:8388608)
        endif()
        add_test(NAME special_move_${special_suite} COMMAND special-move-${special_suite}-tests)
    endforeach()
    add_executable(special-opponent-runtime-tests engine/tests/special_opponent_runtime_tests.cpp)
    target_link_libraries(special-opponent-runtime-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-opponent-runtime-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME special_opponent_runtime COMMAND special-opponent-runtime-tests)
    add_executable(special-keeper-execution-tests engine/tests/special_keeper_execution_tests.cpp)
    target_link_libraries(special-keeper-execution-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-keeper-execution-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME special_keeper_execution COMMAND special-keeper-execution-tests)
    add_executable(special-keeper-runtime-tests engine/tests/special_keeper_runtime_tests.cpp)
    target_link_libraries(special-keeper-runtime-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-keeper-runtime-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME special_keeper_runtime COMMAND special-keeper-runtime-tests)
    add_executable(special-field-ai-tests engine/tests/special_field_ai_tests.cpp)
    target_link_libraries(special-field-ai-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-field-ai-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME special_field_ai COMMAND special-field-ai-tests)
    add_executable(special-shot-story-tests engine/tests/special_shot_story_tests.cpp)
    target_link_libraries(special-shot-story-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-shot-story-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME special_shot_story COMMAND special-shot-story-tests)
    add_executable(home-area-shot-session-tests engine/tests/home_area_shot_session_tests.cpp)
    target_link_libraries(home-area-shot-session-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(home-area-shot-session-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME home_area_shot_session COMMAND home-area-shot-session-tests)
    add_executable(opponent-area-shot-session-tests engine/tests/opponent_area_shot_session_tests.cpp)
    target_link_libraries(opponent-area-shot-session-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(opponent-area-shot-session-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME opponent_area_shot_session COMMAND opponent-area-shot-session-tests)
    add_executable(opponent-area-shot-original-driver EXCLUDE_FROM_ALL engine/tests/opponent_area_shot_original_driver.cpp)
    target_link_libraries(opponent-area-shot-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(opponent-area-shot-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(special-flight-session-tests engine/tests/special_flight_session_tests.cpp)
    target_link_libraries(special-flight-session-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-flight-session-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME special_flight_session COMMAND special-flight-session-tests)
    add_executable(special-flight-original-driver EXCLUDE_FROM_ALL engine/tests/special_flight_original_driver.cpp)
    target_link_libraries(special-flight-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-flight-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(home-area-shot-original-driver EXCLUDE_FROM_ALL engine/tests/home_area_shot_original_driver.cpp)
    target_link_libraries(home-area-shot-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(home-area-shot-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(special-keeper-original-driver EXCLUDE_FROM_ALL engine/tests/special_keeper_original_driver.cpp)
    target_link_libraries(special-keeper-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-keeper-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(special-moves-original-driver EXCLUDE_FROM_ALL engine/tests/special_moves_original_driver.cpp)
    target_link_libraries(special-moves-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-moves-original-driver PRIVATE /STACK:8388608)
    endif()
    foreach(special_driver IN ITEMS session phase)
        add_executable(special-move-${special_driver}-original-driver EXCLUDE_FROM_ALL engine/tests/special_move_${special_driver}_original_driver.cpp)
        target_link_libraries(special-move-${special_driver}-original-driver PRIVATE captain_core)
        if(MSVC)
            target_link_options(special-move-${special_driver}-original-driver PRIVATE /STACK:8388608)
        endif()
    endforeach()
    add_executable(special-move-execution-original-driver EXCLUDE_FROM_ALL engine/tests/special_move_execution_original_driver.cpp)
    target_link_libraries(special-move-execution-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(special-move-execution-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(classic-roster-setup-tests engine/tests/classic_roster_setup_tests.cpp)
    target_link_libraries(classic-roster-setup-tests PRIVATE captain_core)
    add_test(NAME classic_roster_setup COMMAND classic-roster-setup-tests)
    add_executable(classic-wait-scheduler-tests engine/tests/classic_wait_scheduler_tests.cpp)
    target_link_libraries(classic-wait-scheduler-tests PRIVATE captain_core)
    add_test(NAME classic_wait_scheduler COMMAND classic-wait-scheduler-tests)
    add_executable(classic-opening-original-driver engine/tests/classic_opening_original_driver.cpp)
    target_link_libraries(classic-opening-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(classic-opening-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(area-shot-pipeline-tests engine/tests/area_shot_pipeline_tests.cpp)
    target_link_libraries(area-shot-pipeline-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(area-shot-pipeline-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME area_shot_pipeline COMMAND area-shot-pipeline-tests)
    add_executable(general-pass-session-tests engine/tests/general_pass_session_tests.cpp)
    target_link_libraries(general-pass-session-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(general-pass-session-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME general_pass_session COMMAND general-pass-session-tests)
    add_executable(general-pass-phase-tests engine/tests/general_pass_phase_tests.cpp)
    target_link_libraries(general-pass-phase-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(general-pass-phase-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME general_pass_phase COMMAND general-pass-phase-tests)
    add_executable(general-pass-original-driver engine/tests/general_pass_original_driver.cpp)
    target_link_libraries(general-pass-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(general-pass-original-driver PRIVATE /STACK:8388608)
    endif()
    foreach(field_suite session phase content)
        add_executable(field-encounter-${field_suite}-tests engine/tests/field_encounter_${field_suite}_tests.cpp)
        target_link_libraries(field-encounter-${field_suite}-tests PRIVATE captain_core)
        if(MSVC)
            target_link_options(field-encounter-${field_suite}-tests PRIVATE /STACK:8388608)
        endif()
        add_test(NAME field_encounter_${field_suite} COMMAND field-encounter-${field_suite}-tests)
    endforeach()
    add_executable(field-encounter-original-driver engine/tests/field_encounter_original_driver.cpp)
    target_link_libraries(field-encounter-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(field-encounter-original-driver PRIVATE /STACK:8388608)
    endif()
    foreach(restart_suite IN ITEMS session phase content continuation legacy)
        add_executable(boundary-restart-${restart_suite}-tests engine/tests/boundary_restart_${restart_suite}_tests.cpp)
        target_link_libraries(boundary-restart-${restart_suite}-tests PRIVATE captain_core)
        if(MSVC)
            target_link_options(boundary-restart-${restart_suite}-tests PRIVATE /STACK:8388608)
        endif()
        add_test(NAME boundary_restart_${restart_suite} COMMAND boundary-restart-${restart_suite}-tests)
    endforeach()
    add_executable(boundary-restart-original-driver engine/tests/boundary_restart_original_driver.cpp)
    target_link_libraries(boundary-restart-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(boundary-restart-original-driver PRIVATE /STACK:8388608)
    endif()
    add_executable(restart-execution-provider-tests engine/tests/restart_execution_provider_tests.cpp)
    target_link_libraries(restart-execution-provider-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(restart-execution-provider-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME restart_execution_provider COMMAND restart-execution-provider-tests)
    add_executable(general-flight-contact-tests engine/tests/general_flight_contact_tests.cpp)
    target_link_libraries(general-flight-contact-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(general-flight-contact-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME general_flight_contact COMMAND general-flight-contact-tests)
    add_executable(foul-wall-session-tests engine/tests/foul_wall_session_tests.cpp)
    target_link_libraries(foul-wall-session-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(foul-wall-session-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME foul_wall_session COMMAND foul-wall-session-tests)
    add_executable(boundary-foul-wall-content-tests engine/tests/boundary_foul_wall_content_tests.cpp)
    target_link_libraries(boundary-foul-wall-content-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(boundary-foul-wall-content-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME boundary_foul_wall_content COMMAND boundary-foul-wall-content-tests)
    foreach(goal_foul_suite IN ITEMS content session)
        add_executable(goal-foul-${goal_foul_suite}-tests engine/tests/goal_foul_${goal_foul_suite}_tests.cpp)
        target_link_libraries(goal-foul-${goal_foul_suite}-tests PRIVATE captain_core)
        if(MSVC)
            target_link_options(goal-foul-${goal_foul_suite}-tests PRIVATE /STACK:8388608)
        endif()
        add_test(NAME goal_foul_${goal_foul_suite} COMMAND goal-foul-${goal_foul_suite}-tests)
    endforeach()
    add_executable(goal-foul-original-driver EXCLUDE_FROM_ALL engine/tests/goal_foul_original_driver.cpp)
    target_link_libraries(goal-foul-original-driver PRIVATE captain_core)
    if(MSVC)
        target_link_options(goal-foul-original-driver PRIVATE /STACK:8388608)
    endif()
    # Verified parallel modules listed in docs/AGY_READY_MODULES.md.
    foreach(classic_module penalty_session campaign agy_tactics agy_password
            agy_match_stats agy_input_map agy_match_flow agy_match_clock_view)
        string(REPLACE "_" "-" classic_target "classic-${classic_module}-tests")
        add_executable(${classic_target} engine/tests/classic_${classic_module}_tests.cpp)
        target_link_libraries(${classic_target} PRIVATE captain_core)
        if(MSVC)
            target_compile_options(${classic_target} PRIVATE /utf-8)
            target_link_options(${classic_target} PRIVATE /STACK:8388608)
        endif()
        add_test(NAME classic_${classic_module} COMMAND ${classic_target})
    endforeach()
    add_executable(classic-original-password-tests engine/tests/classic_original_password_tests.cpp)
    target_link_libraries(classic-original-password-tests PRIVATE captain_core)
    if(MSVC)
        target_compile_options(classic-original-password-tests PRIVATE /W4 /WX /permissive- /utf-8)
        target_link_options(classic-original-password-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME classic_original_password COMMAND classic-original-password-tests)
    add_executable(match-runtime-tests engine/tests/match_runtime_tests.cpp)
    target_link_libraries(match-runtime-tests PRIVATE captain_core)
    # The private integration replay chains many large value snapshots.
    if(WIN32)
        if(MSVC)
            target_link_options(match-runtime-tests PRIVATE /STACK:8388608)
        else()
            target_link_options(match-runtime-tests PRIVATE "-Wl,--stack,8388608")
        endif()
    endif()
    add_test(NAME match_runtime COMMAND match-runtime-tests)
    add_executable(pass-target-tests engine/tests/pass_target_tests.cpp)
    target_link_libraries(pass-target-tests PRIVATE captain_core)
    add_test(NAME pass_target COMMAND pass-target-tests)
    add_executable(pass-distance-tests engine/tests/pass_distance_tests.cpp)
    target_link_libraries(pass-distance-tests PRIVATE captain_core)
    add_test(NAME pass_distance COMMAND pass-distance-tests)
    add_executable(pass-distance-cpu-tests engine/tests/pass_distance_cpu_tests.cpp)
    target_link_libraries(pass-distance-cpu-tests PRIVATE captain_core)
    add_test(NAME pass_distance_cpu COMMAND pass-distance-cpu-tests)
    add_executable(ai-action-candidate-tests engine/tests/ai_action_candidate_tests.cpp)
    target_link_libraries(ai-action-candidate-tests PRIVATE captain_core)
    add_test(NAME ai_action_candidate COMMAND ai-action-candidate-tests)
    add_executable(defensive-move-inspection-tests engine/tests/defensive_move_inspection_tests.cpp)
    target_link_libraries(defensive-move-inspection-tests PRIVATE captain_core)
    add_test(NAME defensive_move_inspection COMMAND defensive-move-inspection-tests)
    add_executable(defense-affordability-tests engine/tests/defense_affordability_tests.cpp)
    target_link_libraries(defense-affordability-tests PRIVATE captain_core)
    add_test(NAME defense_affordability COMMAND defense-affordability-tests)
    add_executable(kickoff-session-tests engine/tests/kickoff_session_tests.cpp)
    target_link_libraries(kickoff-session-tests PRIVATE captain_core)
    if(MSVC)
        target_link_options(kickoff-session-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME kickoff_session COMMAND kickoff-session-tests)
    add_executable(kickoff-formation-tests engine/tests/kickoff_formation_tests.cpp)
    target_link_libraries(kickoff-formation-tests PRIVATE captain_core)
    add_test(NAME kickoff_formation COMMAND kickoff-formation-tests)
    add_executable(control-travel-tests engine/tests/control_travel_tests.cpp)
    target_link_libraries(control-travel-tests PRIVATE captain_core)
    add_test(NAME control_travel COMMAND control-travel-tests)
    add_executable(observed-world-round-tests engine/tests/observed_world_round_tests.cpp)
    target_link_libraries(observed-world-round-tests PRIVATE captain_core)
    add_test(NAME observed_world_round COMMAND observed-world-round-tests)
    add_executable(kickoff-selection-tests engine/tests/kickoff_selection_tests.cpp)
    target_link_libraries(kickoff-selection-tests PRIVATE captain_core)
    add_test(NAME kickoff_selection COMMAND kickoff-selection-tests)
    add_executable(goal-session-tests engine/tests/goal_session_tests.cpp)
    target_link_libraries(goal-session-tests PRIVATE captain_core)
    add_test(NAME goal_session COMMAND goal-session-tests)
    add_executable(keeper-save-session-tests engine/tests/keeper_save_session_tests.cpp)
    target_link_libraries(keeper-save-session-tests PRIVATE captain_core)
    add_test(NAME keeper_save_session COMMAND keeper-save-session-tests)
    add_executable(keeper-session-tests engine/tests/keeper_session_tests.cpp)
    target_link_libraries(keeper-session-tests PRIVATE captain_core)
    add_test(NAME keeper_session COMMAND keeper-session-tests)
    add_executable(loose-arrival-tests engine/tests/loose_arrival_tests.cpp)
    target_link_libraries(loose-arrival-tests PRIVATE captain_core)
    add_test(NAME loose_arrival COMMAND loose-arrival-tests)
    add_executable(ball-flight-session-tests engine/tests/ball_flight_session_tests.cpp)
    target_link_libraries(ball-flight-session-tests PRIVATE captain_core)
    add_test(NAME ball_flight_session COMMAND ball-flight-session-tests)
    add_executable(ball-step-tests engine/tests/ball_step_tests.cpp)
    target_link_libraries(ball-step-tests PRIVATE captain_core)
    add_test(NAME ball_step COMMAND ball-step-tests)
    add_executable(ball-velocity-tests engine/tests/ball_velocity_tests.cpp)
    target_link_libraries(ball-velocity-tests PRIVATE captain_core)
    add_test(NAME ball_velocity COMMAND ball-velocity-tests)
    add_executable(ball-velocity-cpu-tests engine/tests/ball_velocity_cpu_tests.cpp)
    target_link_libraries(ball-velocity-cpu-tests PRIVATE captain_core)
    add_test(NAME ball_velocity_cpu COMMAND ball-velocity-cpu-tests)
    add_executable(approach-session-tests engine/tests/approach_session_tests.cpp)
    target_link_libraries(approach-session-tests PRIVATE captain_core)
    add_test(NAME approach_session COMMAND approach-session-tests)
    add_executable(attack-clock-tests engine/tests/attack_clock_tests.cpp)
    target_link_libraries(attack-clock-tests PRIVATE captain_core)
    add_test(NAME attack_clock COMMAND attack-clock-tests)
    add_executable(restart-options-tests engine/tests/restart_options_tests.cpp)
    target_link_libraries(restart-options-tests PRIVATE captain_core)
    add_test(NAME restart_options COMMAND restart-options-tests)
    add_executable(restart-route-tests engine/tests/restart_route_tests.cpp)
    target_link_libraries(restart-route-tests PRIVATE captain_core)
    add_test(NAME restart_route COMMAND restart-route-tests)
    add_executable(clearance-handoff-tests engine/tests/clearance_handoff_tests.cpp)
    target_link_libraries(clearance-handoff-tests PRIVATE captain_core)
    add_test(NAME clearance_handoff COMMAND clearance-handoff-tests)
    add_executable(clearance-race-tests engine/tests/clearance_race_tests.cpp)
    target_link_libraries(clearance-race-tests PRIVATE captain_core)
    add_test(NAME clearance_race COMMAND clearance-race-tests)
    add_executable(capture-clearance-tests engine/tests/capture_clearance_tests.cpp)
    target_link_libraries(capture-clearance-tests PRIVATE captain_core)
    add_test(NAME capture_clearance COMMAND capture-clearance-tests)
    add_executable(selected-recovery-tests engine/tests/selected_recovery_tests.cpp)
    target_link_libraries(selected-recovery-tests PRIVATE captain_core)
    add_test(NAME selected_recovery COMMAND selected-recovery-tests)
    add_executable(selected-dispatch-tests engine/tests/selected_dispatch_tests.cpp)
    target_link_libraries(selected-dispatch-tests PRIVATE captain_core)
    add_test(NAME selected_dispatch COMMAND selected-dispatch-tests)
    add_executable(staged-shot-tests engine/tests/staged_shot_tests.cpp)
    target_link_libraries(staged-shot-tests PRIVATE captain_core)
    add_test(NAME staged_shot COMMAND staged-shot-tests)
    add_executable(session-shot-tests engine/tests/session_shot_tests.cpp)
    target_link_libraries(session-shot-tests PRIVATE captain_core)
    add_test(NAME session_shot COMMAND session-shot-tests)
    add_executable(core-tests engine/tests/core_tests.cpp)
    target_link_libraries(core-tests PRIVATE captain_core)
    add_test(NAME core COMMAND core-tests)
    add_executable(defender-tests engine/tests/defender_tests.cpp)
    target_link_libraries(defender-tests PRIVATE captain_core)
    add_test(NAME defender COMMAND defender-tests)
    add_executable(shot-tests engine/tests/shot_tests.cpp)
    target_link_libraries(shot-tests PRIVATE captain_core)
    add_test(NAME shot COMMAND shot-tests)
    add_executable(shot-content-tests engine/tests/shot_content_tests.cpp)
    target_link_libraries(shot-content-tests PRIVATE captain_core)
    if(MSVC)
        target_compile_options(shot-content-tests PRIVATE /W4 /WX /permissive- /utf-8)
        target_link_options(shot-content-tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME shot_content COMMAND shot-content-tests)
    foreach(case IN ITEMS energy keeper_state random)
        add_executable(${case}-tests engine/tests/${case}_tests.cpp)
        target_link_libraries(${case}-tests PRIVATE captain_core)
        add_test(NAME ${case} COMMAND ${case}-tests)
    endforeach()
    add_executable(shot-sequence-tests engine/tests/shot_sequence_tests.cpp)
    target_link_libraries(shot-sequence-tests PRIVATE captain_core)
    add_test(NAME shot_sequence COMMAND shot-sequence-tests)
    add_executable(defender-sequence-tests engine/tests/defender_sequence_tests.cpp)
    target_link_libraries(defender-sequence-tests PRIVATE captain_core)
    add_test(NAME defender_sequence COMMAND defender-sequence-tests)
    add_executable(defender-outcome-tests engine/tests/defender_outcome_tests.cpp)
    target_link_libraries(defender-outcome-tests PRIVATE captain_core)
    add_test(NAME defender_outcome COMMAND defender-outcome-tests)
    add_executable(ball-recovery-tests engine/tests/ball_recovery_tests.cpp)
    target_link_libraries(ball-recovery-tests PRIVATE captain_core)
    add_test(NAME ball_recovery COMMAND ball-recovery-tests)
    add_executable(field-handoff-tests engine/tests/field_handoff_tests.cpp)
    target_link_libraries(field-handoff-tests PRIVATE captain_core)
    add_test(NAME field_handoff COMMAND field-handoff-tests)
    add_executable(defender-selection-tests engine/tests/defender_selection_tests.cpp)
    target_link_libraries(defender-selection-tests PRIVATE captain_core)
    add_test(NAME defender_selection COMMAND defender-selection-tests)
    add_executable(field-defender-preparation-tests engine/tests/field_defender_preparation_tests.cpp)
    target_link_libraries(field-defender-preparation-tests PRIVATE captain_core)
    add_test(NAME field_defender_preparation COMMAND field-defender-preparation-tests)
    add_executable(field-player-profile-tests engine/tests/field_player_profile_tests.cpp)
    target_link_libraries(field-player-profile-tests PRIVATE captain_core)
    add_test(NAME field_player_profile COMMAND field-player-profile-tests)
    add_executable(prepared-defender-sequence-tests engine/tests/prepared_defender_sequence_tests.cpp)
    target_link_libraries(prepared-defender-sequence-tests PRIVATE captain_core)
    add_test(NAME prepared_defender_sequence COMMAND prepared-defender-sequence-tests)
    add_executable(prepared-field-shot-tests engine/tests/prepared_field_shot_tests.cpp)
    target_link_libraries(prepared-field-shot-tests PRIVATE captain_core)
    add_test(NAME prepared_field_shot COMMAND prepared-field-shot-tests)
    add_executable(prepared-attack-tests engine/tests/prepared_attack_tests.cpp)
    target_link_libraries(prepared-attack-tests PRIVATE captain_core)
    add_test(NAME prepared_attack COMMAND prepared-attack-tests)
    add_executable(prepared-keeper-tests engine/tests/prepared_keeper_tests.cpp)
    target_link_libraries(prepared-keeper-tests PRIVATE captain_core)
    add_test(NAME prepared_keeper COMMAND prepared-keeper-tests)
    add_executable(complete-prepared-shot-tests engine/tests/complete_prepared_shot_tests.cpp)
    target_link_libraries(complete-prepared-shot-tests PRIVATE captain_core)
    add_test(NAME complete_prepared_shot COMMAND complete-prepared-shot-tests)
    add_executable(field-comparison-content-tests engine/tests/field_comparison_content_tests.cpp)
    target_link_libraries(field-comparison-content-tests PRIVATE captain_core)
    add_test(NAME field_comparison_content COMMAND field-comparison-content-tests)
    add_executable(field-interruption-tests engine/tests/field_interruption_tests.cpp)
    target_link_libraries(field-interruption-tests PRIVATE captain_core)
    add_test(NAME field_interruption COMMAND field-interruption-tests)
    add_executable(contact-prelude-tests engine/tests/contact_prelude_tests.cpp)
    target_link_libraries(contact-prelude-tests PRIVATE captain_core)
    if(MSVC)
        target_compile_options(contact-prelude-tests PRIVATE /W4 /WX /permissive- /utf-8)
    endif()
    add_test(NAME contact_prelude COMMAND contact-prelude-tests)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    if(Python3_Interpreter_FOUND)
        add_test(NAME classic_agy_platform_integration COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/run_classic_platform_integration.py
            --exe $<TARGET_FILE:classic-agy-platform-integration-tests>
            --scratch-base ${CAPTAIN_TEST_SCRATCH_DIR}/classic-platform
            --timeout 240)
        if(TEST classic_agy_platform_integration)
            set_tests_properties(classic_agy_platform_integration PROPERTIES TIMEOUT 300)
        endif()
        add_test(NAME special_move_export COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/special_move_export_tests.py)
        add_test(NAME classic_progression_export COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_export_classic_progression.py)
        add_test(NAME classic_fixture_catalog_export COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_export_classic_fixture_catalog.py)
        add_test(NAME initial_area_actions_export COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_export_initial_area_actions.py)
        add_test(NAME direct_keeper_flow_export COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_export_direct_keeper_flow.py)
        add_test(NAME classic_original_password_export COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_export_classic_original_password.py)
        add_test(NAME saved_classic_period_verifier COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_saved_classic_period_original.py --self-test)
        add_test(NAME classic_fixture_views_verifier COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_classic_fixture_views_original.py --self-test)
        if(CAPTAIN_BUILD_REFERENCE_WINDOW)
            add_test(NAME reference_save_host COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_reference_save.py
                --exe $<TARGET_FILE:captain-reference> --core $<TARGET_FILE:reference-save-fake-core>
                --sdl-dir $<TARGET_FILE_DIR:SDL2::SDL2>)
            add_test(NAME reference_smoke_audio COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_reference_smoke_audio.py
                --exe $<TARGET_FILE:captain-reference> --core $<TARGET_FILE:reference-save-fake-core>
                --sdl-dir $<TARGET_FILE_DIR:SDL2::SDL2>)
        endif()
        if(WIN32)
            add_test(NAME practice_window_win32 COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_practice_window.py
                $<TARGET_FILE:captain-match-window> --practice)
            add_test(NAME native_window_checkpoint COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_match_window_checkpoint.py
                $<TARGET_FILE:captain-match-window> $<TARGET_FILE:captain-match-lab>
                $<TARGET_FILE:match-runtime-tests>)
        endif()
        if(CAPTAIN_BUILD_SDL_PRACTICE)
            add_test(NAME practice_window_sdl COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_practice_window.py
                $<TARGET_FILE:captain-practice-sdl>)
            if(CAPTAIN_BUILD_SDL_UNICODE)
                set_tests_properties(practice_window_sdl PROPERTIES ENVIRONMENT "CAPTAIN_TEST_SDL_UNICODE=1")
            endif()
        endif()
        if(CAPTAIN_BUILD_SDL_CLASSIC)
            add_executable(classic-sdl-presentation-tests engine/tests/classic_sdl_presentation_tests.cpp engine/src/classic_match_playback.cpp)
            target_link_libraries(classic-sdl-presentation-tests PRIVATE captain_core SDL2::SDL2)
            if(WIN32)
                target_link_libraries(classic-sdl-presentation-tests PRIVATE gdi32)
            endif()
            if(MSVC)
                target_compile_options(classic-sdl-presentation-tests PRIVATE /utf-8)
                target_link_options(classic-sdl-presentation-tests PRIVATE /STACK:8388608)
            elseif(MINGW)
                target_link_options(classic-sdl-presentation-tests PRIVATE "-Wl,--stack,8388608")
            endif()
            add_test(NAME classic_window_sdl_checkpoint COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_classic_sdl.py
                $<TARGET_FILE:captain-classic-sdl> $<TARGET_FILE:captain-match-lab>
                $<TARGET_FILE:match-runtime-tests> $<TARGET_FILE:classic-sdl-presentation-tests>)
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
                find_program(CAPTAIN_XVFB_RUN xvfb-run)
                find_program(CAPTAIN_XAUTH xauth)
                find_program(CAPTAIN_XDOTOOL xdotool)
                if(CAPTAIN_XVFB_RUN AND CAPTAIN_XAUTH AND CAPTAIN_XDOTOOL)
                    add_test(NAME classic_window_sdl_controls COMMAND ${CMAKE_COMMAND} -E env
                        SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software
                        ${CAPTAIN_XVFB_RUN} -a -s "-screen 0 800x600x24"
                        ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_classic_sdl_controls.py
                        $<TARGET_FILE:captain-classic-sdl> $<TARGET_FILE:captain-match-lab>
                        $<TARGET_FILE:match-runtime-tests> ${CAPTAIN_XDOTOOL})
                endif()
            endif()
        endif()
        add_test(NAME practice_replay_cli COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_practice_replay_cli.py
            $<TARGET_FILE:captain-match-lab>)
        add_test(NAME cli COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_cli.py
            --binary $<TARGET_FILE:captain-prototype>)
        add_test(NAME shot_cli COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_shot_cli.py
            --binary $<TARGET_FILE:captain-prototype>)
        add_test(NAME state_cli COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_state_cli.py
            --binary $<TARGET_FILE:captain-prototype>)
        add_test(NAME preparation_cli COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_preparation_cli.py
            --binary $<TARGET_FILE:captain-prototype>)
        add_test(NAME reference_cartridge COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_reference_cartridge.py)
        add_test(NAME reference_replay_capture COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_reference_replay_capture.py)
        add_test(NAME player7_pass_replay_checks COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_verify_player7_pass_end_to_end.py)
        add_test(NAME kickoff_formation_capture_checks COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_compare_kickoff_formation_capture.py
            $<TARGET_FILE:kickoff-formation-tests>)
        add_test(NAME observed_world_replay_checks COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_verify_observed_world_round.py)
        add_test(NAME pass_distance_export_checks COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_export_pass_distance.py)
        add_test(NAME pass_distance_oracle_checks COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_pass_distance_oracle.py)
        add_test(NAME pass_target_oracle_checks COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_pass_target_oracle.py)
        add_test(NAME replica_loopback COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_replica_sync.py
            --binary $<TARGET_FILE:captain-prototype>)
        add_test(NAME practice_replica_loopback COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_practice_replica_sync.py
            --binary $<TARGET_FILE:captain-match-lab>)
        add_test(NAME adapter_failures COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests/check_adapter.py
            --binary $<TARGET_FILE:captain-prototype>)
        set_tests_properties(cli shot_cli state_cli preparation_cli replica_loopback practice_replica_loopback adapter_failures practice_replay_cli PROPERTIES TIMEOUT 45)
    endif()
endif()
