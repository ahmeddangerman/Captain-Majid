# Captain Tsubasa Port — Baseline Engineering Audit (`F:\Captain Tsubasa`)

**Date:** 2026-11-30  
**Scope:** Read-only repository audit of `F:\Captain Tsubasa` (`captain_core` C++17 engine, Win32/SDL2/Libretro clients, Android target, and Python tools/editors).  
**Live Non-Destructive Test Verification (`build/qa-classic-windows-randomfresh-final-20261130`):**
- Headless C++17 unit/comparison test binaries: **59 / 59 passed (`0 failed`)**
- Non-socket Python CLI / 6502 oracle checks: **13 / 13 passed (`0 failed`)**
- Python AST syntax check across `tools/` and `engine/tests/`: **277 / 277 parsed cleanly**

---

## 1. Engine, Architecture & Port Structure

### 1.1 Dual-Engine Reality Inside `captain_core`
The static C++17 library `captain_core` (`CMakeLists.txt:4-38`, `Makefile:4-49`) currently compiles **two separate football engines** that share zero gameplay state, physics, stats, or rules (sharing only `ClientButtons` in `engine/include/captain/match_client.hpp:5-19` and `PassOutcome` in `engine/include/captain/pass_outcome.hpp`):

1. **Classic Reconstruction Engine** (`engine/src/match_runtime.cpp`, `phase_session.cpp`, `control_tick.cpp`, `shot_content.cpp`, etc.):
   - Byte-exact C++17 reconstruction of *Captain Tsubasa Vol. II: Super Striker* (NES MMC3) subroutines.
   - Requires private ROM-derived packs in `../Captain-Majid-analysis` (`.cmjpack`, `.cmjpdist`, `.cmjball`).
   - Currently an early, route-guarded state machine halting at `phase 520 / clock 113`.
2. **Practice / Rebirth Prototype Engine** (`engine/src/practice_match.cpp`, `practice_run.cpp`, `rebirth_scenario.cpp`):
   - Standalone, ROM-free 2D real-time grid soccer game (`160x96` grid, `20` ticks/sec, Euclidean proximity tackles/intercepts, 3-lane shooting).
   - **Architectural Drift Warning**: Authoring tools (`rebirth_editor.py`, `scene_editor.py`) currently target `PracticeMatch` rather than the Classic engine. Per owner direction, **Classic Mode must be completed intact first, and Rebirth Mode must ultimately run on the same Classic engine and shared assets**—not as a separate arcade minigame.

### 1.2 Executable Targets & Entry Points
- **C++ GUI & Reference Frontends**:
  - `captain-match-window` — `WinMain` at `engine/src/match_window_win32.cpp:861-1178` (Win32 GDI + XInput + Winsock2 flagship client for both Classic and Practice/Rebirth).
  - `captain-classic-sdl` — `main` at `engine/src/classic_window_sdl.cpp:441-455` (SDL2 Classic development/replay window).
  - `captain-practice-sdl` — `main` at `engine/src/practice_window_sdl.cpp:853-888` (SDL2 Practice client for Desktop, macOS bundle, and Android `libmain.so` via `platforms/android/app/src/main/java/org/captainmajid/practice/MatchActivity.java:1-67`).
  - `captain-reference` — `main` at `engine/src/reference_window_sdl.cpp:197-397` (SDL2 frontend loading external Libretro NES core + ROM via `engine/third_party/libretro/libretro.h`).
  - `captain-shot-scene` — `main` at `engine/src/shot_scene_view.cpp:122-220` (SDL2 isolated shot viewer).
- **C++ CLI Laboratories**:
  - `captain-match-lab` (`engine/src/match_lab.cpp:235-356`), `captain-prototype` (`engine/src/main.cpp:86-111`), `captain-shot-lab` (`engine/src/shot_lab.cpp:111-168`), `captain-field-lab` (`engine/src/field_lab.cpp:81-163`), `captain-phase-session` (`engine/src/phase_session_lab.cpp:1184-2914`).
- **Python Desktop Tools & Network Relay**:
  - `tools/rebirth_editor.py:571-592`, `tools/scene_editor.py:714-735`, `tools/scene_preview.py:409-432`, `tools/lineup_editor.py:153-210` (dialog module), `tools/practice_loopback_host.py:237-295`.

### 1.3 Data Pipeline Truth Matrix (Loaded vs. Placeholder vs. Emulated)

