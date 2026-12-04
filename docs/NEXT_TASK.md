# NEXT_TASK.md — Overnight Shift Pointer (maintained by Antigravity)

**Current task:** Offline Platform Sprint **Blocks 1–5 Complete** (Tasks 014, 016, offline 017–018, Arabic RTL UX, and Creator Studio launcher). **Up Next:** User review of Arabic RTL dialogue/UI/player-name table (`../Captain-Majid-analysis/qa-screenshots/task014-*.png`), future `16:9` custom tile design, online multiplayer specification (deferred per user), and Rebirth enhancements built on the shared Classic engine.

- **Offline Platform Sprint (Blocks 1–5 verified & pushed 2026-12-04)**: Clean MSVC Release (`build\task013-msvc-final`, `211/211` CTests in `57.54s`, SDL2 ON) and assertions-enabled Debug (`build\task013-debug-final`, `211/211` CTests in `114.72s`, SDL2 ON) plus Creator/Scene/Localization Python/Qt suite (`243/243` in `9.865s`) pass `100%`. Updated `captain-match-window.exe` (`SHA256: 19345E13F933AAA1834AD3A00A654D50305A113B4D79362C1A5362A393444185`) and `captain-classic-sdl.exe` (`SHA256: F8329608B596B8AF09A8533D14D4BA4DC7D7CDF1EECE4ACCD4D8A97482C9930C`). Added `classic_host_audio.hpp` (`60.0988 Hz` NMI timing + Win32 `waveOut`/`SDL_QueueAudio`), `classic_host_story.hpp` (trilingual RTL story cutscenes + triggers + Auto-Next/speed controls), `classic_host_offline_extras.hpp` (CRT/NTSC/LCD shaders, difficulty profiles, `F8` instant highlight rewind, halftime/full-time analytics, multi-slot saves, and optional `--frontend` shell), and `Open Creator Studio.cmd`. Excludes `16:9` tile expansion and online multiplayer per user request. Zero edits to `match_runtime.cpp`, `phase_session.cpp`, `phase_session.hpp`, or `practice_match.cpp`.

- **Task 013 (Gatekeeper verified & promoted 2026-12-04)**: Clean MSVC Release (`build\task013-msvc-final`, `211/211` CTests in `59.27s`, SDL2 ON) and assertions-enabled Debug (`build\task013-debug-final`, `211/211` CTests in `111.76s`) pass `100%`; `Play Classic Match.cmd` and `Review Classic Recording.cmd` promoted to `build\task013-msvc-final\captain-match-window.exe` (`SHA256: 580C638ECA66F3BB8AE0A0BEC99E93EF9F2328916336D15FF06DA4917121E83D`, `8 MiB` PE stack; `captain-classic-sdl.exe` `SHA256: A967DB99F51A329AC99B778C551310F0AE603A405A630586FEE78826CFD83EA`). Wired `ClassicSpritePackRenderer` (`--sprite-pack`, `--chr-rom`, `--camera fit|follow`, plus goalkeepers `0` and `11`) into both Win32 & SDL2 Classic hosts, Per-Monitor V2 DPI scaling + `Win32GdiCache` + `F2` runtime language cycle + halftime stats in Win32, true UTF-16/Arabic RTL GDI->texture text rendering + `boundary_restart->cursor624` aiming reticle in SDL2 (`gdi32`), `ClassicInputMap` (`--socd`) + XInput/`SDL_INIT_GAMECONTROLLER`, and `classic_match_minute` HUD clock formatting. Visual screenshots (`4:3` & `16:9`, Arabic RTL/EN/JA, CHR-ROM & vector) verified in `../Captain-Majid-analysis/qa-screenshots/`; historical `1,530`-step (`field-ai-brace-20261204.cmjpack`) and `826`-step (`field-ai-pipe-20261204.cmjpack`) `--watch --render-check` pass (`EXIT=0`). Zero new whitelists or `match_runtime.cpp`/`phase_session.cpp` edits.

- **Task 012 (Gatekeeper verified & promoted 2026-12-04)**: Clean MSVC Release (`build\task012-msvc-final`, `211/211` CTests, SDL2 ON) and Debug (`build\task012-debug-final`, `210/210` CTests) pass `100%`; `Play Classic Match.cmd` (`field-ai-pipe-20261204.cmjpack`, `CMJSHOT|`, `34,097` bytes, `SHA256: 4C0F6E3F6C85E1B34097560CA79589CF13776A7690A9B267CE73D7C94593539F`) and `Review Classic Recording.cmd` promoted (`SHA256: 5DB21756D4FA6B6537FCC73CC0AD9B54662A0A4B28C0110611EF58DD3C1DABE6`, `8 MiB` stack). All-34-stage 6502 differential matrix (`tools/check_all34_stages_original.py`) passes on both Release and Debug (`34/34` stages, `1,088/1,088` GK AI `team_id 3..36`, `340/340` outfield generic/named AI rows `35..199`, `748/748` special-shot lists, `544/544` corner AI + extended corner formations `8..9` via `28:$852E..$8538` and `28:$8571` actions `1..8`). `CMJSHOT{` re-export remains 100% byte-identical (`33,802` bytes); Win32/SDL2 `--first-match` on `CMJSHOT|` and `1,294`/`1,890` historical `--watch` pass (`EXIT=0`). Gatekeeper literal baselines unchanged (`match_runtime.cpp` = `1,220`, `phase_session.cpp` = `16`, zero new route/player/clock enums).

