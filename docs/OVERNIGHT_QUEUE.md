# OVERNIGHT_QUEUE.md — Autonomous Classic Engine Roadmap (Tasks 005–022)

**Operating Protocol for Codex CLI (All-In Continuous Multi-Agent Mode):**
1. Work continuously through **Task 005 → 006 → 007 → 008 → 009 → 010 → 011 → 012 → 013 → 014 → 015 → 016 → 017 → 018 → 019 → 020 → 021 → 022** without stopping to wait for human input between tasks.
2. **Expanded Multi-Agent Parallel & Cross-Task Pipelining Protocol (Up to 6–8 Concurrent Lanes Authorized):**
   - Run **6 to 8 specialized subagent lanes in parallel** (up to your configured thread cap) with **strict non-overlapping file ownership** so agents never collide on shared files (`match_runtime.cpp`, `phase_session.cpp`, `CMakeLists.txt`, `Makefile`, or active build dirs):
     - **Lane A1 — 6502 ROM Tracer (Current / Next Task +1):** Read-only on `engine/`; owns private `py65` traces in `../Captain-Majid-analysis` and Python differential verifiers in `tools/` for the active task and +1 task ahead.
     - **Lane A2 — Deep-Pipeline 6502 ROM Tracer (Tasks +2 / +3 Ahead):** Runs in parallel on future ROM domains (e.g., Task 010 PK/XP, Task 011 password, Task 012 34-stage tables, Task 014 Bank-12 sound triggers, Task 016 story scripts) in separate private analysis subfolders.
     - **Lane B1 — Current-Task Pure C++17 Kernel Author:** Implements isolated pure headers/sources + unit tests for the active task with zero route hardcoding.
     - **Lane B2 — Lookahead Pure C++17 Module Author (Disjoint New Files Only):** Pre-builds isolated pure modules + unit tests for upcoming tasks (e.g., audio mixer, shader preset loader, difficulty profiles, netcode framing, story script runner) in strictly new files without touching `CMakeLists.txt`, `Makefile`, or shared runtime files until the coordinator wires them.
     - **Lane C — Single-Writer Coordinator (Runtime, Save/Codec, Build Files & Client Wiring):** The **only** lane allowed to edit shared core/client/build files (`match_runtime.cpp`, `phase_session.cpp`, `match_save.cpp`, `match_client.cpp`, `match_window_win32.cpp`, `classic_window_sdl.cpp`, `CMakeLists.txt`, `Makefile`) and delete legacy whitelists.
     - **Lane D1 & D2 — Parallel QA, Differential Verification & Gatekeeper Lanes:** Run isolated Python 6502 differential suites, hardcoding/privacy audits, launcher checks, and clean MSVC `Release` + `Debug` builds (using distinct `build/` directories per build so Ninja/MSVC never lock each other), updating `docs/CLI_HANDOFF.md`, `docs/WORK_LOG.md`, and `docs/PORT_STATUS.md`.
3. Before starting each task:
   - Re-read `docs/NEXT_TASK.md` and `docs/AGY_READY_MODULES.md`! If Antigravity posted an **AUDIT FIX** or updated task spec in `docs/NEXT_TASK.md`, execute that first.
   - Wire any **Pending Integration** modules in `docs/AGY_READY_MODULES.md` into `CMakeLists.txt` and `Makefile`, and move them to **Integrated** upon verification.
   - For **Tasks 011–015**, Antigravity explicitly authorizes Codex to wire, extend, and ROM-verify the already-integrated `classic_agy_*` modules (`Pending Integration` is currently `None`).
4. Strict Rules (`AGENTS.md` + `GEMINI.md` — non-negotiable on every task):
   - **100% Pure Classic Gameplay Engine** (Rebirth shares the Classic engine starting in Task 015; freeze all new gameplay features on legacy `PracticeMatch`, touching `practice_loopback_host.py` / `check_practice_window.py` only for the Task 015 `WinError 10053` fix).
   - **ZERO new single-route hardcoding**: never add coordinate, clock, ball-owner, XP-array, or `demo_rng == ...` whitelists, and never add single-route `FieldSessionPhase` enums (`route1_*`, `sampled_*`, `player*_*`, `clock*_*`). Net hardcoded clauses in `match_runtime.cpp` and `phase_session.cpp` must **never increase** and must decrease whenever legacy paths are replaced.
   - **Original 6502 Provenance**: back every new Classic rule with controlled original 6502 CPU comparisons against the approved Japanese ROM in `../Captain-Majid-analysis` (never commit ROMs/packs/RAM dumps). Keep `original_backed` vs `provisional_demo` boundaries explicit and preserve atomic errors and backward-compatible `CMJMATCH`/`CMJSESSION` readers.
   - **Full Gate Verification on Every Task**: clean MSVC `Release` build (`8 MiB` PE stack) passing 100% of registered CTest checks, assertions-enabled `Debug` runtime + new suite checks, primary (`1,294` inputs) & alternate (`1,890` inputs) window regressions byte-identical, promote matching `Play Classic Match.cmd` & `Review Classic Recording.cmd`, and log honest counts/boundaries in `docs/CLI_HANDOFF.md`, `docs/WORK_LOG.md`, and `docs/PORT_STATUS.md` before immediately starting the next task!

