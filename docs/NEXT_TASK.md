# NEXT_TASK.md — Overnight Shift Pointer (maintained by Antigravity)

**Current task:** Task 010 in `docs/OVERNIGHT_QUEUE.md` (complete Classic period loop, original penalty shootout, XP/level application and result/campaign continuation).
- Task009 is verified and promoted to matching `task009-msvc-final4` Play/Review launchers, Window SHA-256 `F6AE2F21CA4990EC13FE2E52430715ADAC3F1F22669A234CF55A3EECA351B8A7`, with explicit private U content. Clean Release131/131 and assertions-enabled Debug131/131, exact1294/1890 native recordings/playbacks,134 archived saves, both final native retargets, Win32/SDL and actual root CMD gates passed. Bounded original/helper and prepared-presentation limits remain in `docs/CLI_HANDOFF.md`; this is implementation verification, not a new Antigravity audit or complete-match claim. Preserve all Task010 prep and integrate every currently Pending module in `docs/AGY_READY_MODULES.md` at this boundary.
- Task008 is verified and promoted to matching `task008-msvc-final` Play/Review launchers, Window SHA-256 `92BAF70923938A4D08EE940B6E0D916D42C49943BE775B77DE6E074F8ED71F8C`. Clean Release115/115 and Debug115/115, exact1294/1890 native recordings/playbacks, final original comparisons, archived saves, historical replay compatibility, UI/SDL, privacy and actual root-launcher gates passed. See `docs/CLI_HANDOFF.md` for bounded evidence and remaining full-match limitations. This is implementation verification, not a new Antigravity audit claim.

**After Task 010:** continue nonstop with **Task 011 → 012 → 013 → 014 → 015 → 016 → 017 → 018 → 019 → 020 → 021 → 022** in `docs/OVERNIGHT_QUEUE.md` using the Expanded Multi-Agent Parallel & Cross-Task Pipelining Protocol (up to 6–8 concurrent non-colliding lanes). Check `docs/AGY_READY_MODULES.md` at each task boundary.

---

## Task 008 — Gatekeeper audit: **APPROVED** (Antigravity, 2026-12-01)

Independently verified against `GEMINI.md` Gatekeeper Checklist on commit `0ba359f`:
- **Promoted build**: Both `Play Classic Match.cmd` and `Review Classic Recording.cmd` point to `build/task008-msvc-final/captain-match-window.exe`, SHA-256 `92BAF70923938A4D08EE940B6E0D916D42C49943BE775B77DE6E074F8ED71F8C`, PE stack reserve `8,388,608` bytes (8 MiB).
- **Independent C++ unit suite**: Re-ran all **98 / 98** `build/task008-msvc-final/*-tests.exe` binaries — **98 / 98 passed** (exit 0).
- **No new single-route hardcoding**:
  - All 54 new `FieldSessionPhase` values (`539..592`) are general game-state names (`restart_*`, `keeper_outlet_pending`).
  - New pure restart/foul/wall modules have `0` route-literal hits (`boundary_restart_session.cpp:240` `ball_owner == 20` is gated by original ROM `special_owner_flags & 128u`).
  - Net hardcoding decreased: `match_runtime.cpp` `2065 -> 2045` (`demo_rng 164`, `clock 447`, `XY 976`), `phase_session.cpp` `655 -> 638` (`0 / 127 / 334`).
  - Historical replay compatibility (`classic_match_playback.cpp` + `classic_recording_revision.hpp`) is strictly replay-only, blocked in live/strict/rev-2 modes, and requires byte-identical `end.cmjmatch` equality.
- **Git repair & repo hygiene**: `git fsck --full --no-dangling` exits `0`; `0ba359f` (274 files) has zero forbidden private/binary formats; zero loose `.obj`/`.o`/`.pdb`/`.exe` in workspace root.

No AUDIT FIX required.

---

## Tasks 006 & 007 — Gatekeeper audit: **APPROVED** (Antigravity, 2026-12-01)

Independently verified against `GEMINI.md` Gatekeeper Checklist:
- **Promoted build**: Both `Play Classic Match.cmd` and `Review Classic Recording.cmd` point to `build/task007-msvc-final/captain-match-window.exe`, SHA-256 `218F4606DEF0BB17F68EA432250727CEEF29FD0AA089C9B114C1138C8F3BD350`, PE stack reserve `8,388,608` bytes (8 MiB).
- **Independent C++ unit suite**: Re-ran all **86 / 86** `build/task007-msvc-final/*-tests.exe` binaries — **86 / 86 passed** (exit 0).
- **No new single-route hardcoding**:
  - `engine/src/field_encounter_session.cpp`: `0` `demo_rng` / `clock.remaining` / `ball_x/y` / `ball_owner` literal comparisons.
  - `engine/src/general_pass_session.cpp`: `0` `demo_rng` / `clock.remaining` / `ball_x/y` literals (`ball_owner == 20` is gated by original ROM `special_owner_flags & 128u`).
  - New `FieldSessionPhase` values (`523..538` from Tasks 006–007, plus `539..550` Task 008 WIP) are all general game-state names; zero route-/player-/clock-specific enums.
- **Net hardcoding decreased across both tasks** (verified directly on current sources):
  - `match_runtime.cpp`: `demo_rng` `171 -> 164`, `clock.remaining` `510 -> 456`, `ball_x/y` `1102 -> 983` (combined incl. `ball_owner`: `2396 -> 2065`, `-331`).
  - `phase_session.cpp`: `demo_rng` `0 -> 0`, `clock.remaining` `127 -> 127` (down from `149` pre-006), `ball_x/y` `354 -> 350` (combined incl. `ball_owner`: `800 -> 655`, `-145`).
- **Repository hygiene & privacy**: Zero loose `.obj`/`.o`/`.pdb`/`.exe` artifacts in the repo root; zero ROM/pack/RAM files in `engine/`, `docs/`, `tools/`, `platforms/`, or `examples/`. All `classic_agy_*` modules listed in `docs/AGY_READY_MODULES.md` are integrated (`Pending Integration: None`).

No AUDIT FIX required.

---

## Hardcoding baseline for Task 009+ audits (literal-comparison counts after Task 008)

Measured with regex counts on the verified Task008 sources. **Task009 must not increase these and should reduce `match_runtime.cpp` / `phase_session.cpp` counts** whenever legacy execution paths are replaced:

| File | `demo_rng ==/!= <literal>` | `clock.remaining ==/!= <n>` | `ball_x/ball_y ==/!= <n>` | Combined incl. `ball_owner` |
|---|---|---|---|---|
| `engine/src/match_runtime.cpp` | 164 | 447 | 976 | 2045 |
| `engine/src/phase_session.cpp` | 0 | 127 | 334 | 638 |

Report before/after counts for these two files in `docs/CLI_HANDOFF.md` for each task.
