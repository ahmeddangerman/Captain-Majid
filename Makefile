.DEFAULT_GOAL := all
CXX ?= c++
CPPFLAGS += -Iengine/include
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CORE_SOURCES = engine/src/action_strength.cpp engine/src/session.cpp engine/src/defender_contact.cpp engine/src/shot_power.cpp engine/src/goalkeeper.cpp
CORE_SOURCES += engine/src/energy.cpp engine/src/keeper_state.cpp engine/src/reference_random.cpp
CORE_SOURCES += engine/src/defense_affordability.cpp
CORE_SOURCES += engine/src/defensive_move_inspection.cpp engine/src/ai_action_candidate.cpp engine/src/area_ai_session.cpp
CORE_SOURCES += engine/src/shot_outcome.cpp engine/src/shot_sequence.cpp engine/src/defender_sequence.cpp engine/src/defender_outcome.cpp
CORE_SOURCES += engine/src/ball_recovery.cpp engine/src/field_handoff.cpp
CORE_SOURCES += engine/src/defender_selection.cpp
CORE_SOURCES += engine/src/field_defender_preparation.cpp engine/src/field_player_profile.cpp engine/src/prepared_defender_sequence.cpp engine/src/prepared_field_shot.cpp engine/src/prepared_attack.cpp engine/src/prepared_keeper.cpp engine/src/complete_prepared_shot.cpp engine/src/field_comparison_content.cpp engine/src/field_interruption.cpp
CORE_SOURCES += engine/src/special_move_content.cpp engine/src/special_move_selection.cpp engine/src/special_move_session.cpp
CORE_SOURCES += engine/src/special_move_phase.cpp
CORE_SOURCES += engine/src/special_shot_story.cpp
CORE_SOURCES += engine/src/home_area_shot_session.cpp
CORE_SOURCES += engine/src/opponent_area_shot_session.cpp
CORE_SOURCES += engine/src/special_flight_session.cpp
RESEARCH = engine/src/research_protocol.cpp
CORE_SOURCES += engine/src/shot_content.cpp
CORE_SOURCES += engine/src/shot_scene.cpp
CORE_SOURCES += engine/src/shot_approach.cpp engine/src/pass_distance.cpp engine/src/pass_target.cpp
CORE_SOURCES += engine/src/pass_distance_cpu.cpp engine/src/ball_velocity_cpu.cpp engine/src/reference_random_cpu.cpp engine/src/reference_save.cpp
CORE_SOURCES += engine/src/flight_contact.cpp
CORE_SOURCES += engine/src/player_movement.cpp
CORE_SOURCES += engine/src/movement_profile.cpp engine/src/field_targets.cpp engine/src/field_phase.cpp
CORE_SOURCES += engine/src/field_state_io.cpp
CORE_SOURCES += engine/src/terminal_flight_phase.cpp
CORE_SOURCES += engine/src/match_clock.cpp engine/src/contact_prelude.cpp
CORE_SOURCES += engine/src/phase_session.cpp engine/src/phase_session_io.cpp
CORE_SOURCES += engine/src/area_shot_continuation.cpp engine/src/area_shot_terminal.cpp
CORE_SOURCES += engine/src/keeper_outcome_session.cpp
CORE_SOURCES += engine/src/period_session.cpp
CORE_SOURCES += engine/src/period_runtime.cpp
CORE_SOURCES += engine/src/completion_runtime.cpp
CORE_SOURCES += engine/src/classic_campaign_session.cpp
CORE_SOURCES += engine/src/classic_kickoff_session.cpp
CORE_SOURCES += engine/src/experience.cpp
CORE_SOURCES += engine/src/recovery_session.cpp engine/src/keeper_session.cpp engine/src/keeper_save_session.cpp engine/src/goal_session.cpp engine/src/kickoff_selection.cpp engine/src/kickoff_formation.cpp engine/src/kickoff_session.cpp
CORE_SOURCES += engine/src/control_travel.cpp
CORE_SOURCES += engine/src/control_session.cpp
CORE_SOURCES += engine/src/control_input.cpp
CORE_SOURCES += engine/src/control_tick.cpp
CORE_SOURCES += engine/src/action_menu.cpp engine/src/session_shot.cpp engine/src/staged_shot.cpp engine/src/selected_dispatch.cpp engine/src/capture_clearance.cpp engine/src/clearance_race.cpp engine/src/clearance_handoff.cpp engine/src/restart_route.cpp engine/src/restart_options.cpp engine/src/attack_clock.cpp engine/src/approach_session.cpp engine/src/ball_velocity.cpp engine/src/ball_step.cpp engine/src/ball_flight_session.cpp
CORE_SOURCES += engine/src/match_runtime.cpp engine/src/runtime_random.cpp engine/src/match_save.cpp engine/src/match_client.cpp engine/src/classic_localization.cpp engine/src/chr_tile.cpp engine/src/classic_result.cpp engine/src/classic_special_moves.cpp engine/src/classic_roster_setup.cpp engine/src/classic_wait_scheduler.cpp
CORE_SOURCES += engine/src/classic_penalty_session.cpp engine/src/classic_campaign.cpp engine/src/classic_agy_tactics.cpp engine/src/classic_agy_password.cpp engine/src/classic_original_password.cpp
CORE_SOURCES += engine/src/classic_agy_match_stats.cpp engine/src/classic_agy_input_map.cpp engine/src/classic_agy_match_flow.cpp
CORE_SOURCES += engine/src/classic_agy_match_clock_view.cpp engine/src/field_encounter_session.cpp
CLASSIC_TASK010_MODULES = classic_level_progression classic_penalty_order classic_penalty_round classic_original_penalty_session classic_original_campaign_progression classic_progression_content classic_original_roster_progression classic_lifecycle classic_fixture_catalog classic_result_routes classic_campaign_cleanup classic_fixture_content classic_match_completion classic_fixture_roster classic_field_pass_session classic_home_pass_target_session classic_area_menu_session classic_away_area_menu_session initial_area_actions classic_keeper_event_tail classic_keeper_event_recovery classic_keeper_control_session classic_area_dribble_session classic_control_history classic_direct_keeper_session classic_direct_keeper_content classic_direct_keeper_result classic_penalty_launch \
	classic_agy_audio_mixer classic_agy_event_triggers classic_agy_logic_rules \
	classic_agy_mod_roster classic_agy_shader_presets classic_chr_catalog classic_agy_sprite_pack \
	classic_agy_story_dialogue classic_agy_net_session classic_agy_difficulty_profiles \
	classic_agy_frontend_shell classic_agy_replay_theater classic_agy_save_slots \
	classic_agy_coop_participants classic_agy_touch_controls classic_agy_mod_manifest \
	classic_agy_script_vm classic_agy_character_assets classic_agy_scene_director classic_agy_widescreen_layout