| Domain | Native Classic Engine | Native Practice / Rebirth | `captain-reference` (Libretro) |
| :--- | :--- | :--- | :--- |
| **Stats, Curves, Skills, AI & Formations** | **Loaded from ROM packs**: `.cmjpack` (`CMJSHOT1..l`, `shot_content.cpp:59-394`), `.cmjpdist` (`pass_distance.cpp:24-31`), `.cmjball` (`ball_velocity.cpp:15-27`). | Hardcoded C++ constants (`practice_match.cpp:14-62`) + `.txt` lineups. | Full 6502 ROM execution. |
| **Sprites, Tilemaps & Shaders** | **None loaded** (`export_shot_content.py:425` excludes graphics; `Sprites/*.png` & `extract_chr.py` unused by C++). **100% GDI/SDL circles & rectangles**. Zero shader pipeline. | **100% GDI/SDL circles & rectangles** (`scene_preview.py` can display custom scene PNGs). | Emulated NES PPU framebuffer (`reference_window_sdl.cpp:71-93`). |
| **Audio (Music & SFX)** | **100% silent** (no audio API initialized). | **100% silent** (no audio API initialized). | Emulated NES APU via `SDL_QueueAudio` (`reference_window_sdl.cpp:287-292`). |
| **Text & Localization** | Hardcoded English developer labels (`match_window_win32.cpp:205-219`). `extract_dialogue.py` / `extract_dictionary.py` output offline JSON only. | Fresh EN / AR (RTL) / JA strings (`practice_view.cpp:11-100`, GDI `Segoe UI` / PangoCairo / Android `StaticLayout`). | Emulated NES nametable tiles. |

---

## 2. Gameplay Systems & Port Fidelity

### 2.1 Verified Classic Subroutines
Isolated C++ kernels match controlled 6502 ROM traces with high byte-level accuracy:
- **Movement & Control**: `8.8` subpixel movement clamped to `X: 48..207, Y: 80..175` across 240 `8x8` cells (`player_movement.cpp:7-78`); `5x3` ball-region target lookup (`field_targets.cpp:12-51`); 11-poll `decision_timer` (`10 -> 0`) carrier step (`control_input.cpp:1236-1281`); `advance_control_travel` (`control_travel.cpp:7-15`); control-tick clock + passive stamina regen (`+1` Misugi type `32`, `+2` others; dribble `-5` Misugi, `-3` others; `control_tick.cpp:146-161`).
- **Pass, Contact, Shot & Goalkeeper Math**: Chebyshev defender selection (`defender_selection.cpp:8-96`), cycle-exact pass distance (`pass_distance_cpu.cpp:36-89`) and quarter-wave velocity (`ball_velocity_cpu.cpp:18-69`), `standard_skill_index` & `calculate_action_power` (`shot_power.cpp:4-22`), `(incoming_power * 64) / strength` contact (`defender_contact.cpp:21-56`), `(incoming_power * 192) / strength` + timer/fatigue goalkeeper saves (`goalkeeper.cpp:4-18`), team-5 story override (`keeper_state.cpp:4-12`), Misugi `+50%` stamina penalty (`energy.cpp:10-13`), original `$AFC2` XP high-byte truncation quirk (`experience.cpp:23-25`), and cycle-exact NES RNG (`reference_random_cpu.cpp:4-30`).

### 2.2 Major Fidelity Gaps & Playability Blockers in Classic
1. **Pervasive Single-Route Coordinate / Clock / `demo_rng` Locks (`engine/src/match_runtime.cpp`)**:
   - `step_match` (`4,152` lines) and `FieldSessionPhase` (`521` enum values in `engine/include/captain/phase_session.hpp:9-146`) lock execution to exact recorded trajectories and 32-bit xorshift `demo_rng` hashes (e.g., `lines 1887-1897`, `1910-1965`, `2005-2008`, `2054-2115`). Any player deviation triggers `UnsupportedCapability`.
2. **Provisional Xorshift RNG vs. Sound-RAM NES RNG (`phase 520` Blocker)**:
   - Live Classic uses `advance_demo_random` (`match_runtime.cpp:220-224`) because the NES NMI scheduler and Bank 12 sound RAM (`$0700..$07FF`, sampled by `advance_runtime_random` in `runtime_random.cpp:19-24`) are unmodeled. Play halts unconditionally at `route1_defender_wait_pending` (`phase 520`, `match_runtime.cpp:2046`).
