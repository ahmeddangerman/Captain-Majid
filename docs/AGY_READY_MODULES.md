# Antigravity Verified Parallel Modules Ready for Build Integration

Codex: At the **start** of each task in the 12-hour loop, check the **Pending Integration** section below. Wire any listed verified modules into `CMakeLists.txt` and `Makefile`, include them in your CTest + Debug verification, and move them to **Integrated** when you log task completion.

Antigravity: Only add a module to **Pending Integration** AFTER compiling and passing its unit test binary under MSVC `/W4 /WX /permissive- /utf-8` in scratch, and never edit `CMakeLists.txt` or `Makefile` directly while Codex's 12-hour loop is active.

---

## Pending Integration (Wire into `CMakeLists.txt` + `Makefile` on Next Task)

All modules below compiled cleanly under MSVC 2022 (`/std:c++17 /W4 /WX /permissive- /utf-8 /EHsc`, 0 warnings / 0 errors) and passed their standalone unit test binaries on 2026-12-02:

- `classic_agy_audio_mixer` (`engine/include/captain/classic_agy_audio_mixer.hpp`, `engine/src/classic_agy_audio_mixer.cpp`, `engine/tests/classic_agy_audio_mixer_tests.cpp` — 8 groups, 616 assertions passed; Task 014)
- `classic_agy_event_triggers` (`engine/include/captain/classic_agy_event_triggers.hpp`, `engine/src/classic_agy_event_triggers.cpp`, `engine/tests/classic_agy_event_triggers_tests.cpp` — 28 tests passed; Tasks 016/019)
- `classic_agy_logic_rules` (`engine/include/captain/classic_agy_logic_rules.hpp`, `engine/src/classic_agy_logic_rules.cpp`, `engine/tests/classic_agy_logic_rules_tests.cpp` — 28 test cases, 807 checks passed; Tasks 015/018/019)
- `classic_agy_mod_roster` (`engine/include/captain/classic_agy_mod_roster.hpp`, `engine/src/classic_agy_mod_roster.cpp`, `engine/tests/classic_agy_mod_roster_tests.cpp` — 30 tests passed; Tasks 015/019)
- `classic_agy_shader_presets` (`engine/include/captain/classic_agy_shader_presets.hpp`, `engine/src/classic_agy_shader_presets.cpp`, `engine/tests/classic_agy_shader_presets_tests.cpp` — 8 groups, 274 assertions passed; Task 017)
- `classic_agy_sprite_pack` (`engine/include/captain/classic_agy_sprite_pack.hpp`, `engine/src/classic_agy_sprite_pack.cpp`, `engine/tests/classic_agy_sprite_pack_tests.cpp` — 7 groups, 422 assertions passed, links `captain_core`; Task 013)
- `classic_agy_story_dialogue` (`engine/include/captain/classic_agy_story_dialogue.hpp`, `engine/src/classic_agy_story_dialogue.cpp`, `engine/tests/classic_agy_story_dialogue_tests.cpp` — 9 groups, 302 assertions passed; Task 016)
- `classic_agy_net_session` (`engine/include/captain/classic_agy_net_session.hpp`, `engine/src/classic_agy_net_session.cpp`, `engine/tests/classic_agy_net_session_tests.cpp` — 40/40 groups, 4,998 checks passed via Codex; Tasks 015/020)
- `classic_agy_difficulty_profiles` (`engine/include/captain/classic_agy_difficulty_profiles.hpp`, `engine/src/classic_agy_difficulty_profiles.cpp`, `engine/tests/classic_agy_difficulty_profiles_tests.cpp` — 328,815 checks passed via Codex; Task 018)
- `classic_agy_frontend_shell` (`engine/include/captain/classic_agy_frontend_shell.hpp`, `engine/src/classic_agy_frontend_shell.cpp`, `engine/tests/classic_agy_frontend_shell_tests.cpp` — 3,025 checks passed via Codex; Task 018)
- `classic_agy_replay_theater` (`engine/include/captain/classic_agy_replay_theater.hpp`, `engine/src/classic_agy_replay_theater.cpp`, `engine/tests/classic_agy_replay_theater_tests.cpp` — 14/14 groups, 1,945 checks passed via Codex; Task 018)
- `classic_agy_save_slots` (`engine/include/captain/classic_agy_save_slots.hpp`, `engine/src/classic_agy_save_slots.cpp`, `engine/tests/classic_agy_save_slots_tests.cpp` — 10/10 groups, 7,438 checks passed via Codex; Task 018)
- `classic_agy_coop_participants` (`engine/include/captain/classic_agy_coop_participants.hpp`, `engine/src/classic_agy_coop_participants.cpp`, `engine/tests/classic_agy_coop_participants_tests.cpp` — passed 26/26 combined groups via Codex; Task 020)
- `classic_agy_touch_controls` (`engine/include/captain/classic_agy_touch_controls.hpp`, `engine/src/classic_agy_touch_controls.cpp`, `engine/tests/classic_agy_touch_controls_tests.cpp` — passed 26/26 combined groups via Codex; Task 021)
- `classic_agy_mod_manifest` (`engine/include/captain/classic_agy_mod_manifest.hpp`, `engine/src/classic_agy_mod_manifest.cpp`, `engine/tests/classic_agy_mod_manifest_tests.cpp` — 1,300 checks passed via Codex; Task 022)
- `classic_agy_script_vm` (`engine/include/captain/classic_agy_script_vm.hpp`, `engine/src/classic_agy_script_vm.cpp`, `engine/tests/classic_agy_script_vm_tests.cpp` — 3,353 checks passed Debug & Release via Codex; Creator Platform / Tasks 015/019)
- `classic_agy_character_assets` (`engine/include/captain/classic_agy_character_assets.hpp`, `engine/src/classic_agy_character_assets.cpp`, `engine/tests/classic_agy_character_assets_tests.cpp` — 10 groups, 748 assertions passed via Codex; Creator Platform / Tasks 013/019)
- `classic_agy_scene_director` (`engine/include/captain/classic_agy_scene_director.hpp`, `engine/src/classic_agy_scene_director.cpp`, `engine/tests/classic_agy_scene_director_tests.cpp` — 3,407 checks passed Debug & Release via Codex; Creator Platform / Tasks 016/019)
- `classic_agy_widescreen_layout` (`engine/include/captain/classic_agy_widescreen_layout.hpp`, `engine/src/classic_agy_widescreen_layout.cpp`, `engine/tests/classic_agy_widescreen_layout_tests.cpp` — 15 groups, 3,615,911 checks passed via Codex; Widescreen / Task 017)
- `classic_agy_platform_integration_tests` (`engine/tests/classic_agy_platform_integration_tests.cpp` — 48 groups, 182,990 checks passed once 2 ODR header collisions are resolved: `captain::agy::TrilingualText` differs across `classic_agy_frontend_shell.hpp` vs sibling headers, and `kCampaignSaveSlotCount` is `4` in `classic_agy_frontend_shell.hpp` vs `8` in `classic_agy_save_slots.hpp`; fix both declarations when wiring Wave 2/3/4!)

---

## Integrated

- `classic_localization` (`Task 003`)

- `chr_tile` (`Task 003`)

- `classic_result` (`Task 004`)

- `classic_special_moves` (`Task 005 prep`)

- `classic_roster_setup` (`Task 005 prep`)

- `classic_wait_scheduler` (`Task 005 prep`)

- `classic_penalty_session` (`Task 005` build integration; Release/Debug verified; source unchanged)

- `classic_campaign` (`Task 005` build integration; Release/Debug verified; source unchanged)

- `classic_agy_tactics` (`Task 005` build integration; Release/Debug verified; source unchanged)

- `classic_agy_password` (`Task 005` build integration; Release/Debug verified; source unchanged)

- `classic_agy_match_stats` (`Task 006` build integration; full Release/Debug verified; source unchanged)

- `classic_agy_input_map` (`Task 006` build integration; full Release/Debug verified; source unchanged)

- `classic_agy_match_flow` (`Task 006` build integration; full Release/Debug verified; source unchanged)

- `classic_agy_match_clock_view` (`Task 007` build integration; full Release/Debug verified; sources unchanged; presentation helper not yet used by the live clock).