- **Task 011 (Gatekeeper verified & promoted 2026-12-04)**: Clean MSVC Release (`build\task011-msvc-final`, `210/210` CTests) and Debug (`build\task011-debug-final`, `209/209` CTests) pass `100%`; `Play Classic Match.cmd` and `Review Classic Recording.cmd` promoted (`SHA256: 17D8B78396074694E80FE23B539EBE2E7DC042843B3AC317E41B000F2A3B943A`, `8 MiB` stack). Legacy literal counts reduced `2045 -> 1220` (`match_runtime.cpp`, `-825`) and `638 -> 16` (`phase_session.cpp`, `-622` / `-97.5%`). Primary (`1,294`), Alternate (`1,890`), and `134/134` archived interval snapshots remain 100% byte-identical. `$0615` bit-128 active added-time, `classic_original_password` (`CMJPWD01`) campaign bridge, `classic_agy_tactics` 6502 swap/sub parity, and live Win32/SDL2 `classic_agy_match_flow` / `classic_agy_match_stats` wiring verified.

- **Task 010 (verified closeout 2026-12-04)**: Normal-input probes (`v6-r24`, `build/task010-msvc-dev`) completed `4/4` target seeds (`seed=1` 2-1 `4741` steps, `seed=2` 1-3 `4262` steps, `seed=3` unmodified `v6` 3-1 `4821` steps, `seed=4` 1-3 `4733` steps) through halftime and full-time to `match_result_pending (521)` (`EXIT=0`). End-to-end tied ET/PK harness (`audit_8m.exe`, `/STACK:8388608`) verified tied Half 2 -> ET1 -> ET2 (live added-time countdown) -> Original Penalty Shootout (5-pair + sudden-death `script 69`) -> `521` -> Stage 1 kickoff & Stage 33 campaign ending (`EXIT=0`, `CMJSESSION` + `CMJMATCH` roundtrips on every step). Promoted private all-34-stage `'{'` pack `..\Captain-Majid-analysis\field-ai-brace-20261204.cmjpack` (`33,802` bytes, `SHA256: 55C56671534E320B74CF8093B36A4184D760F8D37221F59E95A6A21A9FBDFCC1`). Clean MSVC Release (`build\task010-msvc-final`, `[581/581]`, `/STACK:8388608`) and assertions-enabled Debug (`build\task010-debug-final`, `[581/581]`, zero `NDEBUG`, `/STACK:8388608`) both pass `207/207` CTests (`203/207` sandboxed + `4/4` TCP/Win32 loopback unsandboxed), with `shot-content-tests`, `contact-prelude-tests`, and `keeper-position-provenance-tests` registered in `CMakeLists.txt` and `Makefile`. Gatekeeper literal baselines unchanged (`2045` / `638`); 6502 differential suites all `EXIT 0` (`check_direct_keeper_result_original.py --fail-on-known-gap` `36`+`14`, `v160`/`v184` `18/18`, `check_boundary_restart_original.py` `11,286/11,286`, `check_classic_opening_original.py` `19,248`, `check_general_pass_original.py` `3,748`, `check_field_encounter_original.py` `23,060`). Bounded provisional timing/presentation boundaries remain in `docs/CLI_HANDOFF.md`.
- Task009 is verified and promoted to matching `task009-msvc-final4` Play/Review launchers, Window SHA-256 `F6AE2F21CA4990EC13FE2E52430715ADAC3F1F22669A234CF55A3EECA351B8A7`, with explicit private U content. Clean Release131/131 and assertions-enabled Debug131/131, exact1294/1890 native recordings/playbacks,134 archived saves, both final native retargets, Win32/SDL and actual root CMD gates passed. Bounded original/helper and prepared-presentation limits remain in `docs/CLI_HANDOFF.md`; this is implementation verification, not a new Antigravity audit or complete-match claim. Preserve all Task010 prep and integrate every currently Pending module in `docs/AGY_READY_MODULES.md` at this boundary.
- Task008 is verified and promoted to matching `task008-msvc-final` Play/Review launchers, Window SHA-256 `92BAF70923938A4D08EE940B6E0D916D42C49943BE775B77DE6E074F8ED71F8C`. Clean Release115/115 and Debug115/115, exact1294/1890 native recordings/playbacks, final original comparisons, archived saves, historical replay compatibility, UI/SDL, privacy and actual root-launcher gates passed. See `docs/CLI_HANDOFF.md` for bounded evidence and remaining full-match limitations. This is implementation verification, not a new Antigravity audit claim.

**After Task 011:** continue nonstop with **Task 012 → 013 → 014 → 015 → 016 → 017 → 018 → 019 → 020 → 021 → 022** in `docs/OVERNIGHT_QUEUE.md` using the Expanded Multi-Agent Parallel & Cross-Task Pipelining Protocol (up to 6–8 concurrent non-colliding lanes). Check `docs/AGY_READY_MODULES.md` at each task boundary.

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