CORE_SOURCES += $(addprefix engine/src/,$(addsuffix .cpp,$(CLASSIC_TASK010_MODULES)))
CORE_SOURCES += engine/src/classic_field_attack_choice.cpp
CLASSIC_TASK010_TESTS = $(foreach task010_module,$(CLASSIC_TASK010_MODULES),build/$(subst _,-,$(task010_module))-tests)
CLASSIC_TASK010_INTEGRATION_TESTS = original_penalty_session_io original_penalty_runtime classic_lifecycle_session_io classic_lifecycle_runtime classic_campaign_session_io classic_completion_runtime classic_period_owner classic_home_area_runtime classic_away_area_runtime classic_keeper_position_runtime classic_keeper_event_runtime classic_scored_restart_runtime retained_area_counter classic_restart_area_handoff classic_keeper_reentry_runtime classic_ball_history_io classic_ball_history_retirement classic_direct_keeper_runtime classic_direct_keeper_outlet classic_all34_stages classic_endurance_stress memory_arena presentation_ecs render_backend supervisory_bridge hot_reload_watcher sim_presentation_events boss_moment_bindings classic_host_foundation_runtime foundation_benchmark classic_chiptune_sequencer classic_chiptune_host_bridge classic_cinematic_choreography classic_choreo_host_bridge classic_campaign_story_catalog classic_story_flow_bridge classic_online_protocol classic_online_transport classic_online_match_bridge classic_host_audio_chiptune classic_host_online classic_sp_campaign_flow classic_agy_tutorial classic_sp_menu_polish classic_agy_achievements classic_match_weather_cycle classic_pc_first_run_config classic_match_audio_director classic_sprite_animation_timeline classic_host_sp_runtime hd2d_cube_lut hd2d_gl_postprocess hd2d_toybox_session classic_ct2_8scenes
CLASSIC_TASK010_TESTS += $(foreach task010_integration,$(CLASSIC_TASK010_INTEGRATION_TESTS),build/$(subst _,-,$(task010_integration))-tests)
CLASSIC_AGY_PLATFORM_MODULES = classic_agy_audio_mixer classic_agy_character_assets classic_agy_coop_participants \
	classic_agy_difficulty_profiles classic_agy_event_triggers classic_agy_mod_manifest classic_agy_frontend_shell \
	classic_agy_logic_rules classic_agy_mod_roster classic_agy_net_session classic_agy_replay_theater classic_agy_save_slots \
	classic_agy_scene_director classic_agy_script_vm classic_agy_shader_presets classic_agy_story_dialogue \
	classic_agy_touch_controls classic_agy_widescreen_layout classic_agy_sprite_pack