---

## Task 005 — Bank-12 Wait/Sound-RAM Provenance, End-to-End Area-Shot→Keeper Integration & General Opening Kickoff
Execute the full specification in `docs/NEXT_TASK.md` (Part A: bank-12 sound-RAM / 20-frame scheduler wait 6502 trace & `classic_wait_scheduler` verification; Part B: contiguous end-to-end opponent area-shot → continuation/terminal → general keeper → keeper outcome integration; Part C: unlock general opening kickoff in `phase_session.cpp:1450` + `classic_roster_setup.cpp` across all campaigns `0..2` / stages `0..33` / `180` & `210` clocks, and verify `classic_special_moves` against ROM move/energy tables). Also wire `classic_penalty_session` and `classic_campaign` from `docs/AGY_READY_MODULES.md`.

---

## Task 006 — General Open-Field Pass, One-Two & Interception De-Hardcoding (`match_runtime.cpp` & `phase_session.cpp`)
1. **Trace Original 6502 Open-Field Pass & One-Two Execution (Home & Away)**:
   - Trace bank 26 / bank 28 / bank 30 open-field ordinary pass (`action == 1`) and one-two (`action == 3`) preparation, defender flight accumulation, `pass_flight_comparison` vs `one_two_flight_comparison`, interception (`result 2` / `result 3`), deflected/free-pass loose-ball race (`recipient == 255`), and recipient reception across general coordinates, owners (`1..10`, `12..21`), and clocks.
2. **Eliminate Coordinate / `demo_rng` Whitelists in Pass & Free-Pass Handlers**:
   - Replace the hardcoded `(ball_owner, ball_x, ball_y, clock, demo_rng)` clauses in `resolve_pass_flight_contact`, `resolve_free_pass_arrival`, and ordinary pass reception (`match_runtime.cpp:256-403` & `4080-4106`) and corresponding cursor/residue locks in `phase_session.cpp` with general 6502-verified rules + controlled CPU differential tests.

---

## Task 007 — General Open-Field Dribble, Tackle/Block Encounters & Human/AI Action Menus
1. **Trace Original 6502 Field Encounter Loop (`field_contact_pending` → Defender Sequence)**:
   - Trace bank 26 / bank 28 open-field carrier vs 1..5 selected defenders (`dribble` vs `tackle`/`intercept`/`block`, foul/free-kick checks if triggered, stamina & XP rewards, knockback `status`, and ball recovery/steal) for both home carrier (`side == 0`, AI defenders) and away carrier (`side == 11`, human defensive menu!).
2. **Unblock `field_contact_pending` for `side == 11` & Generalize Dribble/Tackle Runtime**:
   - Currently `match_runtime.cpp:4136` rejects `field_contact_pending && side == 11` with `UnsupportedCapability::defensive_prompt` unless matching a narrow route! Implement general human defensive prompt + AI carrier choice (dribble/pass/one-two/shot) backed by 6502 CPU comparisons so opposing possession in open field is freely playable anywhere on the pitch.

---

## Task 008 — General Corner Kicks, Goal Kicks, Throw-Ins & Goal-Area Restart Menus
1. **Trace Original 6502 Boundary Restarts (`$911C` Throw-In, `$92EE` Corner, `$955E` Goal Kick)**:
   - Trace taker selection, `place_restart_formation`, human restart target/tactics chooser vs AI restart target selection, clock pause/resume, and delivery into goal-area or open-field flight for both `side == 0` and `side == 11`.
2. **Replace Single-Corner Coordinate Whitelists (`player21_corner_*` / `match_runtime.cpp:1858`)**:
   - Replace the four-coordinate corner whitelist in `match_runtime.cpp:1858` and `phase_session.cpp:550-565` with general 6502-verified corner, goal-kick, and throw-in session/runtime transitions so out-of-bounds balls anywhere on all four touchlines/goal lines restart and play cleanly.

