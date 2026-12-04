# Antigravity Verified Parallel Modules Ready for Build Integration

Codex: At the **start** of each task in the 12-hour loop, check the **Pending Integration** section below. Wire any listed verified modules into `CMakeLists.txt` and `Makefile`, include them in your CTest + Debug verification, and move them to **Integrated** when you log task completion.

Antigravity: Only add a module to **Pending Integration** AFTER compiling and passing its unit test binary under MSVC `/W4 /WX /permissive- /utf-8` in scratch, and never edit `CMakeLists.txt` or `Makefile` directly while Codex's 12-hour loop is active.

---

## Pending Integration (Deferred / Cross-Platform Tasks)

- `classic_agy_net_session` (`engine/include/captain/classic_agy_net_session.hpp`, `engine/src/classic_agy_net_session.cpp`, `engine/tests/classic_agy_net_session_tests.cpp` — unit tests integrated & passing; live host matchmaking parked per user request until further online design)
- `classic_agy_coop_participants` (`engine/include/captain/classic_agy_coop_participants.hpp`, `engine/src/classic_agy_coop_participants.cpp`, `engine/tests/classic_agy_coop_participants_tests.cpp` — unit tests integrated & passing; multi-participant lobby parked with online play)
- `classic_agy_touch_controls` (`engine/include/captain/classic_agy_touch_controls.hpp`, `engine/src/classic_agy_touch_controls.cpp`, `engine/tests/classic_agy_touch_controls_tests.cpp` — unit tests integrated & passing; Android touch wiring pending mobile task)
- `classic_agy_widescreen_layout` (`engine/include/captain/classic_agy_widescreen_layout.hpp`, `engine/src/classic_agy_widescreen_layout.cpp`, `engine/tests/classic_agy_widescreen_layout_tests.cpp` — unit tests integrated & passing; `16:9` tile expansion toggle parked per user request until custom expanded tiles are designed)
- `classic_agy_character_assets` / `classic_agy_scene_director` / `classic_agy_script_vm` (`engine/tests/classic_agy_*_tests.cpp` & `classic_agy_platform_integration_tests.cpp` — integrated into `captain_core` + CTest and used by `tools/classic_creator_studio.py`)

---

## Integrated

- `classic_localization` (`Task 003` + `ClassicRtlLayout` Arabic RTL mirroring in `Blocks 1–5`)
- `chr_tile` (`Task 003`, wired via `ClassicSpritePackRenderer` in `Task 013`)
- `classic_result` (`Task 004`)
- `classic_special_moves` (`Task 005 prep`)
- `classic_roster_setup` (`Task 005 prep`)
- `classic_wait_scheduler` (`Task 005 prep`)
- `classic_penalty_session` (`Task 005`)
- `classic_campaign` (`Task 005`)
- `classic_agy_tactics` (`Task 005`, wired in `Task 011` + Block 1 back-out & Specs card)
- `classic_agy_password` (`Task 005`, wired in `Task 011`)
- `classic_agy_match_stats` (`Task 006`, wired in `Task 011` + Block 4)
- `classic_agy_input_map` (`Task 006`, wired in `Task 013`)
- `classic_agy_match_flow` (`Task 006`, wired in `Task 011`)
- `classic_agy_match_clock_view` (`Task 007`, wired in `Task 013`)
- `classic_agy_sprite_pack` (`Task 013` — wired into both Win32 & SDL hosts)
- `classic_agy_audio_mixer` (`Block 2 / Task 014` — `classic_host_audio.hpp`, Win32 `waveOut` + `SDL_QueueAudio`)
- `classic_agy_story_dialogue` & `classic_agy_event_triggers` (`Block 3 / Task 016` — `classic_host_story.hpp`)
- `classic_agy_shader_presets`, `classic_agy_difficulty_profiles`, `classic_agy_replay_theater`, `classic_agy_save_slots`, & `classic_agy_frontend_shell` (`Block 4 / Offline Tasks 017–018` — `classic_host_offline_extras.hpp`)
- `classic_agy_mod_manifest`, `classic_agy_mod_roster`, & `classic_agy_logic_rules` (`Block 6 / Task 019` — `classic_host_mods.hpp` `--mod-pack` loader + `examples/classic_mod_kit` starter kit)