3. **Goalkeeper Coordinate Whitelist & Field Overloading**:
   - `supports_tracked_home_keeper_y` (`match_runtime.cpp:55-171`, `4147-4149`) clears `home_keeper_y` outside a 115-line coordinate/clock whitelist; `keeper_save_session.cpp:45` overloads `keepers[0].penalty_duration` to store keeper X.
4. **Unimplemented Special Moves & Cutscene Script Interpreter**:
   - Special defensive move choosers throw `std::invalid_argument` (`action_menu.cpp:189-190`, `ai_action_candidate.cpp:225, 233`).
   - `client_input()` (`match_client.cpp:81-123`) auto-synthesizes `presentation_complete` in 1 step; phases `518`/`519` draw placeholder text banners on Win32 (`match_window_win32.cpp:267-272`) and **strand `captain-classic-sdl` permanently at phase 518** (`classic_window_sdl.cpp:414`).
5. **Single-Fixture (`level == 0`) Lock & Missing Full-Time / Campaign**:
   - `create_first_match` (`match_runtime.cpp:697-717`) and `initialize_first_match_roster` (`control_tick.cpp:177-179`) restrict Classic to team 3 at level 0. Halftime is locked to two exact coordinates (`match_runtime.cpp:1820-1858`), with zero full-time whistle, penalty shootout, result screen, level-up application, story scripts, or NES hiragana password support.

---

## 3. Technical & Target-Platform Risks

- **Frame-Rate & Scheduler Drift**:
  - Win32 Classic runs `SetTimer` at `50 ms` (**20 Hz** vs. 60.0988 Hz NES NMI; `match_window_win32.cpp:673-678, 819`) without `timeBeginPeriod(1)` or a catch-up accumulator.
  - `classic_window_sdl.cpp:406, 410` sets `next = Clock::now() + tick_period` instead of `next += tick_period`, accumulating positive frame drift.
  - `reference_window_sdl.cpp:360-363` lacks post-stall clamping on `next += duration` and lacks `SDL_GetQueuedAudioSize` feedback for `SDL_QueueAudio` (`lines 95-101`).
- **DPI, Scaling, GDI Churn & SDL UTF-8**:
  - Zero Win32 DPI awareness (`SetProcessDpiAwarenessContext` absent); hardcoded `16x39` window border chrome when `--aspect` is omitted (`match_window_win32.cpp:1156`).
  - Unconditional per-tick `InvalidateRect` (`match_window_win32.cpp:821`) recreates backbuffer bitmaps and `CreateFontW` handles every frame without RAII exception guards (`lines 172-190, 826-852`).
  - `practice_window_sdl.cpp:375, 490` widens UTF-8 strings via `std::wstring(error.begin(), error.end())` and drops live pass-outcome banners (`line 449`).
- **Input & Networking (`WinError 10053` Root Cause)**:
  - `ClientButtons` (`match_client.cpp:49-52`) lacks SOCD cleaning (`Left + Right = 3u`); Win32/SDL bind virtual keys (`'Z'`, `'X'`, `'W'`, `'A'`, `'S'`, `'D'`) instead of scan codes (`match_window_win32.cpp:588-594`, `practice_input_sdl.hpp:203-235`); Classic has zero gamepad support.
  - **`WinError 10053` (`WSAECONNABORTED`)**: In `engine/tests/check_practice_window.py:537-560`, `home` runs outside the inner `PracticeRelay` and `connect(... "captain-match-lab.exe")` blocks; `PracticeRelay.shutdown()` (`tools/practice_loopback_host.py:141-143`) leaves `PlayerConnection` daemon sockets open while `home` polls `engine` during socket close, triggering a Winsock TCP RST in `Adapter._serve` (`tools/check_replica_sync.py:75-87`).
- **Serialization Sprawl & Broken Paths**:
  - `CMJSESSION` (`phase_session_io.cpp:24, 469`) has ~86 versions with a non-composable 12-branch ternary writer and no standalone CRC; `CMJMATCH` (`match_save.cpp:60-273`, v19) embeds 213 lines of route-specific validation; `write_reference_save` (`reference_save.cpp:15-60`) leaves `<path>.tmp` behind on write/rename failure, blocking future saves.
  - **Broken Replay Launcher**: `Review Classic Recording.cmd:3` points to `build\classic-replay-20261125\captain-match-window.exe`, which cannot load `v19` saves or phases `499..520` produced by `Play Classic Match.cmd:3`.
  - `tools/scene_editor.py:722-724` hardcodes `"captain-match-window.exe"` on non-Windows platforms; `shot_scene_view.cpp:139, 165` fails on non-ASCII Windows paths.