CLASSIC_AGY_PLATFORM_OBJECTS = $(addprefix build/core/,$(addsuffix .o,$(CLASSIC_AGY_PLATFORM_MODULES)))
CLASSIC_TASK010_TESTS += build/classic-agy-platform-integration-tests
CLASSIC_TASK010_SIMPLE_TESTS = $(filter-out build/classic-agy-save-slots-tests build/classic-agy-platform-integration-tests,$(CLASSIC_TASK010_TESTS))
CLASSIC_TASK010_SCRATCH ?= $(CURDIR)/build/task010-test-scratch
CORE_SOURCES += engine/src/boundary_restart_session.cpp engine/src/boundary_restart_content.cpp
CORE_SOURCES += engine/src/restart_execution_provider.cpp
CORE_SOURCES += engine/src/goal_foul_content.cpp engine/src/goal_foul_session.cpp
CORE_SOURCES += engine/src/foul_wall_session.cpp
CORE_SOURCES += engine/src/area_shot_pipeline.cpp
CORE_SOURCES += engine/src/general_pass_session.cpp
CORE_SOURCES += engine/src/practice_match.cpp engine/src/practice_run.cpp engine/src/practice_catalog.cpp engine/src/practice_capture.cpp engine/src/practice_playback.cpp engine/src/practice_view.cpp
CORE_SOURCES += engine/src/rebirth_scenario.cpp
CORE_SOURCES += engine/src/practice_peer.cpp
CORE_SOURCES += engine/src/memory_arena.cpp engine/src/presentation_ecs.cpp engine/src/render_backend_software.cpp engine/src/render_backend_opengl33.cpp engine/src/supervisory_bridge.cpp engine/src/hot_reload_watcher.cpp engine/src/sim_presentation_events.cpp engine/src/classic_host_foundation_runtime.cpp
CORE_SOURCES += engine/src/classic_chiptune_sequencer.cpp engine/src/classic_chiptune_host_bridge.cpp engine/src/classic_cinematic_choreography.cpp engine/src/classic_choreo_host_bridge.cpp engine/src/classic_campaign_story_catalog.cpp engine/src/classic_story_flow_bridge.cpp engine/src/classic_online_protocol.cpp engine/src/classic_online_transport.cpp engine/src/classic_online_match_bridge.cpp engine/src/classic_host_online_runtime.cpp engine/src/classic_host_self_checks.cpp engine/src/classic_sp_campaign_flow.cpp engine/src/classic_agy_tutorial.cpp engine/src/classic_sp_menu_polish.cpp engine/src/classic_agy_achievements.cpp engine/src/classic_match_weather_cycle.cpp engine/src/classic_pc_first_run_config.cpp engine/src/classic_match_audio_director.cpp engine/src/classic_sprite_animation_timeline.cpp engine/src/hd2d_cube_lut.cpp engine/src/hd2d_gl_postprocess.cpp engine/src/hd2d_toybox_session.cpp
HEADERS = $(wildcard engine/include/captain/*.hpp)
CORE_OBJECTS = $(patsubst engine/src/%.cpp,build/core/%.o,$(CORE_SOURCES))
CORE = build/libcaptain-core.a

build/core:
	mkdir -p build/core

build/core/%.o: engine/src/%.cpp $(HEADERS) | build/core
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build/libcaptain-core.a: $(CORE_OBJECTS)
	$(RM) $@
	$(AR) rcs $@ $(CORE_OBJECTS)


.PHONY: all check
all: build/captain-match-lab build/captain-prototype build/captain-shot-lab build/captain-field-lab build/captain-phase-session build/captain-online-relay build/captain-hd2d-toybox

build:
	mkdir -p build

build/captain-match-lab: engine/src/match_lab.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/match_lab.cpp $(CORE) -o $@

build/match-possession-acceptance: engine/tests/match_possession_acceptance.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/match_possession_acceptance.cpp $(CORE) -o $@

build/runtime-random-tests: engine/tests/runtime_random_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/runtime_random_tests.cpp $(CORE) -o $@

build/match-runtime-tests: engine/tests/match_runtime_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/match_runtime_tests.cpp $(CORE) -o $@

build/match-client-tests: engine/tests/match_client_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/match_client_tests.cpp $(CORE) -o $@

build/classic-recording-tests: engine/tests/classic_recording_tests.cpp engine/src/classic_match_playback.cpp engine/src/classic_match_playback.hpp engine/src/classic_match_recording.hpp engine/src/classic_recording_revision.hpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Iengine/src engine/tests/classic_recording_tests.cpp engine/src/classic_match_playback.cpp $(CORE) -o $@

build/practice-match-tests: engine/tests/practice_match_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/practice_match_tests.cpp $(CORE) -o $@

build/practice-peer-tests: engine/tests/practice_peer_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/practice_peer_tests.cpp $(CORE) -o $@

build/captain-prototype: engine/src/main.cpp $(CORE) $(RESEARCH) engine/src/research_protocol.hpp $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/main.cpp $(RESEARCH) $(CORE) -o $@

build/captain-shot-lab: engine/src/shot_lab.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/shot_lab.cpp $(CORE) -o $@

build/captain-field-lab: engine/src/field_lab.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/field_lab.cpp $(CORE) -o $@

build/captain-phase-session: engine/src/phase_session_lab.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/phase_session_lab.cpp $(CORE) -o $@

build/captain-online-relay: engine/src/online_relay_main.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/online_relay_main.cpp $(CORE) -o $@

build/captain-hd2d-toybox: engine/src/hd2d_toybox_main.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/src/hd2d_toybox_main.cpp $(CORE) -o $@

build/core-tests: engine/tests/core_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/core_tests.cpp $(CORE) -o $@

build/defender-tests: engine/tests/defender_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/defender_tests.cpp $(CORE) -o $@

build/shot-tests: engine/tests/shot_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/shot_tests.cpp $(CORE) -o $@

build/shot-content-tests: engine/tests/shot_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/shot_content_tests.cpp $(CORE) -o $@

build/energy-tests: engine/tests/energy_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/energy_tests.cpp $(CORE) -o $@

build/keeper-state-tests: engine/tests/keeper_state_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/keeper_state_tests.cpp $(CORE) -o $@

build/random-tests: engine/tests/random_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/random_tests.cpp $(CORE) -o $@

build/shot-sequence-tests: engine/tests/shot_sequence_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/shot_sequence_tests.cpp $(CORE) -o $@

build/defender-sequence-tests: engine/tests/defender_sequence_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/defender_sequence_tests.cpp $(CORE) -o $@

build/defender-outcome-tests: engine/tests/defender_outcome_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/defender_outcome_tests.cpp $(CORE) -o $@

build/ball-recovery-tests: engine/tests/ball_recovery_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/ball_recovery_tests.cpp $(CORE) -o $@

build/field-handoff-tests: engine/tests/field_handoff_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/field_handoff_tests.cpp $(CORE) -o $@

build/defender-selection-tests: engine/tests/defender_selection_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/defender_selection_tests.cpp $(CORE) -o $@

build/field-defender-preparation-tests: engine/tests/field_defender_preparation_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/field_defender_preparation_tests.cpp $(CORE) -o $@

build/field-player-profile-tests: engine/tests/field_player_profile_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/field_player_profile_tests.cpp $(CORE) -o $@

build/prepared-defender-sequence-tests: engine/tests/prepared_defender_sequence_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/prepared_defender_sequence_tests.cpp $(CORE) -o $@

build/prepared-field-shot-tests: engine/tests/prepared_field_shot_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/prepared_field_shot_tests.cpp $(CORE) -o $@

build/prepared-attack-tests: engine/tests/prepared_attack_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/prepared_attack_tests.cpp $(CORE) -o $@

build/prepared-keeper-tests: engine/tests/prepared_keeper_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/prepared_keeper_tests.cpp $(CORE) -o $@

build/complete-prepared-shot-tests: engine/tests/complete_prepared_shot_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/complete_prepared_shot_tests.cpp $(CORE) -o $@

build/field-comparison-content-tests: engine/tests/field_comparison_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/field_comparison_content_tests.cpp $(CORE) -o $@

build/field-interruption-tests: engine/tests/field_interruption_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/field_interruption_tests.cpp $(CORE) -o $@

build/contact-prelude-tests: engine/tests/contact_prelude_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/contact_prelude_tests.cpp $(CORE) -o $@

build/session-shot-tests: engine/tests/session_shot_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/session_shot_tests.cpp $(CORE) -o $@

build/staged-shot-tests: engine/tests/staged_shot_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/staged_shot_tests.cpp $(CORE) -o $@

build/selected-dispatch-tests: engine/tests/selected_dispatch_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/selected_dispatch_tests.cpp $(CORE) -o $@

build/selected-recovery-tests: engine/tests/selected_recovery_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/selected_recovery_tests.cpp $(CORE) -o $@

build/capture-clearance-tests: engine/tests/capture_clearance_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/capture_clearance_tests.cpp $(CORE) -o $@

build/clearance-race-tests: engine/tests/clearance_race_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/clearance_race_tests.cpp $(CORE) -o $@

build/clearance-handoff-tests: engine/tests/clearance_handoff_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/clearance_handoff_tests.cpp $(CORE) -o $@

build/restart-route-tests: engine/tests/restart_route_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/restart_route_tests.cpp $(CORE) -o $@

build/restart-options-tests: engine/tests/restart_options_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/restart_options_tests.cpp $(CORE) -o $@

build/attack-clock-tests: engine/tests/attack_clock_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/attack_clock_tests.cpp $(CORE) -o $@

build/approach-session-tests: engine/tests/approach_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/approach_session_tests.cpp $(CORE) -o $@

build/ball-velocity-tests: engine/tests/ball_velocity_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/ball_velocity_tests.cpp $(CORE) -o $@

build/ball-velocity-cpu-tests: engine/tests/ball_velocity_cpu_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/ball_velocity_cpu_tests.cpp $(CORE) -o $@

build/ball-step-tests: engine/tests/ball_step_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/ball_step_tests.cpp $(CORE) -o $@

build/ball-flight-session-tests: engine/tests/ball_flight_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/ball_flight_session_tests.cpp $(CORE) -o $@

build/loose-arrival-tests: engine/tests/loose_arrival_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/loose_arrival_tests.cpp $(CORE) -o $@

build/keeper-session-tests: engine/tests/keeper_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/keeper_session_tests.cpp $(CORE) -o $@

build/keeper-position-provenance-tests: engine/tests/keeper_position_provenance_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/keeper_position_provenance_tests.cpp $(CORE) -o $@

build/keeper-save-session-tests: engine/tests/keeper_save_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/keeper_save_session_tests.cpp $(CORE) -o $@

build/defense-affordability-tests: engine/tests/defense_affordability_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/defense_affordability_tests.cpp $(CORE) -o $@

build/defensive-move-inspection-tests: engine/tests/defensive_move_inspection_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/defensive_move_inspection_tests.cpp $(CORE) -o $@

build/goal-session-tests: engine/tests/goal_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/goal_session_tests.cpp $(CORE) -o $@

build/kickoff-selection-tests: engine/tests/kickoff_selection_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/kickoff_selection_tests.cpp $(CORE) -o $@

build/kickoff-formation-tests: engine/tests/kickoff_formation_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/kickoff_formation_tests.cpp $(CORE) -o $@

build/kickoff-session-tests: engine/tests/kickoff_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/kickoff_session_tests.cpp $(CORE) -o $@

build/ai-action-candidate-tests: engine/tests/ai_action_candidate_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/ai_action_candidate_tests.cpp $(CORE) -o $@

build/pass-target-tests: engine/tests/pass_target_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/pass_target_tests.cpp $(CORE) -o $@

build/control-travel-tests: engine/tests/control_travel_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/control_travel_tests.cpp $(CORE) -o $@

build/observed-world-round-tests: engine/tests/observed_world_round_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/observed_world_round_tests.cpp $(CORE) -o $@

build/pass-distance-tests: engine/tests/pass_distance_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/pass_distance_tests.cpp $(CORE) -o $@

build/pass-distance-cpu-tests: engine/tests/pass_distance_cpu_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/pass_distance_cpu_tests.cpp $(CORE) -o $@

build/reference-save-tests: engine/tests/reference_save_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/reference_save_tests.cpp $(CORE) -o $@

build/reference-random-cpu-tests: engine/tests/reference_random_cpu_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/reference_random_cpu_tests.cpp $(CORE) -o $@

build/area-shot-continuation-tests: engine/tests/area_shot_continuation_tests.cpp engine/tests/opponent_area_shot_session_tests.hpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/area-shot-continuation-original-driver: engine/tests/area_shot_continuation_original_driver.cpp engine/tests/opponent_area_shot_session_tests.hpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/general-keeper-session-tests: engine/tests/general_keeper_session_tests.cpp engine/tests/opponent_area_shot_session_tests.hpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/keeper-outcome-session-tests: engine/tests/keeper_outcome_session_tests.cpp engine/tests/opponent_area_shot_session_tests.hpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/period-session-tests: engine/tests/period_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-period-runtime-tests: engine/tests/classic_period_runtime_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/area-shot-terminal-tests: engine/tests/area_shot_terminal_tests.cpp engine/tests/opponent_area_shot_session_tests.hpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-localization-tests: engine/tests/classic_localization_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/classic_localization_tests.cpp $(CORE) -o $@

build/chr-tile-tests: engine/tests/chr_tile_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/chr_tile_tests.cpp $(CORE) -o $@

build/classic-result-tests: engine/tests/classic_result_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/classic_result_tests.cpp $(CORE) -o $@

build/classic-special-moves-tests: engine/tests/classic_special_moves_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/classic_special_moves_tests.cpp $(CORE) -o $@

build/special-move-content-tests: engine/tests/special_move_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-selection-tests: engine/tests/special_move_selection_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-execution-tests: engine/tests/special_move_execution_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-session-tests: engine/tests/special_move_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-phase-tests: engine/tests/special_move_phase_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-runtime-tests: engine/tests/special_move_runtime_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-runtime_edge-tests: engine/tests/special_move_runtime_edge_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-opponent-runtime-tests: engine/tests/special_opponent_runtime_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-keeper-execution-tests: engine/tests/special_keeper_execution_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-keeper-runtime-tests: engine/tests/special_keeper_runtime_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-field-ai-tests: engine/tests/special_field_ai_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-shot-story-tests: engine/tests/special_shot_story_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/home-area-shot-session-tests: engine/tests/home_area_shot_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-flight-session-tests: engine/tests/special_flight_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/opponent-area-shot-session-tests: engine/tests/opponent_area_shot_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/opponent-area-shot-original-driver: engine/tests/opponent_area_shot_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-flight-original-driver: engine/tests/special_flight_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/home-area-shot-original-driver: engine/tests/home_area_shot_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-keeper-original-driver: engine/tests/special_keeper_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-execution-original-driver: engine/tests/special_move_execution_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-moves-original-driver: engine/tests/special_moves_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-phase-original-driver: engine/tests/special_move_phase_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/special-move-session-original-driver: engine/tests/special_move_session_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-roster-setup-tests: engine/tests/classic_roster_setup_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/classic_roster_setup_tests.cpp $(CORE) -o $@

build/classic-wait-scheduler-tests: engine/tests/classic_wait_scheduler_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) engine/tests/classic_wait_scheduler_tests.cpp $(CORE) -o $@

build/area-shot-pipeline-tests: engine/tests/area_shot_pipeline_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/general-pass-session-tests: engine/tests/general_pass_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/general-pass-phase-tests: engine/tests/general_pass_phase_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/general-pass-original-driver: engine/tests/general_pass_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-opening-original-driver: engine/tests/classic_opening_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-penalty-session-tests: engine/tests/classic_penalty_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-campaign-tests: engine/tests/classic_campaign_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-original-password-tests: engine/tests/classic_original_password_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-agy-tactics-tests: engine/tests/classic_agy_tactics_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-agy-password-tests: engine/tests/classic_agy_password_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-agy-match-stats-tests: engine/tests/classic_agy_match_stats_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-agy-input-map-tests: engine/tests/classic_agy_input_map_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-agy-match-flow-tests: engine/tests/classic_agy_match_flow_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/classic-agy-match-clock-view-tests: engine/tests/classic_agy_match_clock_view_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

define CLASSIC_TASK010_TEST_RULE
build/$(subst _,-,$(1))-tests: engine/tests/$(1)_tests.cpp $(CORE) $(HEADERS) | build
	$$(CXX) $$(CPPFLAGS) $$(CXXFLAGS) -Iengine/src -UNDEBUG $$< $$(CORE) -o $$@
endef
$(foreach task010_module,$(CLASSIC_TASK010_MODULES) $(CLASSIC_TASK010_INTEGRATION_TESTS),$(eval $(call CLASSIC_TASK010_TEST_RULE,$(task010_module))))

build/classic-agy-platform-integration-tests: engine/tests/classic_agy_platform_integration_tests.cpp $(CLASSIC_AGY_PLATFORM_OBJECTS) $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -DAGY_PLATFORM_WITH_SPRITES $< $(CLASSIC_AGY_PLATFORM_OBJECTS) $(CORE) -o $@

build/classic-original-penalty-original-driver: engine/tests/classic_original_penalty_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG $< $(CORE) -o $@

build/classic-lifecycle-original-driver: engine/tests/classic_lifecycle_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG $< $(CORE) -o $@

build/classic-fixture-original-driver: engine/tests/classic_fixture_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG $< $(CORE) -o $@

build/field-encounter-session-tests: engine/tests/field_encounter_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/field-encounter-phase-tests: engine/tests/field_encounter_phase_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/field-encounter-content-tests: engine/tests/field_encounter_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/field-encounter-original-driver: engine/tests/field_encounter_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-restart-session-tests: engine/tests/boundary_restart_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-restart-phase-tests: engine/tests/boundary_restart_phase_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-restart-continuation-tests: engine/tests/boundary_restart_continuation_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/restart-execution-provider-tests: engine/tests/restart_execution_provider_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-restart-legacy-tests: engine/tests/boundary_restart_legacy_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/goal-foul-content-tests: engine/tests/goal_foul_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-foul-wall-content-tests: engine/tests/boundary_foul_wall_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/goal-foul-session-tests: engine/tests/goal_foul_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/foul-wall-session-tests: engine/tests/foul_wall_session_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/goal-foul-original-driver: engine/tests/goal_foul_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/general-flight-contact-tests: engine/tests/general_flight_contact_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-restart-content-tests: engine/tests/boundary_restart_content_tests.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@

build/boundary-restart-original-driver: engine/tests/boundary_restart_original_driver.cpp $(CORE) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(CORE) -o $@


check: build/classic-penalty-session-tests build/classic-campaign-tests build/classic-original-password-tests build/classic-agy-tactics-tests build/classic-agy-password-tests
check: build/classic-agy-match-stats-tests build/classic-agy-input-map-tests build/classic-agy-match-flow-tests
check: build/area-shot-pipeline-tests
check: build/general-pass-session-tests
check: build/general-pass-phase-tests
check: build/classic-agy-match-clock-view-tests build/field-encounter-session-tests build/field-encounter-phase-tests build/field-encounter-content-tests
check: $(CLASSIC_TASK010_TESTS)
check: build/boundary-restart-session-tests build/boundary-restart-phase-tests build/boundary-restart-content-tests build/boundary-restart-continuation-tests
check: build/restart-execution-provider-tests
check: build/boundary-restart-legacy-tests
check: build/goal-foul-content-tests build/goal-foul-session-tests build/boundary-foul-wall-content-tests build/foul-wall-session-tests
check: build/general-flight-contact-tests build/special-move-content-tests build/special-move-selection-tests build/special-move-execution-tests build/special-move-session-tests build/special-move-phase-tests build/special-keeper-execution-tests
check: build/special-field-ai-tests
check: build/special-move-runtime-tests
check: build/special-shot-story-tests
check: build/home-area-shot-session-tests
check: build/opponent-area-shot-session-tests
check: build/special-flight-session-tests
check: build/special-keeper-runtime-tests
check: build/special-move-runtime_edge-tests
check: build/special-opponent-runtime-tests

check: build/runtime-random-tests build/match-runtime-tests build/match-client-tests build/classic-recording-tests build/practice-match-tests build/practice-peer-tests build/captain-match-lab build/control-travel-tests build/observed-world-round-tests build/classic-localization-tests build/chr-tile-tests build/classic-result-tests build/classic-special-moves-tests build/classic-roster-setup-tests build/classic-wait-scheduler-tests
check: build/pass-distance-cpu-tests build/ball-velocity-cpu-tests build/reference-save-tests build/reference-random-cpu-tests
check: build/area-shot-continuation-tests build/area-shot-terminal-tests
check: build/general-keeper-session-tests build/keeper-outcome-session-tests build/period-session-tests build/classic-period-runtime-tests
check: build/pass-target-tests build/pass-distance-tests build/ai-action-candidate-tests build/defensive-move-inspection-tests build/defense-affordability-tests build/kickoff-session-tests build/kickoff-formation-tests build/kickoff-selection-tests build/goal-session-tests build/keeper-save-session-tests build/keeper-session-tests build/keeper-position-provenance-tests build/loose-arrival-tests build/ball-flight-session-tests build/ball-step-tests build/ball-velocity-tests build/approach-session-tests build/attack-clock-tests build/restart-options-tests build/restart-route-tests build/clearance-handoff-tests build/clearance-race-tests build/capture-clearance-tests build/selected-recovery-tests build/selected-dispatch-tests build/staged-shot-tests build/session-shot-tests build/field-interruption-tests build/contact-prelude-tests build/field-comparison-content-tests build/complete-prepared-shot-tests build/prepared-keeper-tests build/prepared-attack-tests build/prepared-field-shot-tests build/prepared-defender-sequence-tests build/field-player-profile-tests build/core-tests build/defender-tests build/shot-tests build/shot-content-tests build/energy-tests build/keeper-state-tests build/random-tests build/shot-sequence-tests build/defender-sequence-tests build/defender-outcome-tests build/ball-recovery-tests build/field-handoff-tests build/defender-selection-tests build/field-defender-preparation-tests build/captain-prototype
	./build/runtime-random-tests
	./build/classic-localization-tests
	./build/chr-tile-tests
	./build/classic-result-tests
	./build/classic-special-moves-tests
	./build/special-move-content-tests
	./build/special-move-selection-tests
	./build/special-move-execution-tests
	./build/special-move-session-tests
	./build/special-move-phase-tests
	./build/special-keeper-execution-tests
	./build/special-field-ai-tests
	./build/special-move-runtime-tests
	./build/special-shot-story-tests
	./build/home-area-shot-session-tests
	./build/opponent-area-shot-session-tests
	./build/special-flight-session-tests
	./build/special-keeper-runtime-tests
	./build/special-move-runtime_edge-tests
	./build/special-opponent-runtime-tests
	python3 engine/tests/special_move_export_tests.py
	python3 tools/test_export_classic_progression.py
	python3 tools/test_export_classic_fixture_catalog.py
	python3 tools/test_export_initial_area_actions.py
	python3 tools/test_export_direct_keeper_flow.py
	python3 tools/test_export_classic_original_password.py
	python3 tools/check_saved_classic_period_original.py --self-test
	python3 tools/check_classic_fixture_views_original.py --self-test
	./build/classic-roster-setup-tests
	./build/classic-wait-scheduler-tests
	./build/area-shot-pipeline-tests
	./build/general-pass-session-tests
	./build/general-pass-phase-tests
	./build/boundary-restart-session-tests
	./build/boundary-restart-phase-tests
	./build/boundary-restart-continuation-tests
	./build/restart-execution-provider-tests
	./build/boundary-restart-legacy-tests
	./build/goal-foul-content-tests
	./build/boundary-foul-wall-content-tests
	./build/goal-foul-session-tests
	./build/foul-wall-session-tests
	./build/general-flight-contact-tests
	./build/boundary-restart-content-tests
	./build/field-encounter-session-tests
	./build/field-encounter-phase-tests
	./build/field-encounter-content-tests
	./build/classic-agy-match-clock-view-tests
	@for task010_test in $(CLASSIC_TASK010_SIMPLE_TESTS); do ./$$task010_test || exit $$?; done
	mkdir -p "$(CLASSIC_TASK010_SCRATCH)/codex-scratch-task018-saves"
	cd "$(CLASSIC_TASK010_SCRATCH)/codex-scratch-task018-saves" && "$(CURDIR)/build/classic-agy-save-slots-tests"
	mkdir -p "$(CLASSIC_TASK010_SCRATCH)/classic-platform"
	python3 engine/tests/run_classic_platform_integration.py --exe "$(CURDIR)/build/classic-agy-platform-integration-tests" --scratch-base "$(CLASSIC_TASK010_SCRATCH)/classic-platform"
	./build/classic-penalty-session-tests
	./build/classic-campaign-tests
	./build/classic-original-password-tests
	./build/classic-agy-tactics-tests
	./build/classic-agy-password-tests
	./build/classic-agy-match-stats-tests
	./build/classic-agy-input-map-tests
	./build/classic-agy-match-flow-tests
	./build/match-runtime-tests
	./build/classic-recording-tests
	./build/match-client-tests
	./build/practice-match-tests
	./build/practice-peer-tests
	./build/control-travel-tests
	./build/observed-world-round-tests
	./build/pass-target-tests
	./build/pass-distance-tests
	./build/pass-distance-cpu-tests
	./build/reference-save-tests
	./build/reference-random-cpu-tests
	./build/ai-action-candidate-tests
	./build/defensive-move-inspection-tests
	./build/defense-affordability-tests
	./build/kickoff-session-tests
	./build/kickoff-formation-tests
	./build/kickoff-selection-tests
	./build/goal-session-tests
	./build/keeper-save-session-tests
	./build/keeper-session-tests
	./build/keeper-position-provenance-tests
	./build/general-keeper-session-tests
	./build/keeper-outcome-session-tests
	./build/period-session-tests
	./build/classic-period-runtime-tests
	./build/area-shot-continuation-tests
	./build/area-shot-terminal-tests
	./build/loose-arrival-tests
	./build/ball-flight-session-tests
	./build/ball-step-tests
	./build/ball-velocity-tests
	./build/ball-velocity-cpu-tests
	./build/approach-session-tests
	./build/attack-clock-tests
	./build/restart-options-tests
	./build/restart-route-tests
	./build/clearance-handoff-tests
	./build/clearance-race-tests
	./build/capture-clearance-tests
	./build/selected-recovery-tests
	./build/selected-dispatch-tests
	./build/staged-shot-tests
	./build/session-shot-tests
	./build/field-interruption-tests
	./build/contact-prelude-tests
	./build/field-comparison-content-tests
	./build/complete-prepared-shot-tests
	./build/prepared-keeper-tests
	./build/prepared-attack-tests
	./build/prepared-field-shot-tests
	./build/prepared-defender-sequence-tests
	./build/field-player-profile-tests
	./build/core-tests
	./build/defender-tests
	./build/shot-tests
	./build/shot-content-tests
	./build/energy-tests
	./build/keeper-state-tests
	./build/random-tests
	./build/shot-sequence-tests
	./build/defender-sequence-tests
	./build/defender-outcome-tests
	./build/ball-recovery-tests
	./build/field-handoff-tests
	./build/defender-selection-tests
	./build/field-defender-preparation-tests
	python3 engine/tests/check_cli.py
	python3 engine/tests/check_shot_cli.py
	python3 engine/tests/check_state_cli.py
	python3 engine/tests/check_preparation_cli.py
	python3 engine/tests/check_practice_replay_cli.py build/captain-match-lab
	python3 engine/tests/check_adapter.py
	python3 tools/check_replica_sync.py
	python3 tools/check_practice_replica_sync.py
	python3 tools/check_reference_cartridge.py
	python3 tools/test_reference_replay_capture.py
	python3 tools/test_verify_player7_pass_end_to_end.py
	python3 tools/test_compare_kickoff_formation_capture.py
	python3 tools/test_verify_observed_world_round.py
	python3 tools/test_export_pass_distance.py
	python3 tools/test_pass_distance_oracle.py
	python3 tools/test_pass_target_oracle.py