---

## Task 009 — General Special Shots, Special Passes/Dribbles & Special Goalkeeper Saves
1. **Trace Original 6502 Named-Player Special Moves & Special Keeper Saves**:
   - Trace bank 26 / bank 28 special shot (`subtype >= 3`, ground vs aerial volley/overhead in penalty area), special dribble/pass/tackle/block/intercept (`classic_special_moves`), special ball flight speed/deflection knockback (`result 1` defender blow-away), and named goalkeeper special saves (`action == 2` / special subtype).
2. **Integrate General Special Moves into Pure Session & Runtime**:
   - Connect `classic_special_moves` chooser + 6502-verified special comparison/flight/keeper rules into `captain_core` with controlled original CPU differential tests across Tsubasa, Hyuga, Misugi (`type 32` stamina rule), Wakabayashi/Wakashimazu, and rival aces.

---

## Task 010 — Complete Playable Classic Match Loop (Kickoff → Halftime → Extra Time / Penalty Shootout → Result & Campaign Advance)
1. **Trace Original Bank-26 `$95F5+` Penalty Shootout Kicks & Bank-0 Post-Match Result / Level-Up**:
   - Verify `classic_penalty_session` and `classic_campaign` against original 6502 PK kick comparisons and post-match XP-to-level promotion tables; replace `evaluate_provisional_penalty_duel` with the exact ROM-backed comparison table.
2. **End-to-End Multi-Period Playable Classic Match Verification**:
   - Wire full match progression in `match_runtime.cpp` / `match_client.cpp` (with explicit `MatchTimingMode::provisional_demo` provenance for live play while keeping `original_backed` strict) so a player can launch `Play Classic Match.cmd` and play a complete match from opening kickoff through 1st half, halftime stamina recovery, 2nd half, extra time / PK shootout (if tied), match result summary, and next-stage campaign roster/level carryover—backed by automated full-match headless and Win32 integration tests!

---

## Phase 2 — All-In Heavy Sprint (Tasks 011–015)

### Task 011 — Zero-Whitelist Legacy Purge & Live Campaign/Tactics/Password Wiring
1. **Eliminate Remaining Route-Locked Whitelists (`match_runtime.cpp` & `phase_session.cpp`)**:
   - Trace and replace remaining legacy coordinate/clock/`demo_rng` guards (including active `0x615` bit-128 added-time clock continuation and the `phase 520 / clock 113` wait boundary) with general 6502-backed rules while keeping the `1,294` primary and `1,890` alternate replay baselines 100% byte-identical. Report dramatic net reduction in literal-comparison metrics.
2. **Wire Live Campaign Flow, Halftime Tactics, Match Stats & ROM-Verified Passwords**:
   - Wire `classic_agy_match_flow`, `classic_agy_match_stats`, and `classic_agy_tactics` (halftime formations, substitutions, captain/role toggles) into live Classic gameplay.
   - Trace Bank-0 NES hiragana password encoding/decoding in the original ROM and verify/align `classic_agy_password` against 6502 CPU comparisons so genuine campaign save passwords round-trip cleanly.

---

### Task 012 — Full 34-Stage Content Pack Pipeline & Multi-Fixture Differential Matrix
1. **Lift the Single-Fixture (`team3`) Exporter Limit**:
   - Generalize `tools/export_shot_content.py` and `engine/src/shot_content.cpp` (preserving backward-compatible loading of existing packs) to export all **34 campaign stages**, all teams/rosters, named player stats/curves, special moves, goalkeeper profiles, and AI tables into a versioned private pack in `../Captain-Majid-analysis`.
2. **All-34-Stage 6502 Differential Verification**:
   - Run automated original-vs-native verification across all 34 fixtures (Sao Paulo/Brazil, Japan Youth, World Youth, Brazil Final), covering kickoff setup, level scaling, special move eligibility, goalkeeper overrides (including team-5 story override), substitutions, and halftime recovery.

---

### Task 013 — Native Classic Sprites/CHR Renderer, Live Trilingual AR(RTL)/EN/JA UI & Win32/SDL2 Polish
1. **Replaceable CHR / Sprite-Pack Renderer (No More Circle/Rectangle-Only Classic)**:
   - Wire `chr_tile` (decoding private ROM CHR graphics on demand without committing ROM data) plus an external **PNG sprite-pack override directory** so Classic renders authentic pitch, players, menus, and action cards while supporting custom HD/Rebirth graphics packs.
