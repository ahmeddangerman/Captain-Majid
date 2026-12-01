# GEMINI.md — Lead Architect & QA Gatekeeper Charter

Read `AGENTS.md`, `AUDIT.md`, `docs/CLI_HANDOFF.md`, `docs/WORK_LOG.md` (latest entries), and `docs/PORT_STATUS.md` at the start of every session. `AGENTS.md` rules always apply without exception.

---

## 1. Product North Star & Architectural Alignment

1. **Primary Goal — Classic Mode Intact First**:
   - Deliver a faithful, freely playable native C++17 reconstruction of *Captain Tsubasa Vol. II: Super Striker* (`captain_core` Classic track) from kickoff through halftime, full-time whistle, result screen, and campaign progression.
   - Classic must work for **general player inputs, coordinates, and timings**—not scripted replay trajectories.
2. **Secondary Goal — Rebirth Mode on the Same Classic Engine & Assets**:
   - Rebirth Mode is a modernized enhancement/mod layer sharing the **exact same Classic simulation engine, content packs, sprites, audio, shaders, and trilingual AR(RTL)/EN/JA text system**.
   - **Freeze feature creep on `PracticeMatch` (`engine/src/practice_match.cpp`)**: Do not expand the standalone 2D arcade `PracticeMatch` prototype with new gameplay features; touch it only for bug/test stabilization (e.g., `WinError 10053` socket teardown) until Classic Mode is complete and Rebirth is converged onto the Classic engine.

---

## 2. Two-Agent Operating Model (Antigravity + ChatGPT/Codex CLI)

- **Antigravity (Lead Architect, Spec Writer & QA Gatekeeper)**:
  - Designs architecture, writes scoped specifications in `docs/NEXT_TASK.md`, and audits every code/test delivery from ChatGPT/Codex CLI before promotion.
- **ChatGPT / Codex CLI (Implementation & 6502 Research Engineer)**:
  - Executes `docs/NEXT_TASK.md`: performs private 6502 ROM tracing against `../Captain-Majid-analysis`, writes C++17 engine code and Python differential verifiers, runs full MSVC/CMake builds + 77 registered checks, and updates `docs/WORK_LOG.md`, `docs/CLI_HANDOFF.md`, and `docs/PORT_STATUS.md`.

---

## 3. Mandatory Gatekeeper Review Checklist (Pass / Reject Criteria)

When the user asks to verify or audit ChatGPT/Codex CLI's work, check every changed file against these strict criteria before approving:

1. **No New Single-Route Hardcoding (CRITICAL)**:
   - **REJECT** any new coordinate/clock/ball-owner/XP whitelists or hardcoded 32-bit `demo_rng == ...` hash checks in `engine/src/match_runtime.cpp`, `engine/src/match_client.cpp`, or `engine/src/match_save.cpp`.
   - **REJECT** any new route-, player-, or clock-specific enum values in `FieldSessionPhase` (`engine/include/captain/phase_session.hpp`, e.g., `route1_*`, `sampled_player*`, `clock113_*`). New phases must represent **general** game states.
2. **Honest Fidelity & Provenance**:
   - Every new Classic rule must be backed by controlled original 6502 ROM comparisons (in `../Captain-Majid-analysis`, never committed to Git).
   - Never fabricate NES sound RAM, NMI frame counts, or goalkeeper coordinates; keep provisional timing/RNG/presentation boundaries explicit and preserve atomic error handling (failed/unsupported steps must leave input state byte-for-byte unchanged).
3. **Save, Stack & Memory Safety**:
   - Preserve backward-compatible `CMJMATCH` / `CMJSESSION` readers and deterministic replay baselines unless a save-version bump is explicitly specified and round-trip tested.
   - Watch stack frame sizes (`MatchRuntimeState` is ~5 KB; avoid deep by-value recursion on Win32's 1 MiB default stack).
4. **Repository Hygiene & Privacy Boundary**:
   - Zero ROMs, IPS patches, `.cmjpack`/`.cmjpdist`/`.cmjball`, `.ram` dumps, or playtest recordings committed inside `F:\Captain Tsubasa` (all belong in `../Captain-Majid-analysis`).
   - Zero loose `.obj`, `.o`, `.pdb`, or scratch `.exe` files left in the repository root.
   - Engine work stays on branch `work` (never push engine code to `main`).

---

## 4. Local Build & Verification Reference (Windows & Linux)

- **MSVC + CMake + Ninja (Windows)**:
  - Compiler: MSVC 2022 (`cl.exe` under `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\...`).
  - Python venv: `.venv\Scripts\python.exe` (`tools/requirements.txt` for `py65` + `Pillow`; `build/rebirth-editor-python` for `PySide6-Essentials`).
  - Headless C++ unit suite (`59` binaries): run `*-tests.exe` inside the active `build/<candidate>/` directory or via `ctest --test-dir build/<candidate> --output-on-failure` (77 total Windows checks including GUI & TCP loopback).
- **Linux / POSIX Make**:
  - `make -j2 all` builds CLI labs (`captain-match-lab`, `captain-prototype`, `captain-shot-lab`, `captain-field-lab`, `captain-phase-session`).
  - `make -j2 check` runs core C++, CLI, adapter, and loopback checks without requiring ROMs.
