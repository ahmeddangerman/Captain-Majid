# NEXT_TASK.md — Overnight Shift Pointer (maintained by Antigravity)

**Current task:** Task 009 in `docs/OVERNIGHT_QUEUE.md` (general special shots, special passes/dribbles, special defensive moves and special goalkeeper saves).
- Task008 is verified and promoted to matching `task008-msvc-final` Play/Review launchers, Window SHA-256 `92BAF70923938A4D08EE940B6E0D916D42C49943BE775B77DE6E074F8ED71F8C`. Clean Release115/115 and Debug115/115, exact1294/1890 native recordings/playbacks, final original comparisons, archived saves, historical replay compatibility, UI/SDL, privacy and actual root-launcher gates passed. See `docs/CLI_HANDOFF.md` for bounded evidence and remaining full-match limitations. This is implementation verification, not a new Antigravity audit claim.

**After Task 009:** continue nonstop with **Task 010 → 011 → 012 → 013 → 014 → 015** in `docs/OVERNIGHT_QUEUE.md` using the 4-Lane Multi-Agent Parallel & Cross-Task Pipelining Protocol. Check `docs/AGY_READY_MODULES.md` at each task boundary.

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