2. **Live Trilingual AR (RTL) / EN / JA Classic UI, Clock, Stats & Input/Gamepad**:
   - Wire `classic_localization`, `classic_agy_match_clock_view`, `classic_agy_match_stats`, and `classic_agy_input_map` (physical scan codes + SOCD cleaning + XInput gamepad) into **both `captain-match-window` (Win32) and `captain-classic-sdl` (SDL2)**.
3. **Resolve `AUDIT.md` Frontend Technical Debt**:
   - Fix `captain-classic-sdl` stranding at phase `518`, fix SDL2/Win32 frame-pacing drift (`next += tick_period` with stall clamping), add Win32 DPI awareness (`SetProcessDpiAwarenessContext`), and eliminate per-frame GDI font/backbuffer churn with RAII caching.

---

### Task 014 — Authentic 60 Hz NMI Scheduler & Pluggable Classic Audio Engine
1. **Bank-12 Sound Trigger Provenance & 60.0988 Hz Frame Accumulator**:
   - Trace Bank-12 BGM/SFX trigger IDs and `$0700..$07FF` sound-RAM timing boundaries; upgrade Win32/SDL2 Classic loop pacing from 20 Hz (`SetTimer(50ms)`) to a true 60.0988 Hz fixed-step accumulator connected to `classic_wait_scheduler` (keeping `original_backed` vs `provisional_demo` explicit and honest).
2. **Pluggable Classic Audio Backend (Authentic NES APU Synth + Replaceable OGG/WAV Packs)**:
   - Implement a non-blocking audio mixer/backend (WASAPI on Windows / SDL2 audio queue) wired to Classic match events (kickoff, dribble/chase BGM, duel/special triggers, goal fanfare, whistle, menu blips) that supports both authentic synthesized NES audio and user-replaceable custom soundtrack packs per track ID, with headless `--no-audio` safety for CTest.

---

### Task 015 — Classic Online Multiplayer Foundation & Rebirth Mode Convergence Layer
1. **Deterministic Classic Online Netcode (`classic_net_session`) & `WinError 10053` Fix**:
   - Build a deterministic lockstep/rollback-ready multiplayer session layer over TCP/UDP relay supporting **invite match codes**, **random matchmaking queue**, and spectator/extra-participant hooks, verified with automated 2-client loopback full-match sync tests (zero desync across full match).
   - Fix the `WinError 10053` socket teardown race in `tools/practice_loopback_host.py` / `engine/tests/check_practice_window.py` without adding new `PracticeMatch` gameplay features.
2. **Rebirth Mode Convergence Layer on Classic Engine (`classic_rebirth_ruleset`)**:
   - Introduce a clean, optional Rebirth ruleset/mod layer running directly on top of the **Classic simulation engine** (custom team/stat overrides, optional modern QoL toggles, custom sprite/music pack bindings) with strict separation so Classic Mode stays 100% faithful by default.

---

## Phase 3 — Full Product Polish, Modding, Shaders, Online Release & Multi-Platform (Tasks 016–022)

### Task 016 — Classic Cutscene/Story Script Interpreter & Expandable Trilingual Dialogue Engine
1. **Trace Original 6502 Cutscene & Mid-Match Story Triggers**:
   - Trace pre-match intros, mid-match scripted triggers (including special-18, keeper/story overrides, and halftime story beats), and post-match event hooks in private `../Captain-Majid-analysis` (keeping all ROM-derived scripts/text tables strictly private).
2. **Native Data-Driven Story & Expandable Dialogue System (`classic_story_script`)**:
   - Implement a native cutscene/dialogue runner decoupled from NES text-length limits, supporting fresh **Arabic (RTL with joined letter shaping + mixed Arabic/Latin/digits), English, and Japanese** catalogs with clean skip/fast-forward controls and full save/replay safety (strict `original_backed` vs `provisional_demo` provenance preserved).

---

### Task 017 — Configurable GPU Shader Pipeline & Aspect-Neutral 4:3 / 16:9 Presentation
1. **Configurable Post-Processing Shader Pipeline (RetroArch/ReShade-Inspired)**:
   - Implement an optional, zero-gameplay-impact shader pipeline (OpenGL/GLSL in SDL2 and/or D3D11/HLSL on Win32) with built-in presets (crisp integer pixel scaling, CRT scanlines/phosphor mask, subtle NTSC/color grade) plus external user shader preset loading and live toggle/fallback to software rendering for headless CTest.
2. **True 4:3 & 16:9 Layouts with Byte-Identical Gameplay Proof**:
   - Support both `4:3` and `16:9` aspect layouts across Classic and Rebirth modes; add automated replay verification proving identical inputs produce byte-identical pass distance, defender reach, timing, and final saves in both `4:3` and `16:9`.

