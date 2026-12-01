# Antigravity Verified Parallel Modules Ready for Build Integration

Codex: At the **start** of each task in the 12-hour loop, check the **Pending Integration** section below. Wire any listed verified modules into `CMakeLists.txt` and `Makefile`, include them in your CTest + Debug verification, and move them to **Integrated** when you log task completion.

Antigravity: Only add a module to **Pending Integration** AFTER compiling and passing its unit test binary under MSVC `/W4 /WX /permissive- /utf-8` in scratch, and never edit `CMakeLists.txt` or `Makefile` directly while Codex's 12-hour loop is active.

---

## Pending Integration (Wire into `CMakeLists.txt` + `Makefile` on Next Task)

None.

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