---

## 4. Code Health & Subsystem Inventory

### 4.1 Structural Health
- **First-party `TODO`/`FIXME`/`HACK` count**: `0` (unsupported paths return `UnsupportedCapability`).
- **Stack-Overflow Hazard**: `MatchRuntimeState` (~5 KB) is passed/returned by value in `step_match` (`match_runtime.cpp:4145`). `match-runtime-tests` needed `/STACK:8388608` (`CMakeLists.txt:159-165`) plus a worker-thread workaround (`match_runtime_tests.cpp:7145-7149`), while `captain-match-window` still links with the default 1 MiB stack.
- **Unwired Helpers in `captain_core`**: `invalidate_unmodeled_random_frame_inputs` (`runtime_random.cpp:3-8`), `opponent_area_shot_skips_defender` & `compare_opponent_area_shot_defender` (`area_ai_session.cpp:404-419`), `ObservedFieldRoundCursor` (`control_tick.cpp:851-871`), and `MatchStepResult::events`.
- **Workspace Clutter**: 60 loose `.obj` files (~53.8 MB) and `clock119-player9-flight-integrated.exe` (`3.17 MB`) sit in the repo root; `.gitignore` lacks `*.obj`, `*.o`, `*.exe`, `*.pdb`, `/build-demo/`, and `/Custom Tools from Ahmed/`.

### 4.2 Subsystem Status Summary
- **[Complete & Playable]**: Practice/Rebirth 2D prototype (`practice_match.cpp`), PySide6 editors (`rebirth_editor.py`, `scene_editor.py`, `lineup_editor.py`), Libretro reference host (`reference_window_sdl.cpp`), isolated Classic math/contact/keeper/RNG kernels (`shot_power.cpp`, `defender_contact.cpp`, `goalkeeper.cpp`, `reference_random_cpu.cpp`).
- **[Partially Implemented]**: `.cmjpack` content pipeline (`shot_content.cpp`), Classic live `step_match` runtime (`match_runtime.cpp`, route-locked to `phase 520`), `CMJMATCH` save/replay (`match_save.cpp`), Practice LAN TCP loopback (`practice_loopback.cpp`), SDL/macOS/Android targets.
- **[Missing / Stubbed]**: Classic NMI/frame scheduler & sound-RAM RNG parity, general unscripted Classic match flow (halftime -> full-time -> result), special-move choosers & animations, cutscene script interpreter, native sprite/tilemap/shader renderer, native audio engine, Classic AR(RTL)/EN/JA localization, multi-team/level-up campaign, NES password system, Rebirth rules layered onto the Classic engine.

---

## 5. Prioritized Engineering Backlog (Top 5)

1. **Stabilize Tooling, Repo Hygiene & 77/77 Test Determinism** (`practice_loopback_host.py`, `check_practice_window.py`, `Review Classic Recording.cmd`, `classic_window_sdl.cpp`, `.gitignore`, root `.obj`/`.exe` cleanup).
2. **Enforce RNG Provenance, Build Frame/Wait Scheduler & De-Hardcode `match_runtime.cpp`** (`runtime_random.hpp/.cpp`, `match_runtime.cpp`, `area_ai_session.cpp`, `match_save.cpp` — eliminate `demo_rng`/coordinate whitelists and single-route phase enums).
3. **Complete One Unscripted Classic Match Loop (Kickoff -> Halftime -> Full-Time -> Result)** (`field_phase.hpp`, `keeper_save_session.cpp`, `match_runtime.cpp`, `match_window_win32.cpp` — first-class goalkeeper coordinates, general period transitions, Classic result/rematch flow, stack-size safety).
4. **Implement Classic Special Moves, Multi-Fixture Lineups/Levels & Cutscene/Script Execution** (`action_menu.cpp`, `ai_action_candidate.cpp`, `control_tick.cpp`, `shot_content.cpp`).
5. **Add Native Sprite/Tilemap/Shader Rendering, Audio Engine, Trilingual AR(RTL)/EN/JA Classic UI & Converge Rebirth Mode onto the Classic Engine**.