---

### Task 018 — Difficulty Modes (`Original` / `Story` / `Hard`), PC QoL Suite & Full Front-End Shell
1. **Explicit Difficulty Profiles (`Original`, `Story`, `Hard`)**:
   - Implement explicit, clearly labeled difficulty modes in both Classic and Rebirth (`Original` = 100% ROM-faithful reference default with unchanged regression baselines; `Story` = approachable stamina/AI curve; `Hard` = elevated rival pressure/AI aggressiveness), persisted in saves/headers so online and replay checks enforce exact ruleset agreement.
2. **Complete Front-End Menus & PC Quality-of-Life Settings**:
   - Build the full player-facing menu flow: Title Screen, New Campaign / Continue (save slots + ROM-verified NES hiragana password entry), Exhibition / Quick Match (any of the 34 teams), Replay Theater, and persistent PC QoL Settings (EN/AR/JA language switch, key & XInput/SDL gamepad remapping, audio volume mixer, fast-forward/animation-skip toggles, shader preset, and `4:3`/`16:9` toggle).

---

### Task 019 — Rebirth Producer Editor & Live Modding Workflow on the Classic Engine
1. **Converge `rebirth_editor.py`, `scene_editor.py` & `lineup_editor.py` onto `classic_rebirth_ruleset`**:
   - Upgrade the desktop editors to author, validate, and hot-preview **Classic-engine Rebirth mods** (custom rules/stat modifiers, custom objectives & rewards with Arabic RTL descriptions, custom lineups, PNG sprite-pack overrides, and custom audio track bindings) directly in the native Classic client while preserving existing Practice-editor regression tests non-destructively.
2. **End-to-End Live Draft & Exportable Mod Pack Proof**:
   - Automate the full owner workflow: adjust a rule/objective and Arabic RTL description, launch an unsaved draft immediately on the Classic engine, verify zero premature awards and exact one-time award on target completion, and export a standalone mod folder that loads/unloads cleanly without modifying executables or ROMs.

---

### Task 020 — Production Invited Online Play, Random Matchmaking & Multi-Participant Sessions (3+ Players)
1. **Invited 2-Player Full-Match Lobby & Random Matchmaking Relay**:
   - Expand `classic_net_session` and the relay host into a complete online play flow: invite-code host/join UI, random matchmaking queue with automatic version/difficulty/ruleset/mod handshake, clear connection/disconnect/reconnect recovery UX, and input-delay/desync diagnostics.
2. **Multi-Participant Architecture (Shared-Team Co-Op & Live Spectators)**:
   - Implement clean participant-to-team/role assignment decoupled from footballer state so sessions support **2 players (1v1)**, **spectator slots**, and **multi-player shared-team co-op hooks**, verified by automated multi-client loopback full-match sync tests (2-player invited, random queue, 3+ participant sync, and controlled disconnect/reconnect — zero desync).

---

### Task 021 — Cross-Platform Qualification (Linux, macOS & Android Touch/Mobile Client)
1. **Linux & macOS Build/Test Qualification**:
   - Audit and harden Linux CMake/Make builds (resolving any GCC warnings or ICE workarounds cleanly, verifying headless + SDL2 Classic + online loopback suites) and validate macOS build/packaging scripts.
2. **Android Classic SDL2 + Touch Controls + RTL Text**:
   - Wire the Classic SDL2 engine into `platforms/android` with responsive virtual D-pad + A/B/Menu touch controls, joined RTL Arabic text rendering (`StaticLayout`), persistent mobile saves, and automated build/smoke checks (never claiming on-device qualification without explicit hardware execution).

---

### Task 022 — Release Packaging, Sample Mod/Art/Audio/Shader Kit & Final Release Candidate Gate
1. **Self-Contained Sample Enhancement Kit (Zero ROM Data)**:
   - Create an original, permissively licensed sample mod pack + sample replacement sprite set + sample replacement audio pack + sample shader preset under `examples/` that can be installed, enabled, and removed at runtime without modifying the game executable or any private ROM files.
2. **Windows/Linux Release Packaging & End-to-End RC Gate**:
   - Build clean portable release packaging scripts for Windows and Linux, update player-facing docs (`docs/PLAYABLE_DEMO.md`, `docs/ROADMAP.md`), and execute a full Release Candidate verification across Classic (`Original`/`Story`/`Hard`), Rebirth mod draft, trilingual EN/AR(RTL)/JA UI, `4:3` & `16:9` replay identity, audio/shaders, online full-match sync, and zero private-data/credential leakage.
