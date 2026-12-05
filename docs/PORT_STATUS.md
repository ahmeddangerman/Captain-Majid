# Port status and completion checkpoints

## 2026-12-05 - Overnight Swarm Shift Completion (Blocks 22-29, Core Wave D, 13-Gate Master QA) verified (Release 211/211, Debug 211/211, Studio 388/388)

Completed Blocks 22–29, Core Purity Wave D, and 13-Gate Master QA on branch `work`: clean MSVC **Release** (`build\task013-msvc-final`, **211/211 CTests** in `130.11s`), assertions-enabled MSVC **Debug** (`build\task013-debug-final`, **211/211 CTests** in `148.85s`), full non-`--quick` `tools/verify_all_offline.py --skip-ctest` (**12/12 non-CTest gates PASS** in `160.88s`, **388/388** Creator Studio/Validator/Packager Python/Qt tests, `76` deterministic Win32/SDL renders across shaders/languages/difficulties/stages/UI overlays, portable `.zip` extract+launch smoke, `607`-file cross-platform hygiene `0` violations, `445` trilingual tuples `0` hard errors, and all 5 optional 6502 ROM differential verifiers passing), plus `git fsck` exit `0`. New capabilities: `F1` Live Keybind Rebinding (`keybinds.json`) + Gamepad/XInput badges, Frontend Stage `1..34` Selector & Mod Browser, `F12` RTL Live Match Stats & Campaign Drawer, Tactics 11-Player Mini-Pitch Formation Radar, Audio/Classic Settings Card (`audio_settings.json`) + Replay Clip Metadata/Auto-Goal, Creator Studio Starter Templates, Mod Import Roundtrip, Arabic Dub Name-Bank CSV/JSON Table, Baseline Pack Diff Inspector, PNG Portrait Palette Quantizer, Audio Cue Router, and Core literal cleanup (`match_runtime.cpp` `295 -> 103` regex/`84` inline literals, `phase_session.cpp` `2`). `16:9` custom tile expansion, online multiplayer, and `PracticeMatch` feature growth remain parked/excluded per user rules. Overall progress is unmeasured. Next: user review of Arabic RTL screenshots, importing Arabic dub names into Creator Studio, and future `16:9` tile/online design. Suggested model: Gemini 4 Hydrogen (High).

## 2026-12-04 - Overnight Swarm Milestone (Blocks 11-21, Wave C Core Purity, 11-Gate Offline QA) verified (Release 211/211, Debug 211/211)

Merged and verified Blocks 11–21, Core Purity Waves B–C, and 11-Gate Offline + 6502 Verification on branch `work`: clean MSVC **Release** (`build\task013-msvc-final`, **211/211 CTests** in `92.58s`), assertions-enabled MSVC **Debug** (`build\task013-debug-final`, **211/211 CTests** in `128.43s`), Creator Studio **179/179** Python/Qt tests (`22.99s`), `tools/audit_cross_platform_safety.py` (`607` C/C++ files, `174` core sources synced in `Makefile`, `0` violations), `tools/audit_trilingual_coverage.py` (`364` C++ tuples, `0` hard errors), and `tools/verify_all_offline.py --quick` (**11/11 gates PASS** in `28.86s`). Highlights: Win32 & SDL2 live Stamina HUD, `F10` 8-slot Save Browser, Story Portrait/Flash/Shake FX, Script VM (`scripts.json`) & non-Original halftime curves, 34-Stage Post-Match XP/Level-Up HUD, `F11` Replay Theater, `F1` Keybind Help Card, Creator Studio Character/Move/Shader/Audio/Lineup/Timeline tools with verified Studio -> Engine E2E roundtrip, and core literal reduction (`match_runtime.cpp` `1,220 -> 295`, `phase_session.cpp` `16 -> 2`) with `test_lifecycle_bypasses_legacy_recording_guards` passing in Debug & Release. `16:9` custom tile expansion, online multiplayer, and `PracticeMatch` feature growth remain excluded per user rules. Overall progress is unmeasured. Next: continue Block 22 (`F1` live keybind rebinding & 34-stage selector), Core Wave D (`<120`), Block 23 Studio progression tools, and Gate 12 duel parity. Suggested model: Gemini 4 Hydrogen (High).

## 2026-12-04 - Phase 2 Modding, Starter Kit & Portable Packager (Blocks 6-10) verified (Release 211/211, Debug 211/211, Python/Qt 272/272)

Completed Blocks 6 through 10 on branch `work`: clean MSVC **Release** (`build\task013-msvc-final`, **211/211 CTests** in `61.49s`), assertions-enabled MSVC **Debug** (`build\task013-debug-final`, **211/211 CTests** in `94.35s`), and full Creator/Validator/ModKit/Packager/Scene **272/272** Python/Qt tests (`20.344s`) all pass `100%`. Final Release EXEs: `captain-match-window.exe` (`SHA256: 93F3B4D205B881D24C556FCEDE13922B786B3AB692A13867BE3EDA529AC41DBE`) and `captain-classic-sdl.exe` (`SHA256: D1E4E59628D92A4DBD7C1DCC4883A41B089F5B8A16E659AA2CE1EC7B55812A90`). Shipped: (6) `ClassicHostModManager` (`--mod-pack`) wired into Win32 & SDL with Arabic/EN/JA player name overrides; (7) Creator Studio `export_classic_mod_pack` + live **Preview in Classic** workflow; (8) zero-ROM `examples\classic_mod_kit\` starter bundle verified on both hosts (`..\Captain-Majid-analysis\qa-screenshots\task015-*-modkit-ar.png`); (9) `tools\package_windows_release.py` portable packager + updated `AGY_READY_MODULES.md` & `PLAYABLE_DEMO.md`; and (10) Gatekeeper hygiene pass (`git fsck` exit `0`, zero edits to `match_runtime.cpp`/`phase_session.cpp`/`phase_session.hpp`/`practice_match.cpp`). Per user direction, `16:9` custom tile expansion and online multiplayer remain parked for future design. Overall progress is unmeasured. Next: user review of Arabic RTL dialogue/name table, custom `16:9` tile design, and online match design. Suggested model: Gemini 4 Neon (High).

## 2026-12-04 - Offline Platform Sprint (Blocks 1-5) verified & pushed (Release 211/211, Debug 211/211, Qt 243/243)

Completed Blocks 1 through 5 on branch `work` across clean MSVC **Release** (`build\task013-msvc-final`, **211/211 CTests** in `57.54s`), assertions-enabled MSVC **Debug** (`build\task013-debug-final`, **211/211 CTests** in `114.72s`), and `build\rebirth-editor-python` Creator/Scene/Localization **243/243** Python/Qt tests (`9.865s`). Updated Classic hosts: `build\task013-msvc-final\captain-match-window.exe` (`SHA256: 19345E13F933AAA1834AD3A00A654D50305A113B4D79362C1A5362A393444185`) and `build\task013-msvc-final\captain-classic-sdl.exe` (`SHA256: F8329608B596B8AF09A8533D14D4BA4DC7D7CDF1EECE4ACCD4D8A97482C9930C`). Shipped: (1) general Arabic RTL mirroring + swappable Japanese->Arabic default player name bank + Tactics back-out fix + Player Specs card + `F3` Debug Inspector; (2) Task 014 `60.0988 Hz` fixed-step NMI accumulator + Win32 `waveOut`/`SDL_QueueAudio` mixer (`--audio-pack`, `--no-audio`, `M` mute); (3) Task 016 trilingual story cutscenes & triggers (`classic_host_story.hpp`, Auto-Next `F4`, `Tab` speed, `F7` preview, left-side Arabic prompt indicator); (4) offline Tasks 017-018 CRT/NTSC/LCD software shaders (`F6`, `--shader`), difficulty profiles (`--difficulty`), `F8` instant highlight rewind ring buffer, halftime/full-time analytics, `--save-dir` quick save/load (`F5`/`F9`), and optional `--frontend` shell (explicitly excluding `16:9` tile expansion and online netcode per user direction); and (5) `Open Creator Studio.cmd` 1-click launcher. Captured & visually inspected `..\Captain-Majid-analysis\qa-screenshots\task014-*.png`. Zero edits to `match_runtime.cpp`, `phase_session.cpp`, `phase_session.hpp`, or `practice_match.cpp`. Overall progress is unmeasured. Next: user review of Arabic RTL dialogue/UI/dub table and upcoming `16:9` tile artwork / online multiplayer design. Suggested model: Gemini 4 Neon (High).

## 2026-12-04 - Task013 verified & promoted (Release 211/211, Debug 211/211); ready for Arabic RTL review & Task014

Task 013 passes clean MSVC **Release** (`build\task013-msvc-final`, `/STACK:8388608`, SDL2 ON, **211/211 CTests** in `59.27s`) and assertions-enabled MSVC **Debug** (`build\task013-debug-final`, `/STACK:8388608`, SDL2 ON, **211/211 CTests** in `111.76s`). Both `Play Classic Match.cmd` and `Review Classic Recording.cmd` now launch `build\task013-msvc-final\captain-match-window.exe` (`SHA256: 580C638ECA66F3BB8AE0A0BEC99E93EF9F2328916336D15FF06DA4917121E83D`) with `captain-classic-sdl.exe` (`SHA256: A967DB99F51A329AC99B778C551310F0AE603A405A630586FEE78826CFD83EA`) updated in lockstep. Wired `ClassicSpritePackRenderer` (`--sprite-pack`, `--chr-rom`, `--camera fit|follow`, plus goalkeepers `0` and `11`), Win32 Per-Monitor V2 DPI scaling + `Win32GdiCache` + `F2` runtime language switch + halftime stats, SDL2 true UTF-16/Arabic RTL text rendering (`gdi32`) + `cursor624` aiming reticle, `ClassicInputMap` + `--socd` + XInput/`SDL_GameController`, and `classic_match_minute` HUD clock views. Visual captures across Arabic RTL, English, and Japanese (`4:3` & `16:9`) in `..\Captain-Majid-analysis\qa-screenshots\task013-*.png` and historical `1,530`-step/`826`-step `--watch --render-check` replays pass (`EXIT=0`). Zero edits to `match_runtime.cpp` or `phase_session.cpp`. Provisional timing and unmodeled NMI/PPU/APU boundaries remain explicit. Overall progress is unmeasured. Next: hands-on Arabic RTL layout review with user, then Task 014 (60 Hz NMI scheduler & pluggable Classic audio engine; online multiplayer parked for later). Suggested model: Orchestrator (Neon) / Gemini 4 Neon (High).

## 2026-12-04 - Task012 verified & promoted (Release 211/211, Debug 210/210, 34/34 stages); advancing to Task013

Task 012 passes clean MSVC **Release** (`build\task012-msvc-final`, `/STACK:8388608`, SDL2 ON, **211/211 CTests**) and assertions-enabled MSVC **Debug** (`build\task012-debug-final`, `/STACK:8388608`, **210/210 CTests**). `Play Classic Match.cmd` now launches `build\task012-msvc-final\captain-match-window.exe` (`SHA256: 5DB21756D4FA6B6537FCC73CC0AD9B54662A0A4B28C0110611EF58DD3C1DABE6`) with private `CMJSHOT|` pack `..\Captain-Majid-analysis\field-ai-pipe-20261204.cmjpack` (`34,097` bytes, `SHA256: 4C0F6E3F6C85E1B34097560CA79589CF13776A7690A9B267CE73D7C94593539F`); `Review Classic Recording.cmd` points to `build\task012-msvc-final\captain-match-window.exe`. Controlled 6502 differential verification (`tools/check_all34_stages_original.py`) passes on both Release and Debug across all **34/34 campaign stages** (`1,088/1,088` opponent GK AI decisions vs `28:$85B5`, `340/340` outfield generic/named AI rows types `35..199`, `748/748` special-shot lists, `544/544` corner AI + extended corner formations `8..9` via `28:$852E..$8538` and `28:$8571` actions `1..8`, Misugi `$044D!=0` zeroing, and halftime stamina recovery), while keeping `CMJSHOT{` re-export 100% byte-identical (`33,802` bytes) and `1,294`/`1,890` historical playbacks + Win32/SDL2 `--first-match --render-check` green (`EXIT=0`). Gatekeeper literal counts remain unchanged (`match_runtime.cpp` = `1,220`, `phase_session.cpp` = `16`, zero new route/player/clock enums). Provisional timing (`MatchTimingMode::provisional_demo`) vs strict `original_backed` and unmodeled NES PPU/NMI/APU presentation remain explicit. Overall progress is unmeasured. Next: Task 013 (native CHR/PNG sprite renderer, trilingual AR(RTL)/EN/JA Win32 & SDL2 UI, input map + SOCD + gamepad, match clock view, and Win32 DPI/GDI polish). Suggested model: Gemini 4 Neon (High) + Gemini Hydrogen (Flash).

## 2026-12-04 - Task011 verified & promoted (Release 210/210, Debug 209/209); advancing to Task012

Task 011 passes clean MSVC **Release** (`build\task011-msvc-final`, `/STACK:8388608`, **210/210 CTests**: `206/206` sandboxed + `4/4` TCP/Win32 loopback unsandboxed) and assertions-enabled MSVC **Debug** (`build\task011-debug-final`, `/STACK:8388608`, **209/209 CTests**: `205/205` sandboxed + `4/4` unsandboxed). Both `Play Classic Match.cmd` and `Review Classic Recording.cmd` now point to `build\task011-msvc-final\captain-match-window.exe` (`SHA256: 17D8B78396074694E80FE23B539EBE2E7DC042843B3AC317E41B000F2A3B943A`). Legacy hardcoded literal comparisons dropped from `2045 -> 1220` (`engine/src/match_runtime.cpp`, `-825`) and `638 -> 16` (`engine/src/phase_session.cpp`, `-622` / `-97.5%`) while preserving 100% byte-identical primary (`1,294`) and alternate (`1,890`) native recordings and `134/134` archived interval snapshots. `$0615` bit-128 active added-time, `classic_original_password` (`CMJPWD01`) campaign bridge, `classic_agy_tactics` 6502 swap/sub parity, and live Win32/SDL2 `classic_agy_match_flow` / `classic_agy_match_stats` wiring are verified. Provisional timing (`MatchTimingMode::provisional_demo`) vs strict `original_backed` and unmodeled NES PPU/NMI/APU presentation remain explicit. Overall progress is unmeasured. Next: Task 012 (all-34-stage content pack pipeline & 34-stage 6502 differential verification). Suggested model: Gemini 4 Neon (High) + Hydrogen (Flash).

## 2026-12-04 - Task010 closeout verified; full-match & ET/PK loop green (Release/Debug 207/207), advancing to Task011

Task 010 passes clean MSVC **Release** (`build\task010-msvc-final`, `[581/581]`, `/STACK:8388608`, **207/207 CTests**: `203/207` sandboxed + `4/4` unsandboxed) and assertions-enabled MSVC **Debug** (`build\task010-debug-final`, `[581/581]`, zero `NDEBUG`, `/STACK:8388608`, **207/207 CTests**: `203/207` sandboxed + `4/4` unsandboxed), with `shot-content-tests`, `contact-prelude-tests`, and `keeper-position-provenance-tests` registered in `CMakeLists.txt` and `Makefile`. Root `Play Classic Match.cmd` and `Review Classic Recording.cmd` remain on `task009-msvc-final4` pending explicit launcher promotion.

Normal-input probes (`v6-r24`, `build/task010-msvc-dev`) complete **4/4 target seeds** across full 90-minute matches (`seed=1` 2-1 `4741` steps, `seed=2` 1-3 `4262` steps, `seed=3` unmodified `v6` 3-1 `4821` steps, `seed=4` 1-3 `4733` steps) to `match_result_pending (521)` (`EXIT=0`). End-to-end tied ET/PK harness (`audit_8m.exe`, `/STACK:8388608`) passes tied Half 2 -> ET1 -> ET2 (live added-time countdown) -> Original Penalty Shootout (both 5-pair and sudden-death `script 69`) -> `521` -> Stage 1 kickoff & Stage 33 campaign ending (`EXIT=0`, `CMJSESSION` + `CMJMATCH` roundtrips on every step). Promoted private all-34-stage `'{'` pack `..\Captain-Majid-analysis\field-ai-brace-20261204.cmjpack` (`33,802` bytes, `SHA256: 55C56671534E320B74CF8093B36A4184D760F8D37221F59E95A6A21A9FBDFCC1`) stays outside Git.

6502 differential verification passes (`EXIT 0`): `check_direct_keeper_result_original.py --fail-on-known-gap` (`36` original traces + `14` native cases, zero known C++ gaps), `v160`/`v184` `--direct-result` (`18/18`), `check_boundary_restart_original.py` (`11,286/11,286`), `check_classic_opening_original.py` (`19,248`), `check_general_pass_original.py` (`3,748` native rows), and `check_field_encounter_original.py` (`23,060` native rows). Gatekeeper literal baselines remain `2045` (`match_runtime.cpp`) and `638` (`phase_session.cpp`) with zero new single-route hardcoding. Outside Git, Task 011 ROM lookahead traces already pass `qa-task011-agy-6502-tactics-password-v1` (`22/22`) and `qa-task011-agy-6502-wait520-interval-v1` (`15/15`). Provisional timing/presentation boundaries remain explicit (`MatchTimingMode::provisional_demo` vs strict `original_backed`; NES PPU/NMI/APU presentation is not executed). Overall progress is unmeasured. Next: Task 011 zero-whitelist purge (`2045`/`638`), `$0615` bit-128 active added-time, and Win32/SDL2 wiring of `classic_original_password`, `classic_agy_tactics`, `classic_agy_match_flow`, and `classic_agy_match_stats`. Suggested model: Astra high coordinator/reviewer with disjoint lanes.

## 2026-12-03 - Task010 direct comparison verified; complete match pending

Frozen927A0B2E passes202/202 Debug development checks and42 pure/four public direct-GK groups. Corrected original/native v180 passes59 retained rows,14,966 original-mapped scalars,118 decoded continuations and33 negatives; independent A-v183 verifies bindings. Its failed predecessor exposed a real route-context/critical-roll bug and remains preserved. CMJSESSION162 carries independent optional062B through nested validation; actual writers/CF32 establish values while retirement preserves knowledge. Literal counts remain runtime164/447/976/2045 and phase0/127/334/638.

Normal input reaches739 operations and stops at script10 pending614, score1-0/clock101, with no completed half. Next: actual effect/XP/result dispatch and genuine catch→DDFD admission, supported by original v181. Task010 remains incomplete/unpromoted on work; Task009 Play/Review launchers are current. Final clean Release/Debug, exact1294/1890 recordings/playbacks,134 archives, complete-match hosts and launcher gates remain pending. Overall progress is unmeasured. Suggested model: Astra high coordinator/reviewer; detailed evidence/boundaries are in CLI_HANDOFF.

## 2026-12-03 - Task010 preparation verified; complete match pending

Staged direct preparation passes32 pure and17 runtime groups plus client tests. Its native packet matches19 retained rows/38 decoded continuations/34 negatives, with explicit source and coverage limits. V6r2/Z normal input reaches736 operations, score1-0/clock101, at prepared20; no half or freely playable full match has finished. The earlier77 Debug199/199 is historical; current200 checks have not passed a full gate.

Physical062B/save162 code is authored after a meaningful four-PASS/three-FAIL IO checkpoint and awaits verification. GK preparation/comparison/postcheck and route3 target integration remain in progress, with no fabricated distance/elapsed substitution or power-loss debit. Task010 remains incomplete/unpromoted on work, Task009 launchers unchanged, and final clean Release/Debug/replay/archive/full-match host/launcher gates pending. Overall progress is unmeasured. Next:062B ownership/save tests, original-backed GK comparison and full match progression. Suggested model: Astra high coordinator/reviewer. Exact counts and limitations are in CLI_HANDOFF.

## 2026-12-03 - Task010 frozen77 Debug199/199; complete match pending

The frozen77F05F95 development checkpoint passes199/199 isolated Debug checks after302 build steps, with unchanged796/54V3/1753/92 guards and173 measured8MiB project tests. The preserved log independently contains199 passes. This is not the final clean Release/Debug gate; newer host-view work is beyond it. Three existing NOMINMAX warnings and the earlier intermittent character-assets failure remain explicitly documented.

Direct goalkeeper entry/selection/opening/polling/confirmation pass24 pure and14 runtime groups, alongside11 content groups and client/field regressions. Independently audited native packets cover52 prefix/menu rows and73 later polling rows, with original scalars, lower-guard components, inert cache diagnostics and velocity references counted separately. New Z content passes static export/reader checks while preserving X/Y bytes. V6 normal input reaches734 operations, score1-0/clock101, then stops at away confirmation19 before preparation. No half or freely playable full match has finished.

The later9E host checkpoint passes12 bounded Win32 menu render/selection/F5-reload cases across three languages/both aspects and eight SDL render/reload cases using synthetic actual-Z constructors. A confirmed SDL scope compile failure and an uncaught-test CRT dialog were corrected and preserved in evidence. Root inspected representative Arabic/Japanese Win32 images and corrected English SDL4:3 layout; this does not establish a full graphical match or every image's approval. New613 inspection/preparation tests have a meaningful24-PASS/eight-FAIL stub checkpoint; implementation/runtime/native work remains pending. Task010 stays incomplete/unpromoted on work, with Task009 launchers unchanged. Overall progress is unmeasured. Next: original-backed preparation/results and full-match/final promotion gates. Suggested model: Astra high coordinator/reviewer. Exact evidence is in CLI_HANDOFF.

## 2026-12-03 - Task010 direct keeper/content preparation; complete match pending

The current graph has199 checks and awaits a full current run; D4C196/196 remains historical. Matching focused checks pass seven direct-content groups,17 direct-keeper groups, 13 public away-runtime groups and the shared field-choice suite. Runtime direct entry16-to611, selector611-to612 and opening612-to18 pass the13-group gate and client suite. Controller/preparation/outcome continuation remains; a14th poll group is uncompiled. The private eight-byte Y suffix passes reader/schema checks but omits the separate8975 dribble-result table.

Frozen cached-pass comparison passes11 cuts/2793 modeled scalars/22 codec continuations and36 negative processes, while32 goal-box predicate cases match separately. Task011 lookahead matches71906 pure password API rows without live campaign/UI qualification. The rebuilt V5/Y-pack wrapper reaches731 accepted operations, score1-0/clock101, at the unsupported away goalkeeper menu poll18; no half or complete freely playable match has finished. Task010 remains incomplete/unpromoted on work, with Task009 launchers unchanged. Final Release/Debug, replay/archive and full-match host/launcher gates remain pending. Overall progress is unmeasured. Next: direct goalkeeper continuation, then complete-match qualification. Suggested model: Astra high coordinator/reviewer. Exact receipts and limitations are in CLI_HANDOFF.

## 2026-12-03 - Task010 current Debug196/196; normal input reaches727

The D4C31C5C preflight passes196/196 isolated Debug checks after a256-step default rebuild, in91.01s (wrapper91.219s). All782/54V3/1753/92 guards remain unchanged and171 project-test executables have8MiB stacks. The prior194/196 run is preserved. This is not the final clean task gate.

Cached pass setup/first-step checks and independent043D history transport pass focused regressions. Normal-input V5 reaches727 accepted inputs, score1-0/clock102, then the legacy kickoff-formation restriction rejects goal-area clock entry. No half or complete freely playable match has finished. Two default-origin free-pass adapter calls are also under original-backed regression review. Character assets passes the current full gate and three diagnostic reruns; its earlier intermittent parser failure remains unresolved, with production parser unchanged.

Task011 lookahead passes13 isolated pure password groups, but original differential verification, public build registration and live UI/campaign wiring remain pending. Task010 stays incomplete/unpromoted on work, with Task009 final4 launchers unchanged. Final clean Release/Debug,1294/1890/134 archive, full-match Win32/SDL and actual launcher gates remain pending. Overall progress is unmeasured. Next: goal-area clock/free-pass boundaries, complete match progression and promotion gates. Suggested model: Astra high coordinator/reviewer with Sol high isolated implementation. Exact evidence is in CLI_HANDOFF.

## 2026-12-03 - Task010 current Debug194/196; complete match pending

Current C814 passes194/196 isolated Debug checks after a245-step rebuild, with all782/54V3/1753/92 guards unchanged. The period-owner test has a stale expectation that cleared HDC becomes unknown; it now requires the original's known zeros and awaits rebuilding. Character-assets JSON parsing is the other failure and is under investigation. Historical D1E8 196/196 is not the current full-suite result.

Nine focused executables pass on C814, covering physical HDC/601/043D/61A/32 ownership, reset knownness, cached shot setup/arrival, normal keeper612/616 writes and both codecs. Frozen v131 and v142 original/native packets pass; v142 checks six cuts/1510 modeled scalars/12 codec continuations and38 negatives on one controlled arrived profile. These are component results, without full VM/NMI or complete-match proof.

Normal V5 reaches695 accepted inputs, score1-0/clock105, then stops at cached pass setup. The earlier keeper LOW loss is fixed and a controlled pass trace now backs the next boundary. No half or complete freely playable match has finished. Task010 remains incomplete/unpromoted on work; Task009 final4 launchers remain unchanged. Final clean Release/Debug,1294/1890/134 archive, full-match Win32/SDL and actual root launchers remain pending. Task011/012 lookahead stays private preparation. Overall progress is unmeasured. Next: fix the full-suite failures, verify cached pass and finish match progression. Suggested model: Astra high coordinator/reviewer with Sol high for isolated modules. Exact evidence and limitations are in CLI_HANDOFF.

## 2026-12-03 - Task010 Debug196 checkpoint; complete match pending

The historical D1E8 checkpoint passes196/196 isolated Debug checks after its295-step build, with171 measured8MiB project-test executables and all782/54V3/1753/92 guards unchanged. The composed platform suite reports48 groups/182990 checks;22 foundation test commands enable assertions. All pending AGY modules are registered in both build systems, but their live feature wiring and final task/registry promotion are not established by registration. Current102 handoff sources have advanced beyond this broad checkpoint.

Frozen original/native v120 and v124 pass their24-row keeper-control/race packets, with48 individual codec continuations each. Matching focused checks separately pass restart-area7, keeper-reentry7, keeper-recovery15 and current area-dribble17/public-away-runtime7/control-history8. Original v125/v126/v128 establish the reached stale-cell lifetime and actual first writer; no all-path or full presentation/NMI claim follows. An outer-metadata repair defect was caught in the unexecuted v127 prepared observer before binding; a corrected successor remains pending.

Normal-input V5 reaches678 accepted inputs, score1-0, clock107, then rejects missing full HDC at102. No half or complete freely playable match has finished. The current read-only audit confirms runtime164/447/976/2045 and phase0/127/334/638 metrics, unchanged1753 Task009/92 SDK guards and zero privacy/root-artifact findings. Task010 stays incomplete/unpromoted on work; Task009 final4 launchers remain unchanged. Next: earlier HDC ownership, backed stale-cell/native handoffs, full-match qualification and final clean Release/Debug/replay/archive/host/launcher gates. Overall progress is unmeasured. Suggested model: Astra high for coordination/review and Sol high for isolated implementation. Exact receipts and boundaries are in CLI_HANDOFF.

## 2026-12-03 - Task010 AI/control checkpoints; complete match pending

Counter161 transport passes14 focused groups, including known-zero/sparse history, exact old155/156 paths, real counter replacement and atomic failures. New-cell AI passes its controlled v119 original/native packet:10 projected rows (four initializers/six API results),2502 modeled scalars and20 individual decoded-codec continuations from two retained original profiles. The failed v115 verifier assertion remains separate. Earlier v112 control/round and keeper-recovery packets passed on their own A59 checkpoint; no full-match or NMI claim follows.

New keeper-control610 passes13 module and seven public-runtime groups on frozen5ADA, backed by v116 original caller distinctions. Native v120 is bound/prepared but uncompiled/unrun. A stale runtime test attempt is explicitly invalidated and replaced by the matching13+7 gate. Independent review reports an inactive612 admission risk for a separate regression. V4 normal-input probing reaches635 accepted inputs, score1-0, clock114 and stops at restart-area handoff556; no half or complete freely playable match has finished. The new seven-group handoff test is registered but unbuilt; guarded compilers are waiting for free memory. The graph now has190 checks; historical186/186 Debug remains a past preflight.

The21:18:06 UTC audit confirms unchanged runtime164/447/976/2045 and phase0/127/334/638 metrics,1753 Task009 and92 SDK guards, zero private/root-artifact findings and general new phases only. It predates the latest restart source edits. Task010 remains incomplete/unpromoted; Task009 final4 launchers stay unchanged. Clean Release/Debug,1294/1890/134 archive, current host and actual launcher gates remain pending. Overall progress is unmeasured. Next: verify the new handoffs, run v120 and finish match progression before promotion. Suggested model: Astra high for coordination/review and Sol high for isolated implementation.

## 2026-12-02 - Task010 Debug186/186; complete match still pending

Current full Debug CTest passes186/186 in60.85s after a336-step build; all recorded source/artifact and historical guards stay unchanged. All162 project-test executables have8MiB stacks. Recovery passes12 pure/codec and six runtime groups; action4 control passes11 pure/codec groups and the fifth away-runtime group under both timing modes. Controlled original v110/v111 evidence backs the raw-history and direct-control rules; corresponding new native comparisons remain pending.

Normal-input V3 reaches1,831 steps, score2-0 and clock58, then stops at AI cell-decision12. No completed half or freely playable full match is established. Task010 is incomplete and unpromoted; Task009 final4 launchers remain unchanged. Literal metrics stay runtime164/447/976/2045 and phase0/127/334/638; privacy/root-artifact checks pass. Final clean Release/Debug, replay/archive and current host/launcher gates remain pending. Next: original-backed AI/recovery handoffs and differential retargets, then full-match qualification. Overall progress is unmeasured. Suggested model: Astra high for coordination/review and Sol high for isolated implementation.

## 2026-12-02 - Task010 contact tail verified; complete match pending

The frozen BDD19D87 original/native contact packet passes38 operations,9,522 modeled scalars and76 individual decoded-codec continuations;64 negative processes include six actual atomic API checks. It establishes this caller's zero script11 callbacks and all four numeric results. It adds no new CPU, original added-time/period-end, differing scheduler-motion or race coverage. Independent review checked the recorded values and bindings.

Later matching checks pass16 pure/codec and five runtime groups, seven position/history groups and four strict/provisional scored-goal cases. New regressions preserve043D/HDC through field selection, stunned goals and kickoff control; expose script11/67 to both host presenters; preserve canonical one-two cache/weakened metadata; and keep skipped scans independent of RNG. Native same-cell passes use an explicit stationary presenter policy; strict original velocity observations remain required.

Normal-input V3 reaches1,793 steps, score2-0 and clock60, then stops at action4 control-pending103. No completed half or freely playable full match is established. The185-test graph includes recovery stubs with12 observed REDs and has not had a full run; historical Debug176/176 is separate. Task010 is incomplete and unpromoted; Task009 final4 launchers stay unchanged. Last narrow literal counts are2045/638, with1753 Task009 and92 SDK guards unchanged and no private-format/root-object findings. Next: action4/recovery, matching original comparisons and full Release/Debug/replay/archive/host gates. Overall progress is unmeasured. Suggested model: Astra high for coordination/review and Sol high for isolated implementation.

## 2026-12-02 - Task010 bounded SDL checkpoint passes; full match pending

The immutable Debug SDL host `8f81be13` imports frozen core `81b1d06f`; only its two host sources were compiled. Its 8 MiB stack and 512 MiB aggregate compiler cap pass, with peak commit 225865728 bytes. All 350 frozen source files, 189 build-input guards and 84 QA input hashes remain unchanged. This freeze passes three away-runtime groups, 40 opponent-area groups and the client suite.

Isolated English-placeholder QA passes 78 renders, 78 exact paused F5/save/reload/frame cases and eleven argument/atomicity guards across 39 synthetic constructor states in 4:3/16:9. Two summary cases require fresh Z after a held-Z wait; two endings remain stable; four home/away PK cases complete the ordered selection. Four inspected images are legible with no obvious clipping; this is not approval of all images. No Arabic/Japanese SDL, original CPU/presentation/NMI or complete-match evidence is added. The generic shot-placeholder banner remains on the summary. Three frozen-source warning sites (C4244/C4996) remain recorded. Two failed harness receipts are preserved: SDL BMP-mask conversion and an inherited private-output guard were corrected in new private workers.

The later live-source focused run passes four away-runtime groups and 40 opponent-area groups, separately from this freeze. Normal-input V3 accepted 436 steps with no half completed, then stopped at initial home-area pass/GK catch before DDFD. The current 180-test graph has not had a full run; historical Debug176/176 remains its own checkpoint. Task010 is incomplete and unpromoted; Task009 launchers remain unchanged. Overall progress is unmeasured. Next: finish that catch continuation, then run matching normal-match and final Release/Debug gates. Suggested model: Astra high for coordination/review and Sol high for focused implementation.

Evidence: private `qa-task010-20261202-lane-d-sdl-checkpoint-1796231039637862800/aggregate-verification.json` (SHA256 `e6dbaede4e50ed92f609eac001f7aa9e0a7ac34aa15baf84a0c0a0da841784e4`) and `qa-task010-20261202-normal-input-native-v3-1796231203313953400/verdict.json`.

## 2026-12-02 - Task010 provider/menu checkpoint; full match still pending

The optional X initial-area provider, actual reader and malformed-input checks pass on matching Debug artifacts, together with 33 opponent-area groups, nine away-menu groups, the client suite and eleven exporter tests. Twelve older pack exports remain byte-identical. A retained-original comparison passes 72 native away-menu operations and 144 individual decoded-codec continuations; it covers opening/poll/register only and adds no new CPU or presentation-engine evidence. The latest full Debug gate remains the historical 176/176 checkpoint; the current 179-test graph and final Release/Debug gates are pending. Task010 remains incomplete and unpromoted, with no completed half or freely playable full match established. Next: action5 event continuation and corrected normal-input verification. Overall progress is unmeasured. Suggested model: Astra high for coordination/review and Sol high for isolated implementation.

## 2026-12-02 - Task010 in progress; bounded controlled Win32 checkpoint passes

The immutable Window checkpoint `04F760EAD2D3C3937955C348AA4D54DF04E6FAB26444BAE8EB0CFC6E0065D463` has an 8 MiB stack and matching focused GREEN receipts: home runtime (4 groups), home area (44), stopped-period ownership (5), home target (10), completion (8) and PK runtime (11). The target receipt includes the 16-case codec matrix and malformed version 160 history-envelope checks. These results belong to the recorded host checkpoint, not later shared-source edits.

Independent isolated Win32 QA passes 234 renders and 234 exact F5/save/reload/active-frame cases: 39 controlled constructor states across EN/AR/JA and 4:3/16:9, using the explicit W479 pack plus distance/velocity identity. Six summary cases preserve a held-Z wait and require fresh Z to advance; six ending cases remain stable without consuming inputs; twelve home/away PK order cases reject held-A repeats and complete the order with fresh presses. Eighteen native Review checks restore backward/forward frames and leave recordings unchanged after F5/F9. All 83 frozen input hashes remain unchanged. Root and QA inspected a representative image subset, including Arabic summary/PK order and Japanese ending; text is legible with no obvious clipping in that subset. This is not visual approval of all 234 images. The 39 states are synthetic public-test initializers, not full-match or original CPU/presentation/NMI evidence.

The separate original-PK v75 receipt covers six launch operations, 1578 modeled scalar comparisons, 12 external references, 24 decoded-codec continuations and 14 negative cases. Its three retained profiles overlap earlier CPU observations; no new original matches or CPU executions are added. A normal-input probe accepted 773 inputs and a 1-0 goal, then stopped at away phase 65 before completing a half. It does not establish a complete playable match.

The development Debug checkpoint passed 176/176 tests in 59.60 seconds, with all 985 current input guards unchanged. All 153 project-test executables reserve 8 MiB; the separate 18-module assertion audit confirms 264 enabled lexical standard-assert sites. This checkpoint precedes the new away-menu module, now registered for the next 177-test graph. Matching SDL verification, final clean Release/Debug and the remaining original/replay/archive/host/launcher gates remain pending. Task010 is incomplete and unpromoted; the Task009 launchers remain unchanged. Overall progress is unmeasured. Next: finish the away-area continuation, verify a matching SDL checkpoint and run final gates. Suggested model: Astra high for coordination/review and Sol high for isolated implementation.

Evidence: private `qa-task010-20261202-host-checkpoint-1796226505999103700/verification.json` and `qa-task010-20261202-lane-d-controlled-ui-v1/aggregate-verification.json`; accepted Debug receipt `qa-task010-20261202-debug-full-1796227058406185400/manifest.json`.


## 2026-12-02 - Task010 in progress; bounded area-entry gate passes

The retained area-menu packet now passes36 lower-entry positives, eight atomic geometry rejections and one home route1 opening on its recorded FCC4A5B9/16694153 checkpoint. Its44 entry executions represent28 distinct inputs, including16 duplicate pairs; this packet does not establish the previously described coherent-cell alternative. One route2 opening remains explicitly unadmitted. The74 admitted joint codec continuations exercise148 individual CMJSESSION/CMJMATCH reloads; two velocity columns remain external references and numeric UI32 is omitted after the menu repurposes it. Fourteen malformed-input cases reject, oracle-only output poisoning leaves native stdout unchanged, and all326 recorded source/artifact bindings remain stable. No new original CPU runs or presentation-engine behavior is inferred.

The result transaction's eight synthetic groups and actual-W case have passed their earlier matching checkpoint. More recent focused work passes eight home-route1 target validator groups and the corrected seven lifecycle-IO groups. New codec tests exposed missing independent HDC/retained043D transport; a separate interval test exposed loss of known043D at reset, after four stopped-period groups passed. Root has authored the shared corrections. The expanded16-case target codec matrix and malformed-history envelope tests are prepared but have not yet been run, so they are not current passing gates.

The last broad Debug receipt remains167/169; its two exporter test-precondition failures were corrected separately, and a repeated full current suite is still pending. Clean Release/Debug, matching original retargets and host/launcher gates also remain pending. Task010 is not complete or promoted; the Task009 launchers remain unchanged. Overall progress is unmeasured. Next: verify the new pass-target/history and interval corrections, then repeat the full matching gates. Suggested model: Sol high, with Astra high for independent review.

## 2026-12-02 - Task010 in progress; independent Debug preflight167/169

The broad current Debug build completed309 steps. Independent isolated CTest then passed167/169 in59.44s; two exporter privacy-negative tests failed because their temporary directories were placed inside the allowed private analysis root. Their expected rejection therefore needs an explicit outside-private destination. The failed receipt is retained; this is not a passing full gate. All146 project-test executables have8MiB stacks, and the18 foundation assertion audit confirms264 enabled lexical assert sites. The983-entry source/artifact snapshot found one externally changed, unregistered AGY script-VM source; it has no current build-graph reference. Compiled core/executable bindings,54 registered module guards,1753 Task009 artifacts and92 SDK guards stayed unchanged. The new Pending AGY work is preserved.

At the same4DD2F290 core checkpoint, focused11 lifecycle groups,9 fixture-roster groups and separate fresh/interval kickoff cases pass. Generic kickoff now retains inactive physical action history through both codecs instead of requiring a new active action; constructor tests preserve away high bytes/levels and distinguish campaign reserve/stamina owners. The earlier proof-bound Team4 fixture-view v2 gate independently passed410 lower queries:1152 original numeric scalars,80 selected-view values and one explicitly unsupported route1/action4 case. Its different recorded core/executable hashes remain authoritative; no new CPU or stateful-codec coverage is inferred from those pure helper queries.

Runtime result/reward/next-fixture transaction tests are authored but not yet verified. Privacy-test corrections, a repeated full current suite, clean Release/Debug, original retargets and final host/launcher gates remain pending. Task009 remains promoted at9f23019; Task010 is not complete or promoted. Overall progress is unmeasured. Next: finish the canonical result transaction and repeat its matching gates. Suggested model: Sol high, with Astra high for independent review.

## 2026-12-02 - Task010 foundation in progress; Task009 pushed

The source-bound saved-period gate now passes431 retained native processes/1,766 commands with both decoded codecs continued:22,768 modeled byte comparisons,3,879 decision scalars,28 travel echoes and11 explicitly observed header-button inputs. Its428 Task004 cases are408 additional decision configurations plus20 retained callers; two dirty and one E4 profile overlap prior evidence. Fourteen graphics/menu checkpoints deliberately compare partial projections, leaving3,758 protocol bytes unclaimed. Independent review verifies571 private artifact bindings; the gate's336 source bindings and E917/9F473 binaries remain the recorded checkpoint. No new original CPU runs, NMI/render or result/PK scene behavior is inferred.

A separate targeted13-suite receipt passes, including8 lifecycle-pure,11 runtime,6 lifecycle-IO and7 campaign159-IO groups. The stage22 regulation draw-to-loss route now has meaningful RED?GREEN coverage, and interval campaign ownership is retained. The evolving graph lists164 tests; a full164 run, new clean builds, host gates and complete result/campaign flow remain pending. The new W fixture-view work is independent and its actual pack/provider completion is still under verification. Task010 remains in progress; overall progress is unmeasured. Suggested model: Sol high, with Astra high for independent review.

The sparse-only32 edge now has a meaningful RED?GREEN correction: retiring the final known alias removes the empty context without discarding known-zero fields. Root's latest targeted checkpoint passes8 pure,9 runtime and6 codec groups, plus old period and7 PK-runtime groups; a separate actual V-pack test reloads through five kickoff operations and verifies old-content absence. The fresh factory establishes E4 only for its real reset domain and captures opening44F at kickoff selection. Refreshed matching Window/PK-driver builds pass6/6 steps with unchanged497 inputs/core and8MiB stacks; old54 again passes23 groups/54 exact identities. No host launches or full159 run occurred. The1753 Task009 and92 SDK guards remain unchanged, narrow literals remain2045/638, and privacy/root-artifact findings are zero. Result/campaign integration and final gates remain pending.

The first functional lifecycle integration receipt passes8 pure groups,8 runtime groups,6 metadata-IO groups, the old period suite and7 PK-runtime groups. Saved period/source binding, once-only stamina/stage writes, interval alias retention, strict/demo timing and the known/unknown E4 matrix are covered at that frozen checkpoint. Independent source review also identified a valid sparse-knownness edge: retiring the only prepared32 field leaves an empty special context; root has the exact fixture for a test-first correction. The graph now lists159 tests, but no full159, clean Release, new host or result/XP/campaign completion is claimed. Task010 remains in progress.

Lifecycle158 now passes root's six scoped IO groups, including nested158?157?156?145, atomic malformed inputs, source-action/role bindings, absent-current2B fallback and prefix bounds. The matching1B26 Debug retarget again passes23 groups and54 old-session byte identities. Window and PK original-driver target-only builds also pass with unchanged core/PDB/source guards and8MiB stacks; two existing NOMINMAX warnings remain. Neither executable was launched. The evaluated inventory lists157 tests, but no current full157 run or persistent runtime-period flow is claimed. The older SDK Ninja dry-run removed the development build log on a version mismatch; QA stopped the resulting full-rebuild plan and used six exact evaluated host/driver commands instead. Root has the recovery note; clean gate receipts are unaffected.

The new data-fed original roster helper now passes7 synthetic groups and ten retained-data rows: separately nine v18 profiles with129 assignments/60 decreases, and one v24 result-caller profile with21 assignments/8 decreases. Its CLI rejects18 malformed cases and preserves two explicit unused-alias knownness positives. Matching A6EA/V/source/data/executable guards and8MiB stack pass; no new original CPU runs or preceding roster/result/PK execution is inferred. Lifecycle158 source is authored and under independent save review; it is not yet a verified current-head codec/full-suite gate.

The matching A6EA Debug retarget now passes23 independent codec/adversarial groups and all54 official old-session byte identities, with8MiB stack and unchanged guarded inputs. The three retained original order-menu sequences also match35 native commands,9,243 modeled scalars and105 external reference scalars, with both decoded codecs continued by the source-bound driver. Three coalesced CPU cuts remain explicit; the external references include unrepresented physical0027. These retargets execute no new original CPU chains and supersede the earlier order-UI RED only within this bounded scope. FullPK, current155 tests,1294/1890/archive134 and host gates remain pending; Task010 is still in progress and Task009 launchers remain promoted.

A later matching Debug checkpoint passes five targeted suites: PK12 groups, session-IO6, runtime6, campaign-award/remap7 and progression-provider3. The immutable V suffix is192 bytes; its full private pack passes261 malformed-input checks and all ten oldl..u exports remain byte-identical to9f23019. The standalone exporter passes9 Python tests and is now registered for the next configured155-test graph; the prior154 configured inventory and accepted149 foundation receipt stay distinct. No full current-head155 run or new host gate is claimed.

The first actual nativePK comparison matches its initializer but differs at the next973E order-UI checkpoint in the aliased owner/display-word history. Eight commands were emitted; that is not eight matched checkpoints. B owns the test-first correction, and old54/1294/1890/archive134 retargets remain held until a stable matching ABI and relinked hosts/tests are supplied. Current independent audit preserves1753 Task009 artifacts/CMDs and92 SDK inputs, keeps literal counts2045/638, and finds no tracked/public private-format or root-artifact leaks. The WIP public proposal is89 paths with141 unrelated untracked paths excluded; no staging occurred and the registry remains untouched by QA. Task010 stays active with no commit, promotion or complete-match claim.

Task010's evolving graph now registers153 tests; the accepted149-test foundation receipt remains unchanged. A scoped PK checkpoint reports six session-IO groups and four runtime groups passing, including explicit HDC presence, neutral/strict entry, actual95E4 keeper-position retirement and deterministic demo opening. The pure adapter's additional display-alias assertion exposed a meaningful RED and is being corrected before a stable retarget. No broader current-head suite, host or full nativePK result is claimed.

Read-only award/remap review matches the retained full-word/loss-quarter/saturation and saved-image contracts: award writes all11 physical words, remap preserves scratchword10 and permits duplicate source indices, and inactive rows are not consumed. Lifecycle-tool review found an omitted-binding integrity gap; A has authored mandatory consumed-file/source binding and RAM-projection checks, with fresh evidence pending. Matching-new-ABI old54,1294/1890 and134-archive recipes are prepared only. Task010 remains active; current Task009 launchers and artifacts are preserved.

The V2 foundation registration checkpoint is accepted: Debug18/18 (1.59s), full Debug149/149 (61.35s), and Release18/18 (2.91s). The default Debug build completed250 additional steps; the separate Release foundation build completed176. Each configuration verifies18 effective NDEBUG undefines,264 enabled standard-assert source sites,18 PE stacks of8MiB and private SaveSlots working directories. All474 source inputs,54 V2 module files,1753 Task009 artifact/CMD guards and92 SDK guards stayed unchanged during the gates. Debug retains three existing NOMINMAX warnings and Release one; there are no new-module or ODR warnings. The aggregate is build/task010-driver/foundation-v2-acceptance-20261202.json.

This is a bounded build-registration checkpoint, not Task010's final clean/runtime/original/host gates or a completed period/PK/result/campaign loop. The single-owner UTF-8 fix and its V1 RED/initial passing tests remain preserved. Root has now released shared sources for the next PK context/save/runtime slice; do not rerun the V2 helper against a changed ABI. The registry is not edited by this QA lane. Promoted launchers remain the immutable Task009 final4 pair. Next: review and verify the persistent lifecycle plan/codecs, then original-backed runtime transactions and full Task010 gates. Overall progress remains unmeasured; suggested model: Sol high, with Astra high for independent review.

The composed UTF-8 defect now has a meaningful direct-object link RED (LNK2005/LNK1169) followed by GREEN after root removed only the Event module's duplicate global validator. Story remains the single owner; both declarations, the local Event decoder and the other53 module files are unchanged. Root's20-step rebuild is warning-free. V2 retains the same474 source paths and records that one approved source delta, while V1 guards/snapshots remain immutable. Matching18/full149 Debug and Release verification is next; this does not complete Task010 or move the registry to Integrated.

The initial foundation Debug build completed176 steps and all18 new suites passed on an isolated desktop (CTest1.93s; wrapper2.125s). Evaluated commands confirm all18 tests undefine NDEBUG,264 standard-assert source sites remain enabled, all18 PE stacks are8MiB, the configuration lists149 tests and SaveSlots uses its private scratch CWD. The build also exposes material LNK4006: event_triggers and story_dialogue both define captain::is_valid_utf8. Passing standalone suites does not clear this composed-library defect. Root owns a single-definition correction before full149/Release verification; the V1 freeze, all54 source snapshots and the warning receipt remain preserved. The registry is still pending, and no Task010 completion or promotion is claimed.

Task009 was committed and pushed to origin/work as9f23019273cf608752f3f7f5d303674766cebf12. Its95 changed files came from the96-path reviewed proposal; one already-tracked test-fixture header was unchanged. Matching final4 Play/Review launchers remain promoted and guarded. This is the bounded verified Task009 milestone described below, not a complete playable match.

Task010 now follows docs/superpowers/plans/2026-12-02-classic-task010-foundation.md. Root is registering the15 actual pending AGY modules plus the three existing data-fed level/PK-order/PK-round helpers in separate Task010 directories. Independent QA captured54 module/header/test hashes,1753 Task009 final4 artifact/CMD guards,899 committed object IDs and92 SDK guards. The registry's older All7 introduction is not its current entry count; the live registry remains unmodified by this lane and new arrivals must be preserved. No module is called Integrated from registration alone.

Prepared Debug/Release commands target18 new suites and the expected149-test full configuration, with hidden single-thread execution, Debug assertions,8MiB stacks and measured memory limits. D has not configured, compiled or run Task010 gates. Co-op/touch currently have17+9 standalone groups; combined host input, reconnect/touch arbitration and a live multiuser match are not inferred. AGY enhancements remain distinct from original-ROM behavior; the three original helper modules do not yet establish the period/PK/result/XP/campaign caller or once-only runtime transaction.

Task010 is incomplete and its own full gates/promotion remain pending. Existing literal baselines are2045/638; private data stays outside Git. Overall progress is unmeasured. Next: verify registration in both build systems and18/full149 tests, then trace and wire the authoritative lifecycle with old-byte/original/host regression gates. Suggested model: Sol high, with Astra high for independent review.

## 2026-12-02 - Task009 verified and matching launchers promoted

Task009 is verified at the final4 source and promoted host. Clean Release and Debug each built372/372 steps and passed131/131 hidden tests, with Debug assertions and8MiB stacks. Both frozen native retargets match72,172 commands across22 overlapping sections, including4,212 both-codec continuations per configuration; no new CPU executions or independent-fixture total is inferred. The separate U-provider gate matches512 controlled lower-helper records in each configuration. Matching reader suites pass23/14/6/8 groups and the same54 old-session byte guards.

The preserved1294- and1890-input native recordings/playbacks remain byte-identical for inputs/start/end/stop and render correctly. All134 archived interval saves roundtrip exactly. Nine positive legacy checks, the expected privacy rejection and stack/root-artifact checks pass; sixteen additional archived501/502 executions advance/resume with explicit N and reject missing content atomically. This retains old formats and identities while new Play uses the explicit U pack.

Win32 verification passes252 cases across42 genuine official prefixes, EN/AR/JA and both4:3/16:9 aspects, with162 actual input samples, F5/save/resume, current recording markers and read-only Review. The genuine HOME55 input regression now returns the actual script12 ACK; three strict GUI continuation attempts without the required presentation observation reject atomically and remain separate from the252 accepted cases. SDL Release and Debug each pass9 bounded dummy-video/provider/replay guards; three existing compiler warnings per configuration remain recorded. These are host/controlled numeric checks, not a running original presentation/NMI implementation.

Actual root CMD checks now pass Play(U) and Review(L/M/U). Play recorded10 accepted inputs with the current rules marker; Review traversed1294/1293/1294,25/24/25 and10/9/10 respectively, restoring exact frames while preserving recording files. Legacy reviews supply N explicitly. Both CMDs point to build/task009-msvc-final4/captain-match-window.exe, SHA256 F6AE2F21CA4990EC13FE2E52430715ADAC3F1F22669A234CF55A3EECA351B8A7. All482 source,222 Task008 build and92 SDL SDK guards remain unchanged; privacy checks are clear and narrow literal counts remain2045/638. The explicit public proposal is96 paths; unrelated AGY/Task010 prep remains excluded. The code commit follows these recorded gates.

This verifies the bounded Task009 work, not a freely playable complete match or a new independent Antigravity approval. Prepared script observations, unmodeled original presentation timing and the next initial-menu operation after phase65 remain explicit limits. Overall progress is unmeasured. Next: Task010 PK/XP/result integration with original comparisons and its own gates. Suggested model: Sol high, with Astra high for independent review.

Evidence: build/task009-driver/final4-D-QA-receipt-20261202.json and private final4-u-gui-1796195871729107600/final-launchers-1796196482587877300/verification.json. Earlier final1/final2/final3 receipts and meaningful REDs remain preserved below and at their original hashes.

## 2026-12-02 - Task009 independent QA checkpoint, final gates pending

Final4 clean Release and Debug each pass 372/372 build steps and 131/131 hidden tests (root receipts:56.56s/60.01s). Independent matching-core checks pass in both configurations: U-provider/lower512, codec groups23/14/6/8, and the same54 old-session exact-byte guards. The genuine official HOME55 save now returns the actual script12 ACK from client_input with buttons128; root tests cover its observed-presentation continuation without unused RNG. Native original retargets separately match72,172 commands across22 overlapping sections and4,212 both-codec continuations in each configuration, with no new CPU executions or additive fixture claim.

Fresh final4 Win32 mechanical QA passes252 cases:42 official U-bound prefixes across EN/AR/JA and4:3/16:9,162 actual input samples, F5/save/resume, read-only Review and current recording markers. Three extra HOME55 strict timer attempts reject atomically because their actual presentation observation is absent; those reports are preserved outside the252 accepted cases. HOME55 GUI continuation is not claimed from that view-only fixture. SDL Release and Debug each pass9 bounded dummy-video/provider/replay guards with three retained compiler warnings;16 archived501/502 cases pass actual advance/resume and missing-provider atomicity using explicit N. All17 checked executables reserve8MiB,482 source guards,222 Task008 build guards and92 SDL SDK guards remain unchanged. The aggregate receipt is build/task009-driver/final4-D-QA-receipt-20261202.json.

The actual root Play/Review CMD checks still await matching launcher copies and authorization; current launchers remain Task008. Final3 receipts stay historical. Task009 promotion and a complete freely playable match are not claimed. Overall progress is unmeasured. Next: root visual review, remaining final routes and actual launcher checks. Suggested model: Sol high, with Astra high for independent review.

A genuine official U-bound HOME55 full-match export also reproduces the Tick routing defect on the frozen final3 Release probe: phase55/side0 loads successfully, but client_input returns Tick. The save and executable remain byte-identical, and no new CPU execution was needed; the same artifact is reserved for the final4 host retarget.

The final3 checkpoint completed both 131-test configurations; its clean Release built 372/372 steps. Independent Release U-provider and reader checks passed: 512 retained lower-helper records, the 23/14/6/8 codec groups, and the same 54 old-session byte guards. The U GUI batch was stopped safely after 159 passing cases across 53 language/aspect groups, before creating another desktop or window. These are bounded final3 receipts, not final Task009 acceptance.

A subsequent HOME55 host-input check exposed a real routing defect: valid typed home stunned-keeper states returned Tick instead of acknowledging actual script12. Root witnessed two REDs and now reports seven focused suites GREEN after correcting ACK routing and removing an unused RNG requirement. Both modes preserve the inactive keeper aliases, stamina/XP/time and demo RNG through both codecs. The final4 capture retains the same 420 build-input and 482 public-source paths, with only match_client.cpp, match_runtime.cpp and special_move_runtime_tests.cpp changed. Final4 clean builds, native retargets and host/launcher repeats remain pending; launchers remain Task008. No complete playable match or progress percentage is claimed. Next: verify the new freeze and matching hosts. Suggested model: Sol high, with Astra high for independent review.

Current dev preflight passes169/169 build steps and131/131 hidden tests in60.80s. The lower early-stun/foul/outlet retarget also matches28/28 rows and6573 represented scalars through both codecs on fresh0EC8/OP67D38, using unchanged controlledv70 originals; it is separate from the public191 away-area scope. Root accepted the V3 source captures:420 actual build inputs and482 public/driver/tool inputs,131 registered tests and92 SDK guards. The explicit staging proposal is94 paths including restart_route.cpp; no staging occurred. Seven newly pending AGY modules and other future prep remain deferred/excluded.

All009 production/source/tool inputs are held for clean final3 Release/Debug and later native/old-byte/route/archive/GUI/SDL/launcher gates. Only preparation ran in this lane: two clean-build wrappers and six stage workers were generated with final3 paths and executed zero gates. Matching U-bound official exports and final Window hashes are still required for host repeats. Prior final1/final2 and private checkpoint results remain at their original hashes. Overall progress is unmeasured; no freely playable complete match or Task009 promotion is claimed. Suggested model: Sol high, with Astra high for independent review.

Independent U provider verification now passes on fresh matching0EC8 Debug: actualU is exact unchangedT+2, all oldl..t remain provider-free and re-export byte-identically, all256 first thresholds are valid and260 U-specific malformed inputs reject. RetainedT2334 malformed checks overlap earlier runs. The data-fed lower helper matches512 retained8900 records through both codecs, including physical612/616 and independent043D3, with no energy/XP/clock or fake flight. Side0 is a declared helper counterpart, not a new genuine upstream caller. All scoped hashes remain unchanged; final3 source/build/host/launcher gates remain pending.

Root's fresh three-suite run now passes the five owned opponent-runtime groups after meaningful foul handoff and partial-HDC codec REDs. Full known history retires only logical area caches; an unsupported partial four-choice handoff rejects atomically. Existing156 flag0 preserves absent HDC in the base143 field payload, while older155 forms stay unchanged. A new content-backed U2 dependency is in progress for the observed early stunned-keeper consumer. The independent frozenEC820 new-layout/preloader build passes retainedl..t provider checks before witnessing unsupported-u RED. U loader/host/kernel checks await a fresh matching core; no old-core/new-layout link or final3/full Task009 claim is made.

New public opponent-area authority consolidates the earlier137/34/40 packets into191 matched rows over13 repeated controlled configurations, removing20 overlapping prefix rows; thirteen pending-prefix duplicates remain explicit. Both decoded codecs continue, with154 full237-column rows and37 reduced230-column rows plus two unchanged external velocity references. This supersedes counting the older packets together and remains separate from controlled8B4A early-stun evidence.

Independent foul handoff QA now exposes two material REDs on frozenC2EF: full-HDC536 validates/reloads both codecs before rejecting its logical Task008 handoff, while partial-HDC536 validates/writes but its decoder truncates. Root owns the route retirement and existing156 absent-HDC codec fix. The owned runtime file has five authored groups; the prior three tail groups pass, and the new dedicated codec group awaits root's fresh run. Earlier3B4C3/3 remains historical rather than a current-head full-suite claim. Keeper55/593 cleanup and provider/host dependency review continue; no final3 freeze or promotion is claimed.

Latest separately hashed original/native authorities are GREEN at their frozen drivers: field111 comprises108 CPU-stage rows from12 corrected true-caller profiles plus three retained-prefix assertions; OP137 covers ten repeated away aerial profiles, OP34 two special-intercept profiles, and OP40 three repeated outside/timeout/stale-area tails. Both decoded codecs continue per operation. These scopes contain repeated prefixes/overlaps and are not summed as independent fixtures; unchanged external velocity references and unmodeled inactive601 tails remain explicit. Older public54 is ordinary type0 evidence, not named tackle proof. The new OP40 stops outside before the next restart menu and at65 without claiming its next operation.

Independent frozen3B4C Debug runtime tests now pass3/3 groups across12 synthetic optional-HDC/variant flows: blocked interior556/44/552/control, outside cleanup/boundary550, and task2 deflection/race52/stationary recovery. Both codecs reload every accepted step; missing strict RNG/motion/presentation is atomic, fractions17/211 and captured four choices persist, no fifth or trajectory is fabricated, and only actual control clears the active prefix. A retained QA-only failure carried a prior presentation into numeric552; clearing that per-step observation fixed the test without an engine change. Current root keeper55/593 edits follow this frozen core and require retargeting.

The proposed public closure is now93 explicit paths, including opponent module/driver/shared test-fixture header and the new runtime test;149 unrelated untracked paths, including010 prep, remain excluded. No staging occurred. Local includes/privacy/credential scans are clear; all222 Task008 build guards and the narrow2045/638 literal metrics remain unchanged. Final3 source freeze/clean builds/host gates and promotion remain pending. Overall progress is unmeasured; next settle the remaining keeper/runtime handoffs and retarget full verification. Suggested model: Sol high, with Astra high for independent review.

Independent special-block helper QA on frozen667 Debug now passes249 admitted prefix-order comparisons plus120 explicitly categorized active-HDC raw129 API rejections; the latter are not scalar matches. It also matches384 bounded energy and16 guard cost/stamina projections, with both codecs, atomic source retention and once-only phase rejection. Zero elapsed/contact timing isolates81ED energy and does not claim the true result3 caller's C606 timing; weakened scratch and negative-helper selected-count differences are explicitly outside those projections. The warning-free /W4 /WX build reserves8MiB and runs hidden; a retained QA-only narrowing compile failure changed no engine/expected value. This is zero-new-CPU helper replay, not final Task009 or named-caller promotion.

Correction recorded 2026-12-02: the public54 field trace initializer overwrote the requested defender type with0. Its54 exact comparisons therefore prove ordinary type0/action2/raw0 contacts, including profiles whose names suggested special tackles. They do not establish named tackle/block/intercept combat. The separate older private45 packet used actual type28/tackle1/raw3; that evidence remains separate. Earlier report labels are retained as history, and A is correcting the public initializer with fresh callers. This is an evidence-attribution correction, not an engine defect.

The frozen DDE241 Debug preflight passes194/194 incremental build steps and129/129 isolated tests. Subsequent independent private /W4 /WX Debug QA passes10/10 edge groups, including both sides/shot-pass runtime typed-boundary arrival, wait1, numeric comparison and single script11 callback through both codecs. Missing numeric/callback samples reject atomically; only the compared defender loses64 before reward/clock, with attack aliases and fractions preserved. A first private attempt omitted the host's rendered-placeholder flag and is retained as QA-only failure; the corrected test passes without a production change. Root is wiring the new opponent-area module after this checkpoint, so this is DDE-body evidence, not a new final-head/full-gate claim. Launchers remain Task008; final3 freezes and gates are pending. Overall progress remains unmeasured. Next settle genuine defensive/aerial lifecycle coverage and retarget full verification. Suggested model: Sol high, with Astra high for independent review.

Read-only v3 acceptance review leaves scoped gaps before an unqualified Task009 freeze: native home aerial evidence covers variant2, while genuine variant1/type32 aerial lifecycle and complete special block/intercept combat remain distinct from catalog/synthetic/helper coverage. The away area defender caller still admits only attack subtypes1/2, so a general rival-aerial-special claim needs owning proof or implementation. Physical knockback/render is not established by numeric power/status or flight-speed helpers. Root has these findings and owns scope completion. Current87-path proposal includes the four flight files;149 unrelated files remain excluded, with privacy clear and old008/literal guards unchanged. Final3 clean/SDL/GUI/stage recipes are prepared for new directories only; no build, source freeze or gate ran. Typed-boundary fixture now synchronizes outer043D correctly; matching GREEN/recovery integration remains pending.

The typed R boundary regression now has a meaningful isolated RED on the fresh matching dev core: all nine prior edge groups pass; the new tenth fails at the missing actual wait1 request before numeric selector7. Native validation and both codec roundtrips succeeded before that operation. Later444/443/no-script7/single-F3/atomicity assertions and the full side/action matrix are authored for root?s subsequent GREEN run, not claimed passed. The compiler loan is returned, the owned test source is stable, and no shared source or oldl..q test was changed. Candidate3/full-gate/promotion status remains pending.

Root reports the saved special-pass/one-two script11 fix now passes all nine edge groups plus keeper coverage after the meaningful RED, including the authored both-side/action/result matrix. Independent review of the combined ACK finds bounded comparison inputs, explicit callback/known-zero semantics, copied-state atomicity, preserved attack444 and once-only numeric continuation; resume does not reapply the effect. A typed-boundary wait1?numeric7/compare?11 regression is authored in the owned edge file but not yet compiled during root?s flight wiring. It will require preserved444/443 and callback atomicity without a fake script7 ACK, while oldl..q tests remain unchanged. The proposed closure is86 paths; no staging, new build/host gate or promotion is claimed.

Root subsequently witnessed and fixed the known keeper-alias contradiction: normal phase56 now rejects inconsistent known445 or43E during ACK and writing, atomically, while absent optional aliases remain valid and stunned55 keeps inactive history. Both-side/all-four-result tests passed after the meaningful RED; keeper-alias-consistency-red/green logs preserve the evidence.

Two owned saved special-pass/one-two script11 regression groups now witness the intended RED: after valid both-codec construction and explicit ACK, the runtime omits the one defender F3 hit and accepts a missing possibly-hit sample. The seven prior edge groups pass. An earlier client-input boundary mistake was corrected and retained as QA-only chronology. Both sides/actions/results are authored; the failing first valid home pass/result0 case is the RED evidence, with full GREEN coverage pending root?s combined general-flight ACK fix. Only the owned test file changed, the targeted compiler loan is returned, and no final3 gate or promotion is claimed.

Candidate3 is in progress for newly observed keeper9 and flight11 presentation effects. The earlier71644-command retarget and all candidate2 clean/host receipts remain valid only at their frozen pre-v3 scope. Root reports the keeper9 wrapper?s focused hit/miss/atomicity tests GREEN; flight594/595/596 and native hit continuations are pending. Read-only review confirms the result-selected single callback runs before the old outcome, with strict samples separate from provisional/final E2. A possible malformed known445/decision-effect contradiction was sent to root for testing; no verified RED is claimed here. The proposed public closure is now85 paths, excludes149 unrelated files including Task010 level/penalty prep, and has no unresolved local includes or privacy/credential findings. Old008 guards and2045/638 literal metrics remain unchanged. No build, GUI, staging or promotion ran in this review; new candidate3 freezes/gates remain required.

Promotion is held for a newly identified original keeper9 presentation-effect gap; root owns its correction and a new final3 freeze will be required. Candidate2 host/compatibility receipts completed before mutation: Win32132/132 trilingual/two-aspect cases,150 input samples,264 current markers and66 identical save-state aspect pairs; Release SDL9/9 with8MiB; actual archived501/502 execution16/16 under L/M plus explicit N with atomic missing-provider stops. EN/AR goal59 pictures confirm the corrected help. The244 export artifacts alias the regenerated finalDebug manifest exactly. All413/473 source hashes,222 Task008 guards and92 SDK hashes matched at completion. No source edit, launcher promotion or complete-match claim follows from these bounded pre-fix results.

Matching final Debug focused gates now pass: provider T three groups with2334 malformed rejects/nine identities; codec15523/23; codec15614/14; home1556/6; scored-goal8/8. The same54 retained old sessions remain byte-exact; repeated checks are not added. Separate Debug SDL passes nine actual hidden dummy-video load/render/provider/replay guards with an8MiB stack. Its old-M25/25 picture visibly shows Older recording; three compiler warnings are retained. Source/core/SDK/recordings and both freeze maps remain unchanged. These are bounded synthetic/content/host checks, not live SDL play or new original CPU proof. Matching Release and remaining full gates are still pending.

Clean Debugfinal2 now passes364/364 build steps and128/128 hidden tests in58.86s, with assertions enabled and8MiB Window/CLI stacks. The413-input build freeze,473-input public-source/driver superset and222 Task008 guards all remain unchanged. Four existing NOMINMAX warnings are retained. This is the corrected-source Debug gate, not Task009 promotion: matching Releasefinal2, final original/old-byte/route/archive/current GUI/SDL and actual launcher gates remain pending. The first Release364/128 result remains a separate immutable pre-fix checkpoint.

Latest owning fixes now have scoped GREEN evidence: root reports three focused suites including nine special-runtime groups and37 home groups; the updated original field gate matches54/54 rows across six profiles, with five overlapping earlier callers. Its new hit uses a declared presentation random cut and does not prove an NMI producer. Independent review confirms one explicit field-effect ACK before reward/clock, atomic missing-sample rejection, known-zero handling and once-only phase advancement; home65 preserves the bounded physical cell without a fixture whitelist. A new413-input v2 freeze and473-input public-source/driver superset are recorded. At that review checkpoint, clean Debugfinal2 was still running; its completed result is recorded above, and no final promotion is claimed. The first clean Release remains the passing pre-fix checkpoint.

The first clean Release checkpoint passes364/364 build steps and128/128 hidden tests in55.58s, with all413 scoped source hashes and222 Task008 guards unchanged. Window/CLI retain8MiB stacks. This is a passing pre-fix checkpoint: a later genuine original recovery exposes an overstrict home65 guard when physical5FE retains a stale cell. Root is correcting that structural guard without changing the original cell. Keep this build and receipt immutable; fresh Release and Debug gates must use the corrected source. No clean Debug or SDL build started from this lane; launchers remain on Task008. The earlier dev Debug230/230 and128/128 are separate interim results.

The proposed public Task009 closure now lists78 explicit paths, including the new goalkeeper original driver, control/recovery bridge changes and their resolved header dependencies. It excludes146 unrelated untracked paths, including Task010 prep and AGY/editor/assets; no staging or commit occurred. The read-only audit finds no private-format, credential-pattern or root build artifacts. All222 Task008 build guards remain unchanged, both public launchers remain on promoted Task008, and the narrow runtime/phase literal metric remains2045/638. This is an interim source snapshot, not the final freeze.

Independent source review confirms that T clearance data is resolved explicitly from the pack and a simultaneous external provider is rejected. Keeper comparison synchronizes the captured cost/strength/effect/subtype aliases from its actual preparation result. The no-flight outlet now avoids dereferencing a missing trajectory and retires logical area setup while preserving HDC history. Existing runtime guards preserve outer position fractions when no trajectory exists. No compile or new execution gate was run during this review. Root subsequently reports four focused suites GREEN, including seven special-runtime groups and36 home groups, after meaningful tail-bridge REDs. Independent review of the new control/recovery admissions finds validated structural home-state checks, copied-state mutation, strict observation requirements and suppression of early input; the added branches contain no coordinate/clock/fixture allowlist. Those focused results do not replace final gates.

The latest reported Home T original/native checkpoint matches642/642 observations on frozen C678044B and the unchanged T pack:544 primary observations and98 separate actual AI-section observations across30 repeated original profiles. Both decoded codecs continue the comparisons. Assertion/duplicate rows and repeated profiles are included; these are not extra independent fixtures. Two natural area-stunned outcomes are included, with no DD11-stun bridge or complete-match claim. The earlier33 R-host GUI cases and127/128 immutable pre-fix Debug snapshot remain bounded historical results. Final clean Release/Debug, original lifecycle closure, routes/archives, current T GUI/SDL and launcher checks still await a stable source freeze. Overall progress remains unmeasured; next settle the remaining lifecycle review and repeat full gates. Suggested model: Sol high, with Astra high for independent review.

## 2026-12-01 - Task009 special-move provider in progress

The necessary C630/E688 clearance data is now an explicit lowercase t suffix: eight destination pairs plus distance (17 bytes) after unchanged S. Exporter tests pass10/10 after three new REDs; all eight l..s reexports are byte-identical and S32312/ed9e remains immutable. A fresh matching native gate passes three independent T groups, loads all nine l..t identities without implicit old-format clearance data, and rejects2334 malformed inputs; that count includes earlier R/S cases and is not additive. Zero/255 distance remain valid. Source/library/pack hashes and all222 Task008 build guards remain unchanged; privacy and the narrow2045/638 literal metric remain clear/unchanged. These are provider/composition checks, not new original caller or final Task009 proof.

Root accepted the bounded interim Arabic/Japanese special-menu pictures and corrected the observed pending-goal help in later Win32/SDL source. The33 oldR host cases do not verify that later fix or the finalT identity; fresh official T exports and frozen-host repeats are still required. Original bridge/aerial comparisons, final Release/Debug, route/archive, GUI/SDL and launchers remain pending. Overall progress is unmeasured; next settle those comparisons and freeze for full gates. Suggested Sol high; Astra high for independent review.

Context2 content correction is now explicit lowercase s: the private pack appends120 owning profile+9 row indices after the unchanged R suffix; it does not reuse the pass-defense +7 profiles. Exporter tests pass7/7 after three new REDs, and all seven l..r formats independently re-export byte-identically; original R32192/17b5 remains unchanged. A fresh matching Debug native reader gate accepts actual l..s, preserves all120 rows and eight distinct exact-byte content identities, and rejects2283 malformed inputs with unchanged source/library/pack hashes. This is a provider gate; original S aerial comparisons and final task gates remain pending. The new ShotContent/presentation ABI was rebuilt by root; no old-core/new-header link was used. WIP privacy/build guards remain clear and unchanged, with the narrow literal metric2045/638.

Frozen interim R Window78ce passes33/33 trilingual actual-prefix GUI cases: exact full-match/F5/resume, read-only Review,63 inner-button samples and66 current markers, with all204 official source files unchanged. Human outer defense metadata is preserved from official full-match exports. Prepared18 direct-goal registration matches genuine score/XP once; pending61/70/48 views do not fabricate strict presentation ACK observations. Root image review and a final S-bound host repeat remain required; no SDL run or complete match is claimed. Overall progress is unmeasured; next finish S original/native aerial checks and freeze for full gates. Suggested Sol high; Astra high for independent review.

Direct-home/scored-goal review found two provenance gaps and witnessed five malformed acceptance REDs before root corrected them. Independent matching-core QA now passes8/8: caller byte6 keeps its layout, no-decision direct goals bind story18/critical146, and actual keeper decisions use the shooting side across the kickoff side flip. Both codecs retain fractions, score/XP once, physical612 and HDC history without inventing flight/velocity for a direct stunned outcome. The same core again passes14/14 target155/156 checks and all54 old-session byte identities; scoped hashes remain unchanged. These are synthetic validation/runtime checks, separate from original lifecycle proof. GUI/SDL preparation lists27 planned Win32 language/flow cases plus bounded SDL guards, with no run claimed. Official full-match exports are now supported, but actual artifact manifests and frozen hosts are still required; human choosers need outer defense_menu and cannot be reconstructed honestly from bare sessions. Final Task009 gates remain pending. Overall progress is unmeasured; next finish original area/flight coverage and freeze for full verification. Suggested Sol high; Astra high for independent review.

Interim immutable regression preflight completed: clean one-job assertions-enabled Debug build364/364 passes, while the complete hidden-desktop suite passes127/128. Its sole failing suite is home-area shot session, with three captured pre-fix continuation/delegation errors; all127 other suites pass. The snapshot predates the already known live-source fixes, whose later focused home suite separately passes. This result is preserved as127/128, not converted into a final-head success. All54 retained old-session byte identities and222 Task008 build guards remain unchanged; all888 frozen public-source hashes hold. Window/CLI reserve8MiB; four existing NOMINMAX warnings remain. No further patch or baseline relaxation is advised from this snapshot; repeat all tests at final freeze. The explicit staging proposal is now74 paths including the new home-area original driver; no staging occurred. Full final lifecycle/build/route/archive/host/launcher gates remain pending; overall progress is unmeasured. Suggested Sol high; Astra high for independent review.

Latest original/native checkpoint: frozenB7FE609E matches30 story checkpoints (genuine first-use18 through70, once-only energy, direct goal48/options/kickoff/control, plus raw17 flag normalization) and22 away-human menu checkpoints (confirmation, B-cancel and61 denial). Both decoded codecs continue every row. This is a type1 story fixture, not a type32 story claim. Projection/knownness duplicates and cancel-consume observations are included; these scopes overlap prior95 state-row/helper scopes and are not added as independent fixtures. Full Task009 area/flight/runtime completion is still unverified. An independent interim Debug regression is now building from an immutable public-source snapshot in a separate private tree; it is not the final source freeze or promotion gate.

Latest independent preparation: home-area155/base142 checks pass6/6 on a copied matching Debug core for phases81/82/88 through both codecs, with HDC retained and each peeled bare142 payload rejected. Target-envelope14/14 and the54 old-session byte guards remain separate bounded checks. The read-only public staging proposal lists73 explicit Task009 paths and excludes146 unrelated untracked paths, including unregistered Task010 prep and new AGY/editor/assets; no staging occurred. Its native/default closure includes two required ROM-free inherited trace helpers and excludes unrelated optional Practice/Reference targets. WIP privacy checks find no private-format/root artifacts or credential patterns, all222 Task008 build guards are unchanged, and the narrow runtime/phase literal metric remains2045/638. This is not a final freeze or full gate. Original lifecycle, final Release/Debug, route/archive, GUI/SDL and actual launcher checks remain pending. Overall progress is unmeasured; next settle lifecycle proof and freeze before final gates. Suggested Sol high; Astra high for independent review.

Additional keeper-menu QA (2026-12-01): the validated synthetic restart shot now enters its actual human goalkeeper menu through client ACK/input. The existing three non-restart groups and ordinary restart actions0/1 pass; two new cases expose the restart handler's unsupported action2 branch for both eligible selection and unavailable-choice input. Both start states round-trip through both codecs before the tested operation. Root subsequently corrected the restart selection and the secondary result-validator guard after witnessed REDs; the registered six-group keeper runtime suite now passes in matching Debug. No full original restart-special lifecycle claim is made. A separate three-instruction controlled original prefix now confirms that the story zero-store changes062D while preserving dirty0628; this is separate from the genuine25-cut caller and is not a new full story/native comparison.

Latest checkpoint (2026-12-01,22:42 Riyadh): the unified public original gate freshly executes61,678 helper sequences and matches65,020 pure native commands, plus50 full-state ground-menu and45 field-execution checkpoints; both decoded codecs continue each of these95 state rows. Earlier helper/menu/execution reports overlap and are not added. These scopes do not establish complete area, story or flight behavior. Fresh matching Debug runtime, edge, keeper-runtime and story-module suites pass4/4; the edge suite now covers seven flows, including special-pass target preservation of all five inactive defender slots. Codec156 adds explicit HDC presence only where the existing inner payload lacks it; old155 forms remain unchanged. A prior unopposed-dribble test incorrectly expected pre-loader aliases after actual8F72 preparation; its assertions now follow the owning prepared cost/base writes while retaining the catalog-bypass and cursor checks.

The scripted-shot module has three meaningful stub REDs followed by synthetic normalization/preparation/direct-goal GREEN. A subsequent alias review found an implementation mistake: the story zero-store owns062D (`clock.ball_mode`), not0628 (`ActionContext.auxiliary`). A dirty-field test witnessed RED, then passes with062D cleared and0628 preserved; root's fresh four-suite checkpoint includes the correction. This remains a pure/runtime synthetic checkpoint, not the original25-cut story lifecycle comparison. Independent155/156 QA then passes10/11 adversarial groups and all54 old-session byte guards on an immutable matching Debug core. Its one failed positive case was a QA modeling error: it injected active `session.keeper_menu_action` instead of retaining inactive043D in `MatchRuntimeState.retained_defense_action`. Source review confirms the distinction; the failed report is preserved, with a corrected positive outer-state retention and negative active-intent case prepared. No production-validator correction is justified by that case. The corrected independent run now passes14/14 groups on the same frozen core, including actual outer043D retention through both codecs and target confirmation, active keeper-intent atomic rejection, bad candidate/recipient/prefix bounds and known-zero preservation. All54 old bytes and scoped source/library/fixture hashes remain unchanged. Truncation, lengths, nesting, HDC payload mutation,155/156 selection and malformed-target writer atomicity pass. No new full Task009 Release/Debug, original lifecycle, GUI/SDL, route/archive or launcher promotion gate is claimed. Overall progress remains unmeasured; a freely playable complete match remains unverified. Next: fix and repeat target-envelope QA, then complete original lifecycle and final task gates. Suggested Sol high; Astra high for independent review.

Task008 remains promoted at work commit `0ba359f`; both public launchers retain its verified build. Task009 now has an approved typed special-move provider schema, a standalone C++17 validator/stream reader and a private version-r exporter. Synthetic native tests pass after witnessed unimplemented RED, including malformed/truncated data, namespace tags, ordered duplicates and parameterized predicate operands. The exporter matches all179 owning ordered rules and the53 empty/62 field-list/3 scalar first-slot tags. Existing l..q re-exports are byte-identical to Task008 and the stable Q8 prefix is preserved. These are provider checks, not new full gameplay or session proof. The latest pure-selection gate freshly executes61,678 original helper sequences and matches65,020 native commands, including142 explicit namespace rejections and raw chooser start/poll checks. It includes the original61,442-helper scope plus236 keeper-action3 cases; earlier cached and mixed runs overlap and are not added. This proves no codec or full special-action lifecycle.

The owning home-roster predicate compares a full byte; its required argument is not bounded by the118-entry actor lookup table. A high-byte synthetic test witnessed RED before that validator correction. ROM-derived values and packs remain private. The first matching Task009 Debug core now passes actual full-pack provider checks: six old formats remain provider-free, shared immutable ownership and the exact Q8 prefix hold, and1,921 malformed cases reject, including every1,913 suffix truncation and move-vector bindings. Scoped source, library and seven pack hashes stay unchanged. Root owns runtime/save integration; full task gates have not run. Full Task009 integration, original/native chooser and execution comparisons, clean Release/Debug, save/replay, GUI/SDL and launcher gates remain pending. Independent codec155 review identified selected-defender/action and raw-subtype binding gaps, retained-restart validation recursion, a deferred legacy optional-action guard and actual-variant normalization consistency. Root corrected them after the initial seven-suite checkpoint. The corrected matching Debug core passes12 focused suites, then the independent private review passes22/22 adversarial groups and preserves all54 genuine old-session bytes exactly. Known zero/absent values, raw43E/stale cancel, nested/truncated envelopes, malformed namespace/stage/flags and malformed-state writer atomicity pass; source/library/fixture hashes remain unchanged. This is a schema/codec checkpoint before final runtime integration and full Task009 gates. The reproducible public full-state field-menu gate now freshly matches50 rows over the same seven genuine ground-field caller chains/five start states, continuing both decoded codecs every row. Correction: the earlier46-row cached subset omitted four normalization commands because of an oracle PC-shape check; its matches remain valid, but it did not prove normalization. The50-row run includes those commands. Its234-column projection contains232 represented values plus two unchanged external velocity references;14 read-only assertions and one logical cancel-consume duplicate are included. Earlier46-row and86-row reports overlap and are not added. Area/event branches and new attack debit/flight remain outside this gate. The no-catalog human-attack path now has an explicit chooser bypass: pure tests pass11/11 after witnessed RED, and the implemented phase path passes its matching Debug checkpoint after its empty-catalog RED. Cursor622 knownness is preserved; unopposed dribble remains an earlier runtime branch. A later four-suite phase/runtime/keeper/AI checkpoint passes. Independent edge QA then exposed special-pass43C/443 clearing at target entry; root corrected it after witnessed RED and all six edge groups pass. A seventh case now finds a legacy validation rejection at the56ACK target transition when all five inactive HDC slots are retained, before the suspected payload-presence loss can be tested. Separately, three keeper runtime groups pass real client Down/A, data eligibility, single debit/comparison, both codecs and atomic RNG/content rejection. These are interim checkpoints before final gates. Parallel Task010 preparation now has an isolated data-fed64-threshold XP/level helper in three new files, unregistered in current builds. After witnessed RED, standalone /W4 /WX Debug checks pass all65,536 synthetic XP words, all256 previous-level bytes, boundary/malformed cases, and190 retained original lookups plus three equality/lowering assignment observations (zero new CPU runs). This adds no campaign/roster/XP-award behavior or Task010 completion claim. Overall progress is unmeasured; a freely playable complete match remains unverified. Next: integrate the immutable provider and validate original menu/selection/preparation behavior. Suggested Sol high; Astra high for independent review.

## 2026-12-01 - Task008 verified and promoted; next009

Both root launchers now select `build/task008-msvc-final/captain-match-window.exe`, SHA256 `92baf70923938a4d08ee940b6e0d916d42c49943be775b77de6e074f8ed71f8c`. Play uses the verified private Q8 content. Review preserves each recording's L/M/Q identity and explicitly supplies the matching N restart provider only for old L/M; no implicit overlay or old-recording rewrite. Actual root-CMD Play(Q) accepts10 normal-timer samples and saves exact F5/end bytes. Actual Review restores L1294->1293->1294, M25->24->25 and Q10->9->10 frames with unchanged recording files and rules markers.

Clean MSVC Release and assertions-enabled Debug builds complete334 steps each; both full isolated CTest suites pass115/115. Unregistered keeper-provenance binaries also pass in both configurations. Native primary1294/alternate1890 input logs and approved start/end/stop saves remain byte-identical, with exact playback rendering.134 archived interval snapshots and separate legacy checks pass. Actual stored501/502 cases execute with L+N and M+N in sixteen scenarios/two saved advances each, plus sixteen atomic missing-provider rejects. No approved baseline changed.

The four corner coordinate/clock admission blocks and numeric execution handlers are replaced by structural legacy adapters and general restart kernels. New Q8 adds owning region, goal-foul and distinct wall/menu providers; all derived content stays private, and old formats retain their verified re-export/reader contracts. Current live one-two flags/fractions follow the original owning operation. The discovered old-M mismatch is resolved only in recording playback: current replay is tried first, then unversioned provisional recordings may retry four general historical transitions, accepted only on exact final serialized equality. Strict/original-backed and explicitly current-revision recordings cannot use that retry. New recordings write `recording.rules` revision2; malformed/future markers reject. The old-M source27 files remain unchanged, and historical replay shows a localized older-recording note.

Final Release original gates pass137 checkpoints over five SAME-CPU chains/three starting configurations, and all11286 cached canonical checkpoints across19 sections, with zero new CPU chains in the cached replay. The canonical source covers471 CPU chains/455 fixture configurations; older matrices and89/107 followups overlap and are not added. Both decoded CMJSESSION and CMJMATCH continue after every command. Controlled RNG/cooperative presentation observations do not establish original live timing, rendering or audio/NMI.

The final Window passes171 callback/save/resume/read-only Review scenarios plus six legacy/current-note views in EN/AR/JA. All159 expanded/scored/additional/followup starts contain byte-identical genuine source sessions;345 newly created recording markers have exact current-revision bytes. Actual one-two picker entry/cancel is reached from its preceding real state; bare538 is not claimed to reconstruct the omitted outer chooser. Root accepted selected final images, including RTL older-note and current-note absence. Both final SDL builds pass9/9 argument/load/render guards, including unchanged historical-M rendering and rejection when the same old expectation is explicitly marked current. SDL remains an English placeholder host; no full SDL gameplay claim. Three existing nonfatal SDL warnings remain. All verified Win32/CLI/SDL client stacks reserve8MiB.

The682-entry final source freeze matches except the two intended matching CMDs. Work branch, credential-pattern/private-format/root-artifact checks pass. The explicit274-path public closure builds the isolated Debug native Window and replay-compatibility unit in121 steps without unrelated assets/editor/site/Android work. Runtime literal count falls2065->2045 (RNG164/clock447/XY976); phase655->638 (0/127/334). This narrow metric is not a zero-hardcoding claim. Private authority includes final-stages, Lane A's25CA original reports and `gui-resume-20261201/final-launchers-1796144442908082500/verification.json`; consolidated ignored report: `build/task008-driver/gui-final177-replay92ba-report-20261201.md`. Earlier failed candidate/QA attempts remain archived. Overall progress is unmeasured; a complete freely playable match remains unverified. Continue009 special moves, then010..015. Suggested Sol high; Astra high for independent review.

## 2026-12-01 - Task008 replay compatibility verified in Debug; refreshed gates pending

Task007 remains promoted. Replay-only historical compatibility now passes focused checks while current live physics stays unchanged. The actual unmodified old-M25-input recording selects the historical replay path and matches all24 retained forward/reverse checkpoints plus start/end; all27 source files remain unchanged. Current exact replay is tried first, historical retry is restricted to unversioned provisional recordings and requires an exact final serialized match, and new rules-revision markers or strict/original-backed mode block that retry.

Debug WindowE215 passes six older-note/current-note-absence image checks. Root accepted Arabic/Japanese older-recording notes and English current-note absence; the old recording remains read-only. This resolves the prior scoped M discrepancy in Debug, not the complete final Release launcher gate. Sources were refrozen at16:49:32UTC (682 source/build/tool/launcher hashes), and the explicit public closure is274 paths including the recording revision header and dedicated tests. Root is rebuilding clean Release and Debug with115 configured checks; no new full-suite, final launcher or promotion success is claimed yet. All9534 candidate reports below remain interim. Overall progress is unmeasured; a freely playable complete match remains unverified. Finish the refreshed gates and actual launchers, then009..015. Suggested Sol high; Astra high for independent review.

## 2026-12-01 - Task008 candidate gates passed; old-M replay blocks promotion

Task007 remains promoted. The Task008 candidate completed clean MSVC Release and assertions-enabled Debug builds (331 build steps each), and both full isolated CTest suites pass114/114. Native1294/1890 inputs and all four approved start/end/stop/input files match exactly, including corrected whole-stage playback rendering.134 archive snapshots and the separate legacy checks pass. Unregistered keeper provenance also passes on both final configurations; Win32/CLI and both SDL builds reserve8MiB. The first primary render attempt had a QA argument-order error, preserved and corrected before the whole primary stage passed. No approved route baseline changed.

Frozen candidate Window9534e449 passes171 scoped EN/AR/JA GUI cases (135 prior scenarios plus36 from twelve genuine post-restart exports). The thirteenth export is byte evidence for an outer runtime chooser and is intentionally not started as a bare session; actual one-two entry/cancel is reached through the preceding real input path. All159 expanded/scored/additional/post-restart native starts contain byte-identical official source sessions. Root accepted selected final menu, active-preparation, picker/cancel images for bounded rendering. Both final SDL builds pass7/7 argument/load/render guards; this is no full SDL gameplay claim. Actual archived501/502 L+N/M+N execution passes sixteen scenarios/two saved advances each, plus sixteen atomic missing-provider cases, with unchanged sources and base identities.

Promotion is held by an actual root-CMD old-M replay failure. Play with Q and old-L Review pass; the previously retained nine-partner M recording fails its final checkpoint comparison. Private prefix checks and an exact four-input native capture locate the first state discrepancy at one-two entry, after three byte-identical checkpoints. The owning flags/fraction rule versus older provisional expectations is under original-source review; no conclusion or baseline rewrite is assumed. Both root CMDs were restored to007, and commit/push remain held. Two owned hidden error dialogs were recorded and closed through verified HWNDs; no process was forcibly terminated. Root chose a replay-only compatibility path: current exact replay is tried first; only an unversioned provisional recording may retry four general historical transitions, and acceptance still requires an exact final serialized match. New recordings carry a rules-revision marker; strict/original-backed playback and malformed/future markers cannot use the historical retry. The compatibility tests and fresh client-note verification are pending; all9534 candidate gates above predate this new source revision. Current live gameplay rules and every old recording remain unchanged.

Final Release original evidence passes137 checkpoints over five SAME-CPU chains/three starting configurations, plus all11286 cached canonical checkpoints with zero new CPU execution in the cached replay. Earlier89/107 followups and scoped matrices overlap and are not added. Original CPU, provisional callback/render checks and complete-match play remain separate claims. All ROM-derived packs/observations/saves remain private; the explicit272-path public source closure also builds the Debug native host in an isolated tree, preserving unrelated work. Resolve the old-M replay/fidelity contract, then repeat affected gates before promotion and009..015. Overall progress is unmeasured; a freely playable complete match, original timing/presentation and native audio/NMI remain unverified. Suggested GPT-6.2 Sol high; Astra high for the final compatibility review.

## 2026-12-01 - Task008 unified original proof; final candidate held

Task007 remains promoted; Task008 is incomplete. Fresh default original/native verification passes11286 exact checkpoints over471 executed CPU chains and455 distinct fixture configurations, across all19 declared sections and227/230/238/241-column projections. Every command continues from decoded CMJSESSION and CMJMATCH. This is frozen3BA923df/Q8 evidence, not the later source head. Earlier8128, regional/goal740, editor44, shot682, recovery56, wall610, free583, kickoff82 and keeper/options361 scopes overlap this unified capture and must not be added. It includes28 read-only return rows, one decoded-flight assertion and92 unchanged prepared goal-script request cores. Private authority: `qa-task008-20261201-lane-a/canonical11286-native-3ba-v1/verification.json`.

Latest post-restart proof on frozenA0B1936A passes137 checkpoints over five SAME-CPU chains from three starting RAM configurations: next home action, movement, away action, one-two picker/cancel and an active defensive prefix with authentic subtype/AI-loop writes. Both decoded codecs continue every command. This supersedes overlapping89/107-row scopes; read-only HDC assertions remain distinct from CPU advances. The same frozenA0B1 replays all11286 canonical checkpoints with zero new original CPU chains. Private authority: `post-restart-followup137-public-native-v4` and `canonical11286-cached-native-a0b1-v1` under the Lane A analysis root. Root froze sources after isolated focused18/18 passed; a later phase-only inactive pre-area role/helper and test diagnostics are included in that focused checkpoint. Clean serial Release/Debug builds are now root-owned candidate gates, not yet final successes. Exact1294/1890 recordings/playbacks,134 archives, legacy corners, final privacy/freeze checks, new post-restart GUI and matching launcher promotion remain pending. The earlier interrupted Release candidate is not final build evidence.

Frozen Win32 b1a37a7e now paints actual Continue/Tactics selection at40 with correct trilingual help, and honestly marks genuine41 tactics entry unavailable (complete tactics behavior belongs to011). Scored154 GUI54/54 and additional real41/keeper-goal59/outlet592/574/547 GUI21/21 pass scripted input, exact F5/resume and read-only Review. Phase9 cases stop at save/resume; they do not prove the next ordinary action. CLI retained-action9 guards6/6 and SDL argument/load/render guards7/7 pass, including actual Q/scored154 loading. These are bounded host checks, not full SDL gameplay, original numeric parity, original rendering, live timing or audio/NMI.

The latest frozen Win32 scope passes135/135 scenarios: expanded48, historical12, scored54 and additional21. All123 expanded/scored/additional native starts embed byte-identical official source sessions and matching full content identities. The earlier expanded43/48 run remains archived with five shutdown failures: Windows event records confirm process exceptions after the QA harness posted WM_CLOSE to all owned top-level windows, including IME/tooltips. Closing only the verified game HWND passes the targeted12 and complete48 reruns on the identical binary, without production changes. Root inspected six actual editor/options/tactics/outlet photos and accepts the bounded wording, geometry and rendering, including the corrected Japanese player-ID heading and excluded-carrier empty selection. This acceptance remains pre-P1 runtime evidence; final-head callback/ordinary-action checks require a new freeze.

Stable private Q8 and explicit N supplier copies were verified against unchanged source/export/native-reader/common-body evidence. They remain outside the checkout. Future Play/Review launcher changes are prepared by root only; current public launchers still use007. No implicit provider discovery or old-save-byte change is authorized. The proposed stunned-keeper R2 provider was stopped without production mutation after original causal traces showed CF59 clears the supplied stun before ordinary DD11-to8006.

Latest literal/privacy snapshot is a WIP observation from15:06:10UTC: runtime2045/phase638 versus007 baselines2065/655,679 source/build/tool/launcher hashes, work branch and no public private-format/root artifacts. It is not a settled final source freeze and must be refreshed after the pending runtime fixes. The explicit keeper+7/penalty cleanup correction in the earlier entry remains in force. Overall progress is unmeasured; a freely playable complete native match remains unverified. Finish008 gates, then009..015. Suggested GPT-6.2 Sol high for execution and Astra high for final review.

## 2026-12-01 - Task008 restart integration and current GUI gates remain unpromoted

Task007 remains the promoted Play/Review build; Task008 is incomplete. Goal/throw continuation, contact snapshots and structural legacy corner execution now share general kernels. Root removed the four coordinate/clock corner admission blocks and old numeric handlers; the five-event historical adapter instead consumes an explicitly supplied verified N provider. Old save content identities remain unchanged. Supplement supplier synthetic tests and actual private L/N and M/N loading pass; pack hashes remain unchanged. SDL and CLI `--restart-provider PACK` hosts now compile against the unchanged Debug library and each pass five actual argument/load guards. CLI saves preserve the base full identity; SDL dummy renders match with/without the provider and input hashes remain unchanged.131 library/header/host-source hashes match before/after. SDL retains three pre-existing nonfatal warnings; no warning-free or full SDL gameplay claim.

Fresh canonical original/native evidence passes8128/8128 exact227/238-column checkpoints across334 retained CPU chains on frozen boundary driver E2EC94B6. It includes the old7246 rows,818 rows over20 corner-contact chains and64 natural plain-foul rows; do not add the old matrices again. Both CMJSESSION and CMJMATCH are decoded before continuing every row. The declared complete matrix remains bounded restart coverage, with28 unchanged return duplicates and overlapping same-cell receipt fixtures. Ordinary shot-contact/keeper, regional/goal-foul session and special branches remain integration work; no complete restart domain or freely playable match claim. Cooperative scripts/frames, supplied RNG and presentation postconditions remain explicit.

Separate bounded regional/goal session proof on frozen FF9C/q8 passes740 exact238/241-column checkpoints across46 retained chains, including genuine goal choice/preparation/result states through582. Both decoded codecs continue after every command. The36 goal chains correlate with the value research and are not independent extra value-proof evidence. Genuine home/away editor exports on EF5F pass44 exact238-column checkpoints across two CPU chains, including actual script56-to-motion0 redraw; official prefix exports reuse those observations. These are interim checkpoints, not final-head or complete-match proof.

The separate P goal-foul value proof passes432648 native rows and1,054,098 original-compared scalar columns on value driver52E588 with unchanged P pack d7fd5a1f.2322 away-carry placeholder/API columns are checked separately as0, not claimed as original carry matches. Included36 correlated original chains comprise12 natural callers and24 explicitly labelled9366 RNG cuts,144 rows; do not add the earlier correlated-only run again. These stateless value commands establish no goal-foul session/save-codec coverage. Separately,16 original-only action-knownness tail chains (12 summary cases plus4 result2 continuations) record no043B/043D tail writes; this supports preserving inactive7..9 rather than inventing replacement values.

The new lowercase CMJSHOTo adds five variable-length ordered field-foul cell lists after N. Synthetic helper/parser RED-to-GREEN and exporter tests pass. Private extraction matches the owning40 cells, adds45 bytes, and preserves exact L/M/N re-exports and the first-fixture gate. The next lowercase CMJSHOTp adds44 dedicated bytes for physical goal-foul actions7..9, preserves old l/m/n/o exports, and reuses existing profile/strength data. Its native validator/parser and typed kernel focused tests pass; actual private L/M/N/O/P readers retain exact identities and raw hashes. Original whole goal-foul caller/result/score/recovery verification is still pending. O alone remains regions only; neither format is a full playable-match claim. Existing explicit legacy supplier still requires N, with no silent O/P overlay. Unreleased lowercaseq now appends eight bytes after unchanged P: the distinct A10 wall variation/threshold provider6 plus owning away goal-menu background/title2. The earlier six-byte q prototype was never promoted and is superseded. Actual old l..p re-exports and current l..q8 native readers retain exact identities/raw hashes. Dedicated A10 data is not aliased to the coincidentally equal P/A9 pair; shared icons/directions are reused only after owning-byte equality checks. This is content/reader evidence, not a full wall-result/caller proof.

New post-goal transport adds an explicit scored-goal caller marker in CMJSESSION154 (flag512), with old152/153 writing retained when false. B's589/154 focused16/16 checkpoint on61EF includes the marker/native roundtrip tests. Private QA layout checks pass5/5 for139/HDC/154; a genuine cached14-row139 export checks keeper9 with HDC[0,5]. Actual post-goal154 GUI and the remaining goal0 original caller path are not yet complete.

**Correction, 2026-12-01:** the earlier claim that CF4F preserves `KeeperRecoveryState.penalty` was wrong. That field aliases physical keeper+7/Y-low and must clear to0. Four fresh original-only cleanup cases preserve physical+5,+6,+8,+9, clear keeper+7 and clear status+10 for all22 players. B corrected the native begin operation and tests after a witnessed failure. Earlier passing suites predate this correction; they are not evidence for current final sources.

Fresh frozen308824c0/q8 passes all48 expanded EN/AR/JA scripted GUI cases plus twelve historical543/554/557 cases. All eighteen editor cases exercise actual options, valid/empty player selection, movement, X cancel/old-cell restoration, Z keep/Done, F5 exact resume and read-only Review; the actual selected player and target are now visible. All six582 callbacks execute: home582?556?65/base139, away582?556?551/base145, preserving actual keeper9 with genuinely absent HDC. Real HDC[0,5] is independently checked by an official cached14-row65 export, not fabricated into GUI fixtures. All48 native start sessions remain byte-identical to A's genuine exports and current content identities/hashes match. Fresh CLI retained9 six-case guards and continuation pass. Root image review remains required; two text-only refinements (natural Japanese move-player word order and 'No selectable player' for an excluded carrier) await a fresh image build. Earlier ec50/e513 failures remain archived. These are callback/save/UI checks, not original comparison parity, NMI/audio or final Task008 gates.

Current WIP metrics versus007: runtime2065->2045 (RNG164,clock447,XY976), phase655->638 (RNG0,clock127,XY334). Branch/private-format/root-artifact checks pass;678 source/build/verifier/launcher hashes were captured without a final freeze. The fresh combined focused Debug checkpoint passes16/16 on frozen EF5F9BD3, including q8/provider/readers, goal result1/2 session tails, editor-motion/shot-variant guards, provisional578 F5 provenance, keeper-choice priority, pure wall/flight helpers, old pass APIs and continuation/runtime/live clock checks. Root preserves inactive physical7..9 and rejects contradictory keeper choices. That checkpoint predates root's later standalone goal0 full-kickoff continuation GREEN and B's new586/587 wall-session integration. A later cached shot audit on8f602 matches682 exact238-column checkpoints across24 true original chains, including results0/1/2/3 and DD11-to8006 entry, with both codecs continued every command. Later cached wall proof on61EF matches610 checkpoints over29 retained original chains (25 duels/four clock edges), full238/227 columns and both decoded codecs every operation. Goal result1/2 recovery matches56 checkpoints over four natural HDC[0,5] chains with241/230 columns on BE137 and61EF, superseding earlier direction/reader failures without overwriting them. These cached checks are not new independent CPU executions. Later FEDF goal0 caller proof matches82 checkpoints through actual options/kickoff, and free-target proof matches583 checkpoints over eighteen retained true callers, including script62, area-before-script62 and zero-distance counter wrap/timeouts; both codecs continue every command. Earlier goal0 ordering failures remain archived. The latest FEDF focused16/16 checkpoint predates new runtime2/58 recovery REDs and optional presentation-move input changes; neither16/16 nor helper success is a full goal/shot/wall lifecycle or final-source gate claim. Older full Release/Debug106/106 and focused10/10 predate current cleanup/foul/host changes. Full final builds, original reruns,1294/1890 exact recordings/playbacks,134 archived sessions, legacy cases, actual corrected GUI and matching launcher promotion remain pending.

Private evidence: `qa-task008-20261201-lane-a/boundary7246-native-af9d-v1`, `keeper-cleanup-physical-alias-v1`, `qa-task008-20261201-provider-o-1796125708133912600`, `qa-task008-20261201-explicit-provider-1796125748353063900`, `qa-task008-20261201-provider-p-1796126126226003400`, `qa-task008-20261201-content-readers-1796126675928761000`, the private match-lab/SDL provider reports and ignored `build/task008-driver` reports. No approved baseline or launcher changed. Overall progress remains unmeasured; a complete freely playable native match, original presentation and native audio/NMI remain unverified. Finish008 gates, then009..015. Suggested GPT-6.2 Sol high; Astra high final review.

## 2026-11-30 - Task 007 verified; continuing Task 008

Matching launchers use `build/task007-msvc-final`, SHA-256 `218F4606DEF0BB17F68EA432250727CEEF29FD0AA089C9B114C1138C8F3BD350`. Full Release103/103 and Debug103/103 CTest passed;86 C++ binaries including manual keeper provenance, both PE stacks8 MiB. Native1294/1890 inputs/saves and exact playbacks remain byte-identical. Actual Play with new-M and read-only Review with both old-L/new-M passed.134 archived snapshots and two legacy cases retain exact bytes. No approved baseline changed.

General ordinary field encounters now handle both sides, human defense/AI choices, ordered prefix comparison, XP/loss/status/clock and result/recovery. General524..538 reuse existing save fields. Genuine nine-partner one-two picker, empty dialog, A/B and current cursor persist correctly; prepared pass/shot tails avoid duplicate cost/time. Five live native menu cases passed, including Arabic, full-prefix scratch/Back, named-home dribble and all-nine partner navigation. Actual saved538 reopened and rendered Arabic at partner7.

Fresh original proof17790 CPU checkpoints plus5270 strict duplicates =23060 native comparisons, including500 continuous field chains, raw11520,800 AI-prefix choices,160 energy preparations and pass/shot tails. Current keeperY/knownness follows actual writes; fresh DC07 coherence, ball fractions, strict presentation and preserved043D save boundaries are verified. Prepared acknowledgements remain provisional, not native NMI/audio/presentation. Invalid home raw0 fixtures were replaced with original-confirmed named raw4 without weakening production guards.

Runtime profiles2134->2065, phase657->655; decimal RNG/clock/XY164/469/1009->164/456/983 and0/127/350 unchanged.358-file manifest/privacy/branch checks passed; protected64 unchanged plus3 necessary client/UI deltas, manual keeper test separately audited. No AGY/localization/CHR/Practice source edits. match_clock_view build integration passed; live clock UI use is not claimed. See WORK_LOG and private qa-task007-20261130/handoff-final.json.

Primary still ends520/113, alternate12/96. Result4 restart delivery awaits008, specials009, full progression/active clock continuation010. No complete freely playable native match or fresh007 Linux success is claimed. Overall progress is unmeasured. Continue008 now after reading NEXT_TASK/queue/registry; suggested GPT-6.2 Sol high, Astra high for final review.

## 2026-11-30 - Task 006 verified; next Task 007

Matching launchers use `build/task006-msvc-final`, SHA-256
`BF2C918E789DC555AAEC4F7DE2C6548603E8DDDDE938126CD5BF3C003B7825A6`. Full MSVC Release99/99 and Debug99/99 CTest passed;82 C++ test
binaries covered. Both client stacks are8 MiB. Native1294/1890 inputs and saves,
exact playbacks,actual Play/Review and read-only replay passed with unchanged
baselines.134 archive snapshots and two legacy empty-area cases retain exact bytes.

Ordinary pass/one-two comparison, XP/loss/clock, interception/recovery, current
receiver snap, byte runner movement and loose races now share general kernels.
Main proof3032 original CPU checkpoints ->3708 native comparisons plus40 atomic
rejects and both saved-state codecs.640 additional area setups and controlled
empty-prefix flight/keeper chains justify structural state guards. Actual pending
human-choice selection supports general provisional no-choice area coalescing;
strict boundaries remain explicit. No route surrogate, save version/layout bump
or parallel AGY/localization/CHR/UI/Practice source edit. Literal comparison metric
falls262 runtime and143 phase. Three AGY helpers build-integrated; clock_view
awaits007. See WORK_LOG and private qa-task006-20261130 for counts and limits.

No006 Linux success: GCC compiler ICEs occur in unchanged files. Active615-bit128
pass-clock branch, authentic live NMI/sound and complete freely playable native
match remain unverified. Primary still520/113;alternate12/96. Overall progress is
unmeasured. Continue007 general field encounters and human/AI choices now, then
008-010 without routine confirmation. Suggested GPT-6.2 Sol high;Astra final review.

## 2026-11-30 - Task 005 verified; next Task 006

Matching Play/Review launchers use `build/task005-msvc-final`, SHA-256
`8920C429328604A947B1C4937F852A9FBB2C3424F3A742642C836C1B852E8E6E`.
Full MSVC Release 94/94 and Debug 94/94 CTest passed;77 C++ test binaries covered.
Both client PE stacks are 8 MiB. Exact native 1294/1890 inputs/saves/playbacks and
actual launchers passed; Review stayed read-only. 134 archived interval snapshots
retain exact bytes. Isolated Ubuntu Make all+check passed with `-j1` and 75 test
binaries; parallel linker failures remain an environment/build limitation.

A unified area-shot driver connects defenders, recovery/deflection races,
flight, normal/stunned keeper comparison and goal/catch/punch handoffs. 1298
original checkpoints match both pure and strict runtime (2596 native checks).
Strict zero-crossing clock provenance has three-boundary RED/GREEN coverage.
General opening and special rules match 19248 CPU comparisons across 612 fixture
combinations and controlled move catalogs. Wait queues match 4824 native rows
and captured original RNG/sound replays. Genuine waits are clock 3; clock 113 is
a clock-only controlled replay, not recovered native phase 520 sound history.
Sound self-containment evidence applies only to observed branches with explicit
CPU/mapper/ROM context. No native sound/NMI implementation is claimed.

Four verified registry modules were build-integrated, without editing their
sources; original PK/campaign/native-password fidelity is not thereby proved.
Three later AGY modules await the 006 boundary. Existing 50 protected hashes and
save formats are unchanged. Targeted literal profiles decrease 4 in runtime and 2
in phase_session; substantial legacy guards remain. See WORK_LOG and private
`qa-task005-20261130` for exact proof, failed attempts and limits.

Primary still ends 520/113; alternate 12/96. Complete freely playable Classic match
remains unverified and overall progress is unmeasured. Continue 006 general
pass/one-two/interception/reception/races now, then 007?010 without confirmation.
Suggested GPT-6.2 Sol high; Astra high for final review.

## 2026-11-30 - Task 004 verified and completed

Both Classic launchers use `build/task004-msvc-final`, executable SHA-256
`B3E89171EFC0903B1CAA00C9C91DEBE86D1D550F4B3681DBA01C0808F1838252`,
with8MiB stack. Independent MSVC Release passed86/86 CTest (all82 prior checks
plus4 new); all69 C++ test binaries are covered. Debug runtime and five
keeper/period/result suites passed6/6. Fresh primary1294/alternate1890 inputs,
saves and exact playbacks match baselines; promoted Play/Review checks passed.

General keeper entry/comparison/outcomes replace five cursor patches with the
original reset rule and preserve legacy sampled snapshots. Both keepers and
result codes are covered by2334 comparison +376 outcome CPU checkpoints;
30 native unsupported-choice checks are separate. Current keeper Y must be
observed, not inferred from kickoff. General period transitions match532
original comparisons, correct ET duration to90, support regulation180/210 and
stage-specific ties, and expose next kickoff or pending result/PK metadata.
Period/stage/opening-side/special flags and post-menu travel remain explicit
inputs. No new save version or route-specific phase was added.

Review fixes have failing-then-passing regressions. Complete CF32 scratch reset,
including area result and the whole XPslot10 alias, is original-verified;134
archived interval saves retain exact bytes under a narrow compatibility rule.
All42 protected UI/localization/Practice hashes stayed unchanged; no parallel
`classic_special_moves*` edits. Full evidence and boundaries are in WORK_LOG and
private `qa-task004-20261130`.

Live phase520/clock113 remains guarded; alternate ends12/96. A complete native
match, authentic scheduler/audio/RNG, special saves, result scenes, PK kicks and
campaign progression remain unverified. Overall progress is unmeasured. Next:
trace the authentic wait context, then integrate verified helpers with supplied
provenance. Suggested model GPT-6.2 Sol high. Stop after Task004.

## 2026-11-30 - Task 003 verified and completed

Matching Play/Review launchers use `build/task003-msvc-final`, executable SHA-256
`49B190A584A0BFB5AE270E46EFE4EB804B81C1AE2FD1CFE131D458FA30EE5B92`,
with8MiB stack. Independent MSVC Release passed81/81 CTest (79 earlier checks
plus2 new suites); full Debug runtime and new area-shot suites passed3/3.
The stale Debug fixture expectation was repaired without weakening gameplay.

Classic EN/AR/JA localization is wired, with English default and Arabic RTL
HUD/pitch geometry. Final render/checkpoint tests and all6 isolated real-window
shot/defender paint-gate cases passed. Fresh primary1294/alternate1890 native
inputs and saves remain byte-identical; exact playbacks and actual launcher
recording/review checks passed.

General pure post-loop normal opponent shots matched554 original CPU boundaries
through movement/XP, explicit script8 acknowledgement, attack clock, approach,
numeric flight and normal/stunned keeper entry. Five additional native guarded
arrival checks passed. Result2 recovery/restart and result3/action3 deflection
matched320 original checkpoints/118 cases. These reuse existing general phases,
preserve original fractions/stale cells where required, and reject unmodeled
branches atomically. Independent review's snapshot issues were fixed and closed.
See WORK_LOG and private `qa-task003-20261130` evidence for exact coverage.

Live phase520/clock113 remains guarded before authentic scheduler/audio/RNG;
the alternate route ends at12/96. No full native match/result is established.
Later defended-flight resolution, restart scripts and keeper/story/control
continuations remain incomplete. Overall progress is unmeasured. Next: trace
the authentic wait context before live integration; GPT-6.2 Sol high suggested.
Parallel `classic_result*` sources remain untouched. Stop after Task003.

## 2026-11-30 - Task 002 verified and completed

Matching Classic launchers use `build/task002-msvc-final`. The Windows client
reserves8MiB stack; independent MSVC/MinGW PE checks passed. Final Windows
CTest77/77, malformed v20/legacy snapshot tests and new area/keeper units passed.
Fresh isolated native windows and exact playbacks preserved both complete
1,294/1,890-input recordings and byte-identical saves; Play and Review passed
actual isolated launcher/recording checks.

General pure area-shot defender progression passed791 corrected original
boundary comparisons. Explicit presentation captures, skips, result0..4,
energy, contact/prefix clock pauses and isolated post-movement XP are covered.
Original area result1 preserves power; field-only loss/bit7 rules are separate.
Terminal routes are retained as pending handlers, and live phase520 stays guarded.
Keeper704 original traces support fewer coordinate/clock whitelist clauses;
integer Y provenance remains distinct from reused keeper duration/penalty bytes.

Parallel localization/tile sources were untouched. An extra assertions-enabled
run retained the pre-existing `test_human_shot` failure also seen in Task001;
required Release checks pass. See WORK_LOG for exact evidence and limitations.
Overall progress remains unmeasured; authentic scheduler/audio/RNG, later
terminal/shot execution and a complete native match/result remain unverified.
Next scope: that authentic wait context; suggested model GPT-6.2 Sol high.

## 2026-11-30 - Task 001 verified and completed

The matching Play/Review launchers use `build/task001-msvc-final`. Independent
MSVC build, final 77/77 Windows checks, 10/10 isolated teardown runs and separate
SDL placeholder/timer/checkpoint checks passed. Both automated native windows
matched all 1,294/1,890 earlier inputs and byte-identical saves; exact playbacks
and isolated launcher/recording-review checks passed. Root scratch artifacts
were archived outside Git.

Explicit E2/E3 provenance, compatible v20 saves and live placeholder invalidation
are implemented. A diagnostic cursor matches 20 captured wait updates with
carry1 assumed, requiring supplied field/RAM observations. It does not supply
the live scheduler or sound/RNG state. Review's two Important findings were
fixed; an extra malformed-save test is deferred. Private evidence and full
limits are recorded in WORK_LOG. Classic still stops at phase520/clock113;
defender/shot outcome, full native match and result remain unverified. Overall
progress is unmeasured. Next: authentic scheduler/RNG; GPT-6.2 Sol high suggested.

## 2026-11-30 - Paused after sound-state research

The tested native launcher remains stopped before the defender wait at phase520/clock113; both automated routes retained their baseline inputs/saves and all 77 Windows tests passed. A private C++ pilot matches 276 original updates of one sound channel, but is not integrated, complete audio, or a live scheduler/RNG. Original wait, shot outcome, full match and result remain unverified; overall progress is unmeasured. Work paused at user request.

## 2026-11-30 - Random-input freshness safeguard

The tested launcher preserves both automated native-window route baselines; the primary still stops before the original wait at phase520/clock113. An explicit safeguard can mark stale sampled random inputs and index unknown after an unmodeled frame, but is not wired into live play. Authentic related-memory check and all 77 Windows checks passed. Original scheduler/RNG, shot outcome, full match and result remain unverified; overall progress unmeasured.

## 2026-11-30 - Shared opponent-shot defender rules

Two reusable pure shot-defender helpers passed 556 controlled original CPU comparisons; neither is connected to live play. Both automated native-window routes matched baseline inputs and saves; all 77 Windows checks passed. The primary still stops at phase520/clock113 before the original wait, so shot outcome, full match and result remain unverified. Overall progress unmeasured.

## 2026-11-30 - Shared diagnostic field-slot kernel

The tested launcher retains the same primary phase520/clock113 stop; both automated Windows routes matched earlier inputs and saves. Shared movement logic now supports a diagnostic observed-input slot cursor, validated against four original rounds; it is not live scheduling or a production save format. All 77 Windows checks passed. Original wait, shot outcome, full match and result remain unverified; overall progress unmeasured.

## 2026-11-30 - Classic defender announcement

The tested native Windows launcher reaches a first-defender placeholder and stops before the original timed wait at phase520/clock113. Primary automated window matched 1,292 prior inputs; alternate window matched 1,890 inputs and final save. Both pending placeholders passed paint and reload checks; all 77 Windows checks passed. Original presentation/timing, defender outcome, complete match and result are unverified. Overall progress unmeasured.

## 2026-11-29 - Classic shot placeholder gate

The native launcher shows a pending shot-presentation placeholder before advancing to guarded phase80 at clock113. Automated windows matched the previous 1,290-input primary and 1,890-input alternate baselines; real-window tests verified full paint before acknowledgement and pending-save reload. Twenty-one focused checks and all 77 Windows tests passed. Original animation/timing, defender resolution, full match and result remain unverified. Overall progress unmeasured; work paused.

## 2026-11-29 - Shared shot subtype rule

The Classic launcher contains a shared ordinary-shot subtype fallback verified against 64 controlled original-CPU cases. Both automated native-window routes matched their prior inputs and saves; the primary still stops before shot presentation at phase79/clock113. Twenty focused checks and all 77 Windows checks passed. Original live presentation, shot outcome, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic opponent shot preparation at clock113

The tested native Windows launcher prepares the sampled opponent shot and stops before presentation at phase79/clock113. The automated primary window matched 1,289 earlier inputs; alternate replay and fresh window matched 1,890 inputs and final save. Twenty focused comparisons passed. The Windows suite was 76/77; separate Practice networking teardown failed in the suite and isolated retry. Original scheduler and RNG are reconstructed/native-driven; shot presentation/outcome, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic opponent shot choice at clock113

The tested native Windows launcher reaches the sampled opponent shot choice and stops before shot preparation at phase78/clock113. The automated primary window matched 1,288 prior inputs; alternate replay and fresh window matched 1,890 inputs and final save. Both windows paused/resumed after focus loss with no accepted-input differences. Nineteen focused comparisons and all 77 Windows checks passed. Original scheduler and RNG are reconstructed/native-driven; shot, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic final defense confirmed at clock113

The tested native Windows launcher accepts the sampled final defensive confirmation and stops before the opponent decision at phase72/clock113. The automated primary window matched 1,287 earlier inputs despite a focus pause/resume; alternate replay and window matched 1,890 inputs and final save. Eighteen focused comparisons and all 77 Windows checks passed. Original scheduler and RNG are reconstructed/native-driven; opponent action, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic final defensive confirmation boundary at clock113

The tested native Windows launcher prepares the second defensive choice, accepts held Confirm/release and stops on final Confirm. A fresh automated window matched 1,280 previous inputs; alternate replay and fresh window matched all 1,890 inputs and final save. Sixteen focused comparisons and all 77 Windows checks passed. Original scheduler and RNG are reconstructed/native-driven; final confirmation, opponent response, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic second defender confirmation at clock113

The tested native Windows launcher accepts the sampled second defender confirmation and stops before preparing the choice at phase71/clock113. A fresh automated window matched 1,279 previous inputs; alternate replay and fresh window matched all 1,890 inputs and final save. Fourteen focused comparisons and all 77 Windows checks passed. Original scheduler and RNG are reconstructed/native-driven; the opponent response, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic second defender movement at clock113

The tested native Windows launcher accepts the sampled second-defender direction, hold and release, then stops on Confirm. An automated window matched 1,274 earlier inputs; alternate replay and window matched all 1,890 inputs and final save. Both windows paused and resumed after focus loss with no accepted-input difference. Twelve focused comparisons and all 77 Windows checks passed. Original scheduler and RNG context are reconstructed/native-driven; defender outcome, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic second defender prompt at clock113

The tested native Windows launcher advances to the second defender prompt and stops on a direction input at clock113; held Confirm and release passed in an automated window. The previous 1,267 inputs matched, as did all 1,890 inputs and final save on the alternate replay and window. Ten focused comparisons and all 77 Windows checks passed. Original scheduler is reconstructed; defender outcome, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic goalkeeper choice at clock113

The tested native Windows launcher accepts the sampled goalkeeper choice and stops before preparing the next defender prompt at phase71, clock113. The automated window matched 1,266 earlier inputs; alternate replay and window matched all 1,890 inputs and final save. Eight focused comparisons and all 77 Windows checks passed. Original scheduler and RNG context are reconstructed/native-driven; second defender, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic defensive menu movement at clock113

The native Windows launcher accepts the sampled wait, direction, hold and release at the defensive menu and stops before Confirm. Automated window replay matched 1,251 earlier inputs; alternate replay and window matched 1,890 inputs and final save, with a focus pause/resume. A clean build passed six focused comparisons and all 77 Windows checks. The original comparison uses reconstructed scheduler/native-driven RNG; confirmation, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic defensive prompt at clock113

The tested native Windows launcher reaches a guarded defensive prompt after the sampled opponent one-two at phase69, clock113. A fresh automated window matched 1,250 prior inputs; alternate replay and window matched 1,890 inputs and final save, with a focus pause/resume. All 77 registered Windows checks passed. Original presentation context is reconstructed; input at this prompt, a full match and its result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic defender selection at clock113

The native Windows launcher reaches the sampled defender selection and stops before the defensive prompt at phase67, clock113. A fresh automated window matched 1,249 previous inputs; the alternate replay and fresh window matched 1,890 inputs and final save. All 77 registered Windows checks passed. The original comparison uses reconstructed presentation; full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-29 - Classic goal-area setup at clock113

An independently built native Windows candidate reaches phase65 at clock113 after the sampled one-two; a fresh window matched the first 1,248 inputs exactly and stopped before presentation on input1249. The alternate replay and window matched all 1,890 recorded inputs and the final save; the window driver reported a cleanup error after the window closed. All 77 registered Windows checks passed. Original presentation context is reconstructed; the goal-area menu, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic opponent12 return at clock113

The tested native Windows launcher completes the sampled opponent12 one-two and stops at the next goal-area transition at clock113. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls. The full suite was 76/77 due to separate Practice network teardown, which passed an isolated retry. Original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent12 one-two choice

The tested native Windows launcher selects the sampled opponent12 one-two and stops before execution at clock115. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original live timing, defender contact/return, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent12 decision

The tested native Windows launcher advances to opponent12's next choice at clock115 and stops before execution. Exact alternate 1,890-input replay passed; fresh window final save matched but one input differed. Both used automated controls; all 77 Windows checks passed. Original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent12 control

The tested native Windows launcher advances through opponent12 recovery to control-ready at clock117, then stops on the next input. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic defender contact recovery

The tested native Windows launcher crosses the sampled defender contact and reaches opponent12 possession at clock117, stopping before control. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. One focused Windows test needed a fresh standard worker thread after a stack overflow; the actual window crossed this specific contact without crashing. Full match, result and original live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic recovered pass preparation

The tested native Windows launcher reaches the sampled recovered pass preparation and stops before defender contact at clock119. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Preparation used a direct reconstructed original routine; original presentation, defender outcome, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic recovered pass defender selection

The tested native Windows launcher resolves the sampled two automatic defender choices and stops at pass preparation at clock119. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; Windows checks passed 76/77 due to the separate Practice network teardown. Original presentation/live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic recovered player3 target

The tested native Windows launcher accepts the sampled target after player3's recovery and stops before defender/pass resolution at clock119. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original scheduler/live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic recovered player3 Pass

The tested native Windows launcher accepts Pass after player3's loose-ball recovery and stops at attack execution at clock119. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original scheduler/live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player3 area menu after recovery

The tested native Windows launcher resolves the sampled loose-ball race to player3 and reaches an area menu at clock119, stopping on the next input. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Recovery uses reconstructed original scheduler/presentation; live timing, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic player9 pass flight

The tested native Windows launcher advances the sampled player9 pass through flight and stops before loose-ball resolution at clock119. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Reconstructed recovery facing, original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player9 target menu

The tested native Windows launcher accepts player9's sampled target and stops before pass resolution at clock119. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; Windows checks were 76/77 due to separate Practice network teardown. Original contest/live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player9 Pass menu

The native Windows launcher opens player9's action menu and accepts the sampled Pass choice at clock119, stopping before execution. The alternate baseline passed exact 1,890-input replay; a fresh window took different inputs. All 77 Windows checks passed. Original outlet scheduler/live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic outlet to player 9

The tested native Windows launcher continues the goalkeeper catch to home player9 at clock119 and stops before his next control step. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. The original outlet comparison uses reconstructed context; live timing, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic keeper possession at clock119

The tested native Windows launcher continues the sampled keeper catch to an outlet-choice stop at clock119. The alternate route matched all 1,890 baseline inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Keeper-position provenance, original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic keeper catch at clock119

The tested native Windows launcher accepts the sampled keeper choice and stops after a catch at clock119. The alternate route matched all 1,890 baseline inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Keeper-position provenance, original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent 13 goalkeeper presentation

The tested native Windows launcher advances the Right route to opponent13's goalkeeper presentation at clock119 and stops before a keeper choice. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent 13 possession

The tested native Windows launcher completes the sampled player4 pass and stops at opponent13 possession at clock122. The alternate route matched all 1,890 baseline inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original state provenance/live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player 4 Pass choice

The tested native Windows launcher accepts the sampled player-4 Pass choice at clock 122 and stops before attack execution. The alternate route matched its 1,890 inputs and final save in fresh window and replay. Windows checks passed 76/77; a separate Practice scene test passed on isolated retry. Original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player 4 menu

The tested native Windows launcher opens player 4's clock-122 action menu and stops on the next Left choice. The alternate route matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. Controlled original context, live timing, full match and result screen remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player 4 possession

The tested native Windows launcher passes from player 3 to player 4 and stops on the next X action at clock 122. Exact alternate baseline replay passed; a fresh alternate window took different inputs. All 77 Windows checks passed. Original comparison uses native-seeded scheduler/experience/recovery and aligned RNG; live timing, full match and result remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic player 3 Pass selection

The native Windows launcher accepts the tested Pass choice at player 3's clock-122 menu and stops before the following attack step. The alternate baseline matched all 1,890 inputs and final save in fresh window and replay. Both used automated controls; all 77 Windows checks passed. A projected scheduler value and later target/flight require further validation. Full Classic, result screen and original live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic player-3 action menu

The native Windows launcher opens home player 3's action menu at clock 122 on the tested route, then safely stops on the next input. The alternate route matched all 1,890 baseline inputs and final save in a fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original live timing, complete Classic and the result screen remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic interception at clock 122

The tested native Windows build advances the Right route through an opponent pass intercepted by home player 3 and stops at clock 122. The alternate route matched 1,890 baseline inputs and final save in fresh window and replay. All 77 Windows checks passed. Actual launcher startup and recording creation passed on an isolated desktop. Full Classic, result screen and original live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic control through clock 124

The tested native Windows build advances the Right route to an opponent pass choice at clock 124 and safely stops before execution. The alternate route exactly matched 1,890 baseline inputs and final save in fresh window and replay. All 77 Windows checks passed. The launcher points to the tested build; its isolated startup and recording check passed. Full Classic, result screen and original live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent control setup

The tested native Windows launcher reaches opponent control at clock 127 and stops at the next unsupported action. The alternate baseline matched all 1,890 inputs and final save in a fresh window and replay. The Windows suite was 76/77 due to the separate Practice network teardown; that check passed on isolated retry. Original live timing, full match and result remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic defended pass to opponent 20

The native Windows launcher resolves the tested corner defense and pass to opponent 20, then stops at an unsupported control phase at clock 127. The alternate baseline matched all 1,890 inputs and its final save in a fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original comparisons used controlled projections; full Classic, result screen and live timing remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic defender choices

The native Windows launcher accepts the tested two defender choices and held Confirm, then safely stops at opponent attack resolution at clock 129. The alternate route exactly matched its 1,890-input baseline and final save in a fresh window and replay. Both used automated controls; all 77 Windows checks passed. Original live timing, attack resolution, full match and result screen remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic corner defender prompt

The native Windows launcher plays the tested corner through to a guarded two-defender decision at clock 129. A fresh alternate window and replay exactly matched the 1,890-input baseline and final save. Both routes used automated controls; all 77 Windows tests passed. Controlled original projections cover the corner, not live timing or the full match/result. Overall progress is unmeasured.

## 2026-11-28 - Classic boundary restart

The tested native Windows launcher continues the third keeper rebound to a guarded boundary restart at clock 151. Exact alternate baseline replay passed; a fresh alternate window followed different inputs. The candidate passed 76/77 Windows checks, with the separate Practice network teardown failing. Controlled original tracing identifies an opponent corner, but its continuation, full Classic, result and live timing are unverified in the window. Overall progress is unmeasured.

## 2026-11-28 - Launcher identity correction

The launcher executable in the folder named `classic-native-20261128-samecell` is actually the newer third-keeper candidate, copied after linking during a concurrent build. That candidate passed 77 Windows checks. A fresh native-window run of a byte-identical immutable copy recorded matching hashes before and after and reproduced all 888 prior inputs and the final save. The previously recorded third-keeper choice stopped after a rebound at clock 151; the corrected original trace indicates a boundary restart. Full Classic, result screen and live original timing remain unverified.

## 2026-11-28 - Classic third keeper menu

A tested native Windows build reaches a third goalkeeper menu at clock 151 and stops on the next Right input. The alternate 1,890-input route matched in a fresh window and replay. Windows checks passed 76/77; the separate Practice network teardown failed. The launcher points to this build, and isolated startup verification passed. Full Classic, result screen and original live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic second rebound

The native Windows launcher continues through the tested second keeper rebound and stops on opponent 13's attack at clock 152. The exact alternate baseline replay passed; a fresh alternate window took different inputs. All 77 Windows tests passed. The next shot's ball fractions, original live timing, full match and result screen remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic second keeper choice

The native Windows launcher accepts the tested Right choice at the second goalkeeper menu and stops safely after the resulting rebound at clock 152. The alternate recorded-input baseline replay passed; a fresh alternate window took different inputs. All 77 Windows checks passed. Controlled original comparisons covered 32 waits, not live original timing. Opponent recovery, complete Classic and the result screen remain unverified in the window; overall progress is unmeasured.

## 2026-11-28 - Classic second keeper menu

The native Windows launcher reaches a second goalkeeper menu on the tested Right kickoff route and stops at the unsupported choice at clock 152. The alternate baseline passed exact recorded-input replay; a fresh alternate window had later input differences. All 77 Windows tests passed. The goal-area comparison used controlled original projections, and the full original recording did not contain the exact sampled state. Complete Classic, result screen and live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic opponent return at clock 153

The native Windows launcher now plays the tested Right route through an opponent one-two at clock 154 and safely stops after the return at clock 153. The alternate route matched its 1,890-input baseline and end save in a fresh window. Both used automated controls; all 77 registered Windows checks passed. Original comparisons used controlled projections; the following transition, full match and result screen remain unverified. Overall progress is unmeasured.

## 2026-11-28 - Classic defensive menu continuation

The current native Windows launcher passes the recorded defensive Down stop and reaches an unsupported opponent choice at clock 154 in an automated window run. The alternate baseline passed exact 1,890-input replay; a fresh window followed different inputs after focus loss. Windows checks passed 76/77, with a repeated unrelated Practice network teardown failure; Classic runtime and window checkpoint checks passed. The complete match, result screen and live original timing remain unverified; overall completion is unmeasured.

## 2026-11-28 - Classic catch and further decisions

The native Windows launcher now reaches a goalkeeper catch and further home action menus on the tested kickoff route; the actual Right follow-up run stops at clock 160 on a defensive-menu input. An alternate kickoff route repeated its prior 1,890 inputs and clock-96 stop. Both used automated window controls; 77 registered Windows checks passed. Controlled reference comparisons cover the catch/outlet and selected pass, not the entire later run. Full Classic, result screen and live original timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic keeper choice

The native Windows launcher reaches an interactive goalkeeper choice on the Right+Down route. An automated window selection produced a catch and safely stopped before its continuation at clock 161. The alternate route reached the same final save as before, and a separate exact baseline replay passed. The candidate passed 77 registered Windows checks. Controlled reference work traces the catch onward, but that continuation, full match and result screen are not yet verified in the window. Overall progress is unmeasured.

## 2026-11-28 - Classic goalkeeper presentation entry

The tested native Windows launcher reaches the goalkeeper presentation entry at clock 161 on the Right+Down kickoff route and safely stops before interactive keeper choice. The alternate Left+Down route repeats the prior clock-96 stop after another home action menu. Both are automated window routes; all 77 Windows tests passed on the clean pinned build. A controlled keeper-result mismatch remains under investigation. Full Classic, result screen and original live timing remain unverified; overall progress is unmeasured.

## 2026-11-28 - Classic post-return decision

The latest Windows native candidate passed 77 registered tests and repeated both kickoff pass routes in the window. Right+Down advanced through the opponent's one-two to a guarded stop at clock 165; Left+Down matched its earlier end save and stopped at clock 96 after reaching another home decision. The launcher points to the newer verified candidate. Controlled original comparisons use projected state and imposed random values. The goalkeeper continuation, full time and result remain open; overall progress is unmeasured.

## 2026-11-28 - Classic Windows checkpoint

The native Classic launcher now uses the verified `classic-native-20261128` build. Automated window play reproduced two kickoff pass routes: Right+Down passed the prior clock-168 stop and completed a bounded opponent one-two before a guarded stop at clock 167; Left+Down reached another home decision and reproduced its previous stop at clock 96. All 77 registered Windows tests passed. The original comparison uses a reconstructed CPU state, not a continuous recorded match. The next Right+Down decision, full match and result screen remain open; the subsequent controlled field-round comparison matches after correcting an injected random value. Overall progress is unmeasured.

## 2026-11-27 - Packaged five-pass objective

The Windows Rebirth package was operated through its real controls on an isolated desktop: an authored Arabic five-pass challenge awarded 37 points on the fifth pass, did not award them again on the sixth, and replayed a complete 0-2 practice match. The packaged Cedar Cup editor also recorded and reviewed a complete goalkeeper-enabled practice match after an Arabic scene edit. Both were automated, not manual hands-on sessions. Full Classic, newest Linux changes and mobile releases remain unverified. See `CLI_HANDOFF.md` and `WORK_LOG.md` for details.

## 2026-11-27 - Rebirth playtest recovery

On Windows, the source editor now retains a new playtest if an old recording is locked and normally selects the recovered recording when reopened. A real file lock and hidden automated match checked recovery, resume and replay. The refreshed offline Rebirth package started and rendered an Arabic kickoff. Visible frozen-editor recovery and newer Linux behavior remain unverified. See `CLI_HANDOFF.md` and `WORK_LOG.md` for coverage and limitations.

## 2026-11-27 - Windows practice and editor verification

The offline Cedar Cup editor rejects damaged scene images during export, and its packaging script checks imported C++ runtimes. The verified Windows archive starts the editor and preview and runs the automated native result check without development Python on PATH. Automated practice matches covered a controlled keeper save, three outlet choices with eleven-player teams, and win, draw and loss results; the relevant recordings replayed. The source preview opened the correct ending through the actual process-completion event for each result, using a hidden-launch wrapper. Visible editing and play, complete Classic matches, Linux for the newest option, and mobile releases remain unverified. See `CLI_HANDOFF.md` and `WORK_LOG.md` for exact scope.

## 2026-11-27 - Optional practice goalkeepers

The Rebirth and scene editors can enable the shared practice goalkeeper rules. The packaged Windows client recorded an opposing goalkeeper save and replayed a complete shortened match. Existing recordings replayed on the updated engine. Windows automation and C++ tests passed. Visible desktop interaction and the Linux build for this option remain open.

## 2026-11-27 - Packaged editor match verification

The extracted Windows package opened an exported original game and reached its ending after a complete automated 0–3 match. The 37-point reward and all 689 recorded ticks replayed successfully. Ten additional replays produced identical summaries on the selected processor. The Windows match-window suite passed 41 checks with six skipped. The packaged route used hidden windows and paused once when focus changed. A visible playtest remains open.

## 2026-11-27 - Movable original game folder

The Cedar Cup editor exports the scenes, art and match files used by a draft. The exported folder reached its closing scene and replayed after relocation on an Ubuntu virtual display. Windows automation checked export and rollback. The offline Windows package started its editor and preview and rendered the Arabic kickoff. The latest workflow awaits a visible Windows desktop retry.

## 2026-11-27 - Closing scene after the result

The original Cedar Cup can show a closing scene after the user confirms full time. An Ubuntu virtual-display run covered the full flow and reopened the recording. Windows automation checked the native completed and early-close paths. Visible Windows verification of the new closing scene remains open.

## 2026-11-27 - Linked opening and visible match result

The original Cedar Cup sample can run two authored scenes before kickoff. A visible shortened Windows match reached full time and reopened with the same result and reward. This verifies the original Cedar Cup flow from a linked opening through the result, using scripted keyboard input in the visible windows.

## 2026-11-27 - Visible Cedar Cup recording review

The Windows scene editor now opens the most recent recording from the same session. Visible keyboard play and replay both showed the five-pass goal and 37 points with Arabic selected. The visible test covered the opening and first-half passes. The short full-match evidence below used a hidden window.

## 2026-11-27 - Editable Cedar Cup pass objective

The original Cedar Cup scene editor now previews changes to the number of passes and the reward from the same screen. The match uses the new count in Arabic, English and Japanese. A scripted Windows playtest verified zero points through four passes and a single 37-point award on the fifth. A short test match reached full time and the recording reopened at its 0–3 result with 37 points. The source files were preserved. A manual playthrough of the edited match remains open.

## 2026-11-26 - System reliability concern

Independent synthetic calculations intermittently returned incorrect values on logical processors 4 and 5, which Windows reports as siblings on one physical core. The cause is not established; game and emulator test results should be interpreted with this limitation. See `CLI_HANDOFF.md` and `WORK_LOG.md`. The earlier experimental CPU halt is not yet proven to have the same cause.

## 2026-11-26 - Experimental reliability blocker

The private instrumented emulator core has intermittently halted on a long recorded route, including once with all experimental substitutions disabled. Individual long comparisons passed, but repeatability is not established and the cause is unknown. The normal original-game launcher continues to use the stock core. Resolve this before treating the experimental full-route comparisons as reliable; see `CLI_HANDOFF.md` and `WORK_LOG.md`.

## 2026-11-26 - Three-rule recorded match comparison

In a private emulator-backed experiment, translated pass-distance, ball-velocity, random-decision, control-travel and final speed-lookup steps ran together through one recorded first match. All 102,400 original game-state and audio hashes matched in automation. Earlier speed-loader steps and mapper handling still ran as original instructions. This is not a standalone native match or a manual window playthrough. The emulator still provides the rest of the game and hardware. The regular launcher remains on the original core. Other results, story routes and exact visual fidelity remain unverified. See `CLASSIC_PROGRESS_INVENTORY.md`, `CLI_HANDOFF.md` and `WORK_LOG.md` for scope.

## 2026-11-26 - Recorded original match completed

One automated original-game route has reached halftime, the 1–0 final whistle and the next story segment. The SDL reference host reproduced its final state. A separate full-route comparison matched every saved state and audio hash with two translated routines active inside the emulator. This is a measured milestone for the reference and translation method, not a complete standalone native game or a manual full-match window test. Other outcomes, matches and full-story behavior are unverified. See `CLI_HANDOFF.md` and `WORK_LOG.md`.

## 2026-11-26 - Two native routines in the reference experiment

An experimental emulator-backed translation runs the pass-distance routine, its helper and the ball-velocity routine as compiled steps, using project C++ results where covered. Together they matched every state in two recorded 1,400-frame pass routes. Forced-interrupt and artificially timed save/restore checks also matched selected original scenarios. The emulator still supplies the rest of the game, bus access and hardware; neither a standalone native game nor a complete match has been verified. The public launcher continues to use the original core, not this private experiment. See `CLI_HANDOFF.md` and `WORK_LOG.md` for coverage and limitations.

## 2026-11-26 - Keeper-origin pass boundary

The native pass CPU boundary covers supported goalkeeper origins as well as field origins, with controlled original-CPU comparisons. Other goalkeeper outlets retain the original emulator fallback. Actual keeper-catch playthroughs, direct whole-routine substitution and a complete match remain unverified.

## 2026-11-26 - Verified native pass boundary

The project has a native pass-distance CPU boundary, tested against the original in controlled offline cases and alongside a running original emulator in a single saved encounter. The original routine still runs during these shadow comparisons. Audio timing, interrupts and intermediate events must be handled before the native boundary can safely replace it in live play. Two recorded pass routes also match the original emulator at every saved frame in the reference host. A full match and story remain unverified.

## 2026-11-26 - Original-game reference application

An SDL/libretro reference window now displays a locally supplied original game. Actual Windows checks showed the original opening and, from a separate saved encounter, a match decision where a directional input selected pass. Confirming that pass, a complete match and the story remain unverified. The window still executes the original game through the emulator; it is a starting point for the native translation, not a finished port. The existing native engine and editor remain separate and preserved.

## 2026-11-25 - Editable second game folder

The Windows scene editor opens the Cedar Cup folder and previews its Arabic opening and custom lineup in the native match window. The first completed pass awarded one point, then three after editing the draft and starting again. Classic and Cedar Cup use the same executable with separate match rules. A Classic pass matched 400 accepted input rows across the previous and rebuilt Windows windows. The folder-to-match flow has Windows verification.

## 2026-11-25 - Desktop Rebirth editor packages

The Saved Playtests packages also support exporting a named recording and reviewing a chosen file. Actual Windows and Ubuntu packaged editors opened a chosen recording, preserving the current draft and resume slot. Ubuntu’s exported Arabic-named recording replayed the fifth-pass award. Windows also exported an Arabic-named file through its native Save dialog.

New Classic Windows kickoff runs exercised two different pass targets. One reached player 4 and subsequent decisions before clock 96. The other stopped at clock 172 on the possession handoff after opponent 12 won a loose-ball race. Windows and Linux use a shared recorder for accepted inputs and checkpoints. Windows also captures the first stopped screen automatically.

Fresh Windows and Ubuntu 24.04 offline packages opened the editor and reviewed a previous match. On Ubuntu the packaged game earned a full-match recovery reward in the second half and preserved it on the result screen. The Windows package displayed the authored deadline and opened its bundled game in replay mode. Independent native Windows and Ubuntu runs agreed through a two-goal match, including deadline expiry and a second-half award. Mobile device and macOS launch verification remain pending.

## 2026-11-24 - Rebirth edit and play on Windows and Linux

An editor launches unsaved changes directly into the Rebirth practice fixture. Two desktop window runs each awarded 250 points on the fifth pass after paying zero through four. A separate Windows run completed an authored match through the result and rematch. Difficulty, dribbling speed, both display ratios and Arabic descriptions have preview coverage. The scoring milestone is scoped to the original Practice fixture.

The same Rebirth scenario can now use three original Practice fixtures. Each reached full time in Windows and Ubuntu window tests. Harbor–Summit and Slate–River also completed 20-minute Linux window runs after reopening at halftime with their authored rewards intact.

Windows and Linux used identical inputs in 4:3 and 16:9 through a complete Practice match. The Linux window used the Arabic on-screen controls with a mouse to pass, save and resume. A macOS bundle definition and Android development project are present. The Mac build and Android installation and device playtests are pending.

Windows and Linux Classic windows reached the same 0–0 clock-96 checkpoint from kickoff on two different pass routes. The Windows run reached the same save in both framing options. Classic has yet to reach halftime from kickoff in one run. The full-time result and a second complete fixture remain pending.

## 2026-11-23 - Native checkpoint resume and window verification

The Windows development window can reopen content-verified native match saves. Two teammate passes from the kickoff sequence still stop at the reception check. A pass into space and sustained player movement reached a later action menu. The longest scripted run from kickoff passed again, confirmed decisions for two defenders and reached an unsupported opponent choice at clock 103. Starting from a separate prepared save at clock 151, the window reached halftime, second-half kickoff at 0-0, and clock 164 in the second half. A continuous Classic run from kickoff through halftime remains open.

## 2026-11-23 - Shared Practice starter and recovery

The Windows transfer kit includes a two-minute shared Practice match and the existing 20-minute match. Two scripted Windows windows on one PC recovered from a wrong kickoff and a halftime reopen, then drew 0-0 with identical recordings. A separate SDL window reproduced the wrong kickoff and displayed the recovery instruction. The 20-minute Windows run also finished 1-0 after an Away reopen at halftime, with all 24,040 steps matching. The next shared-play checkpoint requires two physical computers.

## 2026-11-22 - Transferable shared Practice kit

The portable Windows archive ran the host and player windows from separate extracted folders. A Windows and Ubuntu match used the host's private Wi-Fi address, restarted the host at halftime and finished 1–0 with identical recordings. The archive is ready for the next check on two physical computers. This session used one PC and a Linux guest.

## 2026-11-22 - Shared Practice pacing and recovery

Windows and Linux Practice windows completed a 1–0 match. They also reached full time after a lost pass confirmation and after the host restarted during a shot. The optional buffered connection kept an eight-minute match close to its normal pace under 90 ms of simulated round-trip delay. The host and both windows agreed on the result and every recorded input.

The Windows and Alpine Linux builds finished an 11-a-side Team Play match with the Windows setup in Arabic. They also completed twelve 20-minute fixtures and agreed on all 290,361 recorded steps through the final standings. A portable Windows build finished solo and shared matches. These tests used one physical PC with Linux guests. The two-computer match remains the next shared-play checkpoint.

## 2026-11-21 - Original Practice shared over a private address

The Windows window and Linux SDL window completed a shared match over a private connection between Windows and a Linux WSL2 guest on the same PC. Reopening one client or restarting the host at halftime preserved the match and produced matching full-time recordings. The SDL window also recovered from an initially unreachable host. Play between separate physical computers, public invitations and matchmaking are pending.

## 2026-11-20 - Linux ARM64 development build

The Linux ARM64 engine and SDL window ran under QEMU. The window completed a 1–0 match with normal keyboard inputs. Windows replay reached the same result. The ARM64 host also agreed with Windows and Linux windows through a full shared match. Physical ARM hardware, macOS and Android remain pending.

## 2026-11-20 - Two-window shared play on Windows and Linux

The native Windows and SDL windows on one computer played a two-match series through the final standings and agreed with the host's recording. Windows and Linux tests verified that a window can reconnect, and two SDL windows finished after restarting the host at halftime. The five-second clock test took 5.5 seconds after fixing a scheduling delay. Play across separate computers, public invitations, and matchmaking are pending.

## 2026-11-20 - Pass directions and shared-match recovery

New Practice matches can browse teammates in either direction. Two window routes completed different passes and gave the receiver another action. Earlier recordings still replay. An automated test recovered the shared match after a halftime reconnect and a host process restart. Play between two graphical clients and public matchmaking remain pending.

## 2026-11-20 - Local Versus setup, saves and gamepads

The main setup offers a single match or series for both solo Practice and Local Versus. The Linux window verified separate save folders, Arabic keyboard controls, and two virtual gamepads through full time. The two gamepads kept their sides when one was unplugged and reconnected. A separate two-connection loopback test verified how a delayed input and reconnect are handled. Online invitations and matchmaking remain pending.

## 2026-11-20 - Full-match synchronization proof

Two original practice engines replayed a complete two-player match over loopback, including restarting one engine from a halftime checkpoint. Independent Linux and Windows builds agreed with the live match recording at all 242 ticks. This checkpoint covers local development synchronization. Online play still needs separate client connections and invitations.

## 2026-11-20 - Local Versus

The practice engine can play a match with two people sharing a keyboard. Both input streams can be recorded and resumed. The Linux window verified both players through full time, and the Windows CLI replayed that match. Online invitations and matchmaking remain pending.

## 2026-11-20 - Defensive match stats and Visual Studio release

The full-time report shows saves and fouls when the rules support them. The Linux window verified one of each, and the Visual Studio release build rendered the same result. The Windows and Linux match engines agreed across 108 generated matches using 3 to 11 players per side.

## 2026-11-20 - Goalkeeper possession after a close dribble

The keeper can now collect a dribble within reach in the marked area. Linux window play verified the change of possession, a subsequent player decision, and full time. Windows replay matched the result.

## 2026-11-20 - Penalties

Fouls in the marked area can lead to an aimed penalty or a keeper save. The Linux window verified both outcomes through full time, with Windows replay matching each result.

## 2026-11-20 - Fouls and free kicks

Team play distinguishes tackles from behind and restarts with a free kick. The Linux window verified both teams taking a free kick and reaching full time. Windows replay reproduced both outcomes.

## 2026-11-20 - Shared teams across fixtures

Practice Series can pair reusable team files. The same team data works on either side of the pitch. A saved series can finish even after its source files are removed. The Linux window and Windows replay verified this with two fixtures.

## 2026-11-20 - Custom fixture team names in UTF-8

Custom team names can use Arabic, Japanese, or other printable UTF-8. Recordings keep the original names. The Linux SDL Unicode window and Windows native renderer displayed a fixture with mixed Arabic and Japanese names.

## 2026-11-20 - Shared startup for matches and series

The desktop setup screen can select Match or Series. Both use the same rules, controls and challenge choices. A single save folder can offer the latest match or series according to the menu choice.

## 2026-11-20 - Ball-recovery challenge

Practice Match and Series can track a defensive challenge before halftime. The Linux window verified completion, missed progress at halftime, and reset on rematch. Windows replay confirmed both recorded outcomes. Overall engine completion is unmeasured.

## 2026-11-20 - Opponent passing decisions

Team play looks for a clear advancing outlet when the opponent is under pressure. A Linux window route verified the outlet and finished the match. An automated comparison covered the same position with both outlets blocked. Overall engine completion is unmeasured.

## 2026-11-20 - Team movement and touchline tackles

Team play adds off-ball positioning and lets tackles near a touchline give either team a throw-in. The Linux window verified a home throw-in, a completed restart, and full time. Windows replay confirmed the same result. Overall engine completion is unmeasured.

## 2026-11-20 - Practice rules selection

Practice Match and Practice Series setup expose the three sets of rules in the Windows and SDL clients. The direct launch options and saved recordings still use their original rules.

## 2026-11-20 - Touchline and corner restarts

The original Practice Match and Series offer goalkeeper rules with throw-ins and corners. Two Linux window routes resumed after an opponent throw-in and after a home corner and reached full time. Windows replay reproduced both full-time states. The opponent currently keeps the ball inside the touchlines during its own play. Overall engine completion is unmeasured.

## 2026-11-20 - Goalkeeping practice rules

The shared practice engine supports aimed shots, goalkeeper saves and goal-kick restarts through full time. The Linux window verified a user-controlled save in a 1–0 win. Windows and Linux share the goalkeeping recording format. Overall engine completion is unmeasured.

## 2026-11-20 - Series schedule picker

Practice Series can choose a prepared schedule from setup on Windows and SDL. Single-match setup, fixed schedules, and saved-series continuation remain available. Overall engine completion is unmeasured.

## 2026-11-20 - Data-defined Practice Series

Windows and SDL can play a schedule of two to twelve built-in or custom fixtures, including a change in roster size between fixtures. Saved series include all their fixture data. Overall engine completion is unmeasured.

## 2026-11-20 - Saved Practice Series

Practice Series can restore the saved fixture and cumulative results from setup. Linux window play verified reopening the second fixture at a pass menu and reopening the final series summary. Windows and Linux use the same save format. Overall engine completion is unmeasured.

## 2026-11-20 - Playable Practice Series

The shared practice engine plays three consecutive fixtures and carries the player's wins, draws, and losses to the final summary. The Linux window completed the series with keyboard input. Windows and Linux automated checks covered progression and the running record. Continuing a series after closing remains open. Overall engine completion is unmeasured.

## 2026-11-19 - Reusable Practice Match with saved play

Practice Match supports custom fixtures with three to eleven players per team, full-time statistics, a pass challenge and saved-match continuation on Windows and SDL. Linux window play verified both opening pass targets across fixtures, completed games through full time, rematches and continuation from a saved pass menu. Hidden Windows tests covered setup, saved-match recovery and replay. Arabic and Japanese are available in the optional SDL Unicode build. The portable client also accepts gamepad and on-screen controls.

The Classic development window still has unsupported routes before a full match can be verified. Android and macOS builds remain pending. Overall engine completion is unmeasured.

## 2026-11-18 - Complete original Practice Match on Windows and SDL

Earlier Windows live play reached full time with Harbor versus Summit, Slate versus River and Quarry versus Vale. The current Windows startup selector and its English, Arabic and Japanese screens have offscreen and automated coverage. Live play from the updated localized Windows selector remains pending.

The optional English SDL2 client builds on Linux and Windows. The Linux X11 window accepted both opening passes in separate runs and played Quarry versus Vale through the 1–0 result and a rematch. The SDL and Win32 clients share match rules, capture and replay. SDL localization remains pending. Overall engine completion is unmeasured.

## 2026-11-18 - Live win, loss and draw results

Practice Match now has live examples of a Slate win, a Harbor loss and a Slate draw. The 20-second Slate match used both opening pass targets, continued from 1–1 at halftime and finished 2–2. The Windows recording of the earlier 1–0 match also replayed on Linux. Windows provides the graphical Practice Match client. The Linux verification covers the portable simulation and replay tools. Overall engine completion is unmeasured.

## 2026-11-18 - Both original practice lineups playable through full time

Windows live runs completed Harbor versus Summit and Slate versus River through both halves, the result and a rematch. In the five-second Slate run, a player-scored goal and two tackles led to a 1–0 win. The recorded inputs reproduce the game state through the result and rematch. The Windows practice client supports reopening a recorded state paused. Overall engine completion is unmeasured.

## 2026-11-18 - Live scoring in the second practice lineup

Slate player 2 received a pass, moved, opened the next action menu and scored in the Windows window. The displayed 1–1 score and away kickoff were verified against the optional input recording. Defensive recovery, halftime, full time and rematch on Slate versus River have automated coverage. Harbor versus Summit has a completed live match and rematch. Overall completion is unmeasured.

## 2026-11-18 - Live original practice match

Verified both opening pass receptions, movement and the next action menu in the first original practice lineup. One Windows run reached halftime at 0–2, carried that score into the second-half away kickoff, ended 0–7 with Summit declared the winner, and reset correctly on rematch. The existing development fixture has its own earlier verification record. Overall engine completion is unmeasured.

## 2026-11-18 - Original practice fixture and movement feedback

The desktop client queues short taps until the next movement tick during open play. A white marker identifies the controlled ball carrier or defender. The original practice fixture now covers kickoff, alternate pass targets, possession changes, halftime and a final score using two distinct lineups. These paths passed automation through the shared desktop button adapter. A live Windows run through full time remains the next verification checkpoint.

## 2026-11-18 - Automated halftime and second-half kickoff

The recorded alternate-opening replay passed the first-half goal kick and added time, then restarted at 0–0 with opponent 18 in possession. The focused original comparison passed through the first second-half opponent decision. A separate controlled comparison reached the next decision at clock 176. Live verification still ends at player 4's follow-up pass, phase 339, clock 165. The Windows build and all 65 registered test commands passed on November 18. A complete match and its result screen remain unverified. Overall completion is unmeasured.

## 2026-11-17 - Automated goal-kick boundary at clock43

The recorded alternate-opening route reaches a goal-kick setup in original-compared automated replay. It stops because the home goalkeeper's current position was discarded earlier; controlled formation tests match the original for three explicitly supplied positions. The latest window run stopped earlier at player4's pass, phase339/clock165, and later changes remain unverified live. Full Windows build, focused checker and 65/65 direct commands passed. Next preserve the keeper's current position and retry the restart and window routes. Halftime, full time and result remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Automated route to player3 menu at clock48

The original-compared replay reaches player3's home-area action menu after further player5, player8 and player2 passes. Two observed area defender situations match all 256 values of the first random byte with other inputs held fixed. The last window run stopped earlier at player4's pass, phase339/clock165; later changes have not been verified live. Full Windows build, focused checker and 65/65 direct commands passed. Continue with player3's choice and retry the window. Halftime, full time and result remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Automated route to player5 menu at clock61

The original-compared replay now follows player5's blocked pass, opponent14's shot, goalkeeper catch and outlet back to player5's home-area menu. The last actual window run stopped earlier at player4's pass, phase339/clock165; later changes have not been verified live. Full Windows build, focused checker and 65/65 direct commands passed. Next trace player5's next choice and retry the window. Halftime, full time and result remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Automated route to player5 menu at clock66

The original-compared automated route continues through a goalkeeper deflection, an opponent corner, three defensive choices and a blocked shot to player5's home-area action menu at clock66. The last window run stopped earlier at player4's pass, phase339/clock165; the later fixes have not been verified live. Full Windows build, focused checker and 65/65 direct commands passed. Continue with player5's choice and retry the window. Halftime, full time and result remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Automated route to goalkeeper entry at clock85

The captured first-match route now reaches goalkeeper entry after an opponent shot at clock85 in original-compared automated replay. Its keeper choice is the next comparison. The last window run stopped earlier at player4's pass, phase339/clock165; later fixes have not been verified live. Full Windows build, focused checker and 65/65 direct commands passed. Halftime, full time and result remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Automated route to opponent21 at clock92

The captured alternate opening now continues through defended player passes, an opponent one-two and a pass to opponent21 control at clock92 in original-compared automated replay. The last window run stopped earlier at player4's pass, phase339/clock165; later fixes have not been verified live. The Windows build, focused checker, pack compatibility check and 65/65 direct commands passed. Trace opponent21's next decision and retry the rebuilt window. Halftime, full time and result remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Automated route to player2 at clock118

The captured alternate opening now continues in original-compared automated replay through a goalkeeper catch, outlet, player6 pass and player7 blocked pass to player2 control at clock118. The last verified window play stopped earlier at player4's pass, phase339/clock165; none of these later fixes has been checked live. A private `CMJSHOTk` pack supplies the observed edge-shot distance byte. Windows build, focused route checker, pack compatibility and 65/65 direct commands passed. Next compare player2's next decision and retry the window when control is available. A complete match, halftime, full time and result are unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

The captured player4 defender encounter now also covers all 256 values of the second random byte with the first byte and other state held fixed: continued passes, blocks and special interceptions match reconstructed original contact and control checkpoints, with flight coordinates checked on continued passes. This is a controlled scenario, not proof of general match coverage. The reproducible checker is `tools/check_live_player4_followup_random_20261117.py`.

## 2026-11-17 - Alternate kickoff pass verified in window

A normal-input diagnostic window completed the alternate opening pass and opened player4's action menu. Player4's next pass stopped at phase339, clock165. The bounded fix now continues the captured route to player3 control and the next menu in automated replay, matching 22 reconstructed original checkpoints; it has not yet been verified live. The full Windows build, focused checker and 65 registered direct commands passed. A later retry window could not be activated. Full match, halftime, full time and result remain unverified; overall completion is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Two opening targets and captured continuations

One Windows kickoff target reached a second action menu and stopped on the second pass. A different target stopped at the player4 loose-ball handoff. Each exact live stop has a bounded fix: the recorded-input headless continuations match constructed original possession/control checkpoints and reach opponent13 control or player4's next action menu, respectively. The latest fixes have not been retried in the window. Full match, halftime and result remain unverified; overall completion is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - Live first pass and second decision

The Windows diagnostic match now reaches a second player action menu from kickoff after the recorded first pass. In that live run the second pass stopped at phase336, clock165. Its exact state and input log were captured privately. A later headless replay of all recorded inputs and the repaired defender sequence reaches player3 control at clock162 and opens another menu. Represented original checkpoints match the two defender comparisons, recovery and control; the final repair still needs a live retry. The timeout case was also checked against all 256 values of its second random byte for one captured state. These remain bounded gameplay observations; halftime, full time and the result screen are unverified and overall completion is unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-17 - First-match pass timeout and player2 decision

The Windows development window reached phase347 at clock170 after a player9 pass and stopped on a free-pass defender-contact gate. The exact stopped state, input log and screenshot were captured privately; the window was closed at the user's request. The prior same-target run stopped at phase336. Neither live run used the repaired build or reached a second decision.

Headless replay now resolves the sampled first pass through two defenders, a three-round loose-ball timeout and player2 recovery at (116,148), clock170, for two recorded random samples. The next action menu opens, and the captured phase347 sample can select a second pass and reach its target cursor through normal client inputs. Four adjacent target moves and confirmations match controlled original CPU observations. Two second-pass targets reach opponent12 control at their respective destinations, with represented original/native preparation, flight, handoff and control checkpoints matching. Save/reload and atomic unsupported behavior are tested. These are bounded cases with controlled random and presentation acknowledgements, not proof of a complete match or general pass coverage.

Windows build, focused original route checker and 65/65 registered direct commands passed after the core repair. Neutral-input native continuation of both opponent12 branches matches 67 original control/field boundaries per branch and reaches a defensive contact at clock165. An apparent movement mismatch in an earlier probe came from supplying the post-round random bytes instead of the recorded input sample. The defensive choices remain unverified. A final interactive retry on the rebuilt window and a different kickoff pass target remain outstanding. First remaining live blocker is unknown; halftime, full time and result screen are unverified. Overall percentage remains unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-16 - Captured two-pass defender retry

A fresh diagnostic Windows run from kickoff made a first pass and reached another action menu. A second pass stopped at phase336, clock170. The private diagnostic logged the actual inputs and the stopped state. At the first defender, the sampled action2 comparison produces result1 and reduces power from8 to7; the next action2 comparison produces result2. The controlled original trace, using the represented stopped state, recorded defense actions and cooperative presentation acknowledgements, agrees with the native first comparison, clock, second preparation and comparison. The blocked-pass recovery reaches opponent12 at clock167; represented recovery, handoff and control checkpoints match the original. The new path includes save/load checks of the recovered states.

Other bounded scenarios added in this work include a same-cell pass to player4, a free-pass race won by opponent21, a first-pass same-cell race won by player3 and a sampled interception by opponent16. Their represented handoffs and control checkpoints match controlled original observations. The logged two-pass route that led to the same-cell teammate case replays headlessly through another action menu. These fixes are guarded to the observed states and do not establish general pass coverage. The earlier video stopped at phase345; a controlled phase345 variant was studied, but the exact video state was not captured and equivalence is unproven.

The Windows build and focused original comparisons passed. A further window retry reached the first pass target but paused after losing focus, so the latest exact defender fix has not yet been confirmed in a complete window replay. A previous live retry reached the second-pass phase336 stop before that fix. The full registered test run was started after the changes; consult the latest result before claiming it passed. Next retry the logged sequence in the Windows development window, capture the next stopped state and compare it to the original. Halftime, full time and the result screen remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private captures and input logs remain outside the repository in `../Captain-Majid-analysis/window-diagnostic-20261115`.


## 2026-11-16 - Live second-pass diagnostic

A Windows playtest from first-match kickoff selected a pass, returned to a player decision, then stopped after a second pass at clock164 with `pass-flight defender contact`, phase345. The 60-second video is in the user's Videos folder. This is live-window evidence, not a complete match.

A separately built diagnostic copy outside the checkout logged normal window inputs and snapshots. Replaying its input log deterministically reproduced an adjacent failure at clock164, phase344 (not the video's exact phase345). The captured state has player3 at (116,132), cell102, passing to player4 whose resolved target is also cell102; distance2, opponent20 and random bytes 0/243. `begin_ordinary_pass_flight` explicitly rejects same-cell flight, so this accounts for the diagnostic stop. The diagnostic is a separate timing-dependent run and does not prove the video had identical state.

A constructed original CPU probe overlaid represented native fields onto an unrelated original RAM checkpoint and resumed at the flight routine. It proceeded through ball-flight checkpoints and assigned player4 possession, but inherited unrepresented prior velocity/stack state from that checkpoint. This observation is insufficient to determine the correct rule for the recorded pass. No gameplay change was made. Next reconstruct the matching original state from the preceding pass, including retained velocity and fractions; compare the phase344/345 paths, implement the underlying rule, and retry in the window. Existing private diagnostic files are in `../Captain-Majid-analysis/window-diagnostic-20261115`. The overall match remains incomplete and progress unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-16 - Result-4 pass and clock-9 recovery

The recorded player10 five-defender pass now uses the original post-comparison result-4 target menu, accepts the existing target and a teammate choice through normal input, and continues through the clock, flight and reception. The sampled unchanged target reaches player1 or opponent13 depending on the controlled random bytes; selecting cell64 reaches player3. The target menu, clock and receiver checkpoints agree with controlled original observations, and the sampled receiver/control states survive save/load. This does not cover every possible target or random state.

Correction to the previous entry: the first original follow-up used five forced action-2 defenses, whereas the recorded native route actually selects [1,2,1,1,2]. Each of those choices was independently checked against the original decision routine, and the controlled original follow-up was repeated with those mixed choices. The retained final defense action is 1.

On the sampled opponent13 continuation, controlled original/native checkpoints match through a goalkeeper catch and outlet to player6, player6's blocked pass, player3's blocked pass, and player2's two-defender pass. The latter reaches a same-cell race at clock9; original and native choose opponent13, and their represented target, possession and control checkpoints match. Another 67 control, AI decision and movement boundaries match through the next defender contact. These comparisons use private recorded states, controlled random samples and cooperative presentation acknowledgements, not a live presentation trace. A subsequent native-only replay continues to phase10 at clock1, opponent20 at (107,134), then stops because the clock-presentation path rejects the saved kickoff goalkeeper positions; the intervening continuation and the clock1 failure still require original comparison. The alternate player3 target was compared through reception, but its later route has a separate unsupported pass and was not reverified here.

The Windows CMake build and focused original comparison passed. All 65 registered commands passed using the direct test runner after the engine changes; `git diff --check` passed. The Windows window could not be controlled in this session because the native computer-use connection was unavailable. Earlier interactive kickoff tests reached a later player decision for two targets; all extended claims above are automated. Halftime, full time and result screen remain unverified. Overall progress is unmeasured. Next reproduce and compare the clock1 transition and preceding opponent decisions with the original, then fix the first proven mismatch and retry both kickoff choices in the window. Suggested model: GPT-6.1 Terra High. Private evidence remains outside the checkout in `../Captain-Majid-analysis/window-diagnostic-20261115`.


## 2026-11-15 - Keeper outlet to player10 and five-defender pass

Further original-only investigation: after the matched defender comparison (result 0), the original calls the field-position/random check at bank26 $8E33. For this sampled ball position and random byte 7 it changes the sequence result to 4, then enters $9366. Holding confirm for cooperative acknowledgements advances farther, but also reaches a later action menu; the later player1 possession cannot yet be attributed solely to this pass. A bounded original trace reaches a new pass-target menu at $D80A with player10 still in possession and clock62; the later player1 possession followed an additional confirmation at that menu. The initial cursor is cell52; bounded directional polls move it to cells64, 40, 53 and 51 for buttons 1, 2, 4 and 8 respectively. In isolated target-confirmation observations, cell64 selects teammate3, while cells40, 53 and 51 retain the empty-target marker; the ensuing full action has not been traced for these alternatives. A new native numeric post-comparison helper matches 9,216 constructed original CPU cases across result, selected count, defender/action, position and threshold samples. It is not yet wired into match progression. In a confirm-assisted original continuation, selecting the unchanged cell52 creates a same-cell pass: the clock advances from 62 to 44, field movement runs, and player1 receives at (80,115). A second controlled original run moves to cell64 before confirming; it also advances the clock to 44, then gives player3 possession at (89,117). These observations include cooperative display acknowledgements and a second target confirmation; they do not verify the native behavior or other targets. The native result-4 transition and target menu remain unsupported. The keeper outlet and direct goalkeeper-area pass states were also checked through save/load.

For the sampled shot from player12, native and controlled original represented states match the flight, home-keeper menu, keeper catch and subsequent outlet to player10. Original keeper choice at the recorded random sample is player10; the guarded native outlet now handles its x=4 pass setup, flight to (84,116), and player10 reception at (80,115). Outlet setup and flight state survive save/load. A further 39 controlled player10 movement/clock boundaries match through field contact.

The recorded player10 pass selects five opponents. Its attacker preparation and first defender preparation and comparison now match controlled original checkpoints after correcting the sampled deferred presentation state. The native replay stops at phase337, clock62, before the first defender's contact continuation. The current original cooperative observer also stalls in a display routine after that first comparison, so further original execution must be traced before changing the next rule. This is the first verified blocker on this recorded route; no full match or timing fidelity is established. Evidence is under `../Captain-Majid-analysis/window-diagnostic-20261115`. The extended route was not played in the Windows window: both available Windows control interfaces reported that the native computer-use connection was unavailable on this attempt. Earlier two kickoff targets reached later decisions interactively. Next reproduce the first defender's post-comparison behavior against the original, implement it and retry, then test both kickoff routes in the window. Halftime, full time and results remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-15 - Direct goalkeeper-area pass and next encounter

The sampled player17 direct goalkeeper-area action at clock 72 now selects action 1 and player12/cell64, prepares power 9, and takes the observed direct pass path without ordinary field movement. Controlled original/native represented checkpoints agree at preparation, dispatch, flight setup and receiver control; the native clears the selected goalkeeper prefix early, so the comparison normalizes that marker. The original continuation was resumed at the prepared action with cooperative presentation acknowledgements; it is not continuous live presentation evidence. The flight reaches (92,116), and player12 takes control at (95,112).

A further 39 controlled boundaries match up to the next two-defender encounter. Corrected retained goalkeeper-route menu fields and a control marker in the sampled encounter; original/native now match the defensive menu polls, opponent action2, preparation, clock and return to control. Another 37 controlled boundaries match through the following shot decision. Its choice, preparation, clock, approach, target and initial flight match in the controlled comparison, including a corrected motion marker at the clock boundary. A longer native-only replay reaches home keeper possession at clock 65 and stops at an unsupported automatic outlet; the intervening shot/keeper sequence still needs original comparison, so this is not yet a verified first blocker.

The Windows window was not retested for this extended route. Earlier interactive kickoff choices reached another decision for two targets; complete match, halftime, full time and result screen remain unverified. Next compare the sampled shot flight and keeper result to original, then implement the first verified failure and retry both kickoff targets in the window. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.



## 2026-11-15 - Player17 action4 returns to control

The sampled opponent17 action4 now passes the goalkeeper choice, advances the original four-tick clock, runs field movement and returns to player17 control. Native and original represented checkpoints match at action preparation, clock76, field movement and control. The transitional control-entry snapshot canonicalizes the selected goalkeeper prefix earlier than the original, so exact equality at that intermediate boundary is not claimed. A further 51 controlled player17 boundaries match, including an original action2 decision observed through its real scheduler. A later control tick at (55,117) reaches the original goal-area action at clock72 and is represented in native; the subsequent opponent goal-area sequence remains the next blocker. Controlled random samples and cooperative presentation acknowledgements do not establish live timing or a playable full match.

The focused original comparison includes the new action4 and goal-area boundary. Earlier Windows kickoff interactions reached another player decision for two targets, but this extended continuation remains headless. Next trace the original goal-area action after clock72, implement its supported choices and continue from the same recorded controls, then retry both kickoff routes in the development window. Halftime, full time and result screen remain unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-15 - Recorded route reaches another goalkeeper choice

Continued the sampled first-match route using the native engine and controlled original CPU observations. Player21's goal-area shot now matches the original through preparation, clock, flight, goalkeeper choice and catch. The original keeper retains Y=124 while penalized; the guarded outlet starts at x=4 and reaches player8. A same-cell player8 pass is contested and opponent12 wins; his pass reaches opponent20. Player20's one-two is weakened by player1 and returns to player20, whose shot is caught. A second guarded outlet reaches player9. For player9's five-defender pass, the original delays parts of the defender presentation until the fifth defender; native now matches each represented preparation, comparison and clock checkpoint. Another same-cell race gives opponent17 possession.

Opponent17 passes to player19. Player19's one-two is blocked by player1 using the original one-two comparison table; the loose ball is recovered by opponent17 at (59,106), clock 80. The original and native match recovery, goal-area preparation, goalkeeper selection and four directional/confirmation menu checkpoints; goalkeeper action4 is selected. The recorded-input replay now matches the original opponent17 goal-area choice and preparation: action4/subtype0, power4, using controlled random bytes 103/163. It stops at phase79, clock80, because resolution against the goalkeeper is unsupported. An original-only confirm-assisted trace records result0 and returns player17 to control at clock76; the native continuation has not yet been implemented. These are bounded recorded cases with controlled random samples and cooperative presentation acknowledgements, not general fidelity or a full match. The expanded `tools/check_window_route_20261115.py` checks 705 recorded control/field boundaries and the documented state checkpoints, using private evidence in `../Captain-Majid-analysis/window-diagnostic-20261115`. The newer goalkeeper-area recovery and prompt states, and the player8 and player9 outlet control states, survive match-save roundtrips; this is not a claim that every new intermediate state supports save/reload.

The Windows CMake build succeeded. All 65 registered test commands passed using the direct runner (not CTest), the expanded focused original comparison passed, and 768 action5 projection cases matched the original. A window was opened for a live retry, but capture showed the user's active browser instead of the target window; no gameplay input was sent. Earlier live kickoff tests reached a subsequent player decision for two targets; all later route checks remain headless. Halftime, full time and the result screen are unverified; overall progress remains unmeasured. Next isolate opponent17 action4 resolution against the goalkeeper, compare its execution and result to the original, then continue and repeat both kickoff routes through window controls. Suggested model: GPT-6.1 Terra High.


## 2026-11-15 - Goalkeeper restart and player21 goal-area choice

The sampled action5 goalkeeper restart now continues through formation, player1 outlet, pass flight and player1 control. A subsequent player1 pass meets defenders 17 and 19: original and native agree on the nonterminal first contact, block, player16 recovery and control. Player16 then passes to player21, who enters the goal area. Original/native represented snapshots match the pass handoff, area entry, preparation, empty defender selection and the sampled shot choice (action 0/subtype 1, random 44/45). The original retains defensive action 2 and goalkeeper Y 124 through this sequence; native preserves them. The three player21 area states survive save/reload. `tools/check_window_route_20261115.py` includes these checkpoints alongside 208 earlier and 143 player1 controlled journey boundaries. Private original evidence remains under `../Captain-Majid-analysis/window-diagnostic-20261115`.

The continuous recorded-input headless replay now stops at player21 shot execution, phase 78, clock 120, score 0-0; that is the first known blocker on this sampled continuation. Random samples and presentation acknowledgements were controlled, and this does not establish live presentation fidelity. The Windows window was not interactively retested for this continuation because another game was active; offscreen renders of the new numbered goalkeeper defense menu were inspected. Earlier live kickoff choices reached the next player decision. Full match, halftime, final whistle and result screen remain unverified; overall progress is unmeasured. Next compare player21 shot preparation and resolution with the original, implement the supported route, and retry both kickoff choices in the window. Suggested model: GPT-6.1 Terra High.


## 2026-11-15 - Goal-area prompt and action5 preparation

The Windows development renderer now shows the goal-area defensive prompt, its directional options and selection. Inspected offscreen renders from the recorded prompt and selected-choice snapshots; live keyboard use was not retested because another game was active. The labels use provisional action numbers pending verified names. The existing headless menu-control comparison remains valid.

With the recorded player15 goalkeeper choice and controlled random 71/206, original and native represented states now match at opponent action5/subtype0 selection. A new optional CMJSHOTi extension exports private action5 selector and move data; with this pack, the original and native also match the prepared power5/cost40 state. The older h pack still loads and matches through choice but lacks action5 preparation data. For the sampled goalkeeper action4, the original skips the defender comparison; native now matches the original through that skip, clock decrement, player movement and action5 goalkeeper-penalty application. Preparation and penalty states survive match-save roundtrips. An action5 projection helper matches 768 original CPU cases across all 256 directions and three coordinate/fraction samples. The return flight now retains its direction and velocity low bytes in the match state; match-save version 17 persists them and older save versions remain readable. The sampled native replay matches the original out-of-bounds ball position (35,131) and the ensuing home goalkeeper restart placement (52,124), including cleared statuses and goalkeeper penalty. The restart state survives match-save roundtrip. The goalkeeper restart formation now also matches the original using the new private j pack; the sampled goalkeeper selects player1 as its outlet recipient, and that selection survives match-save roundtrip. The next unsupported step is executing the outlet; the original-only trace continues to player1 control at score 0-0 and clock 135. The original-only confirm-assisted trace later reaches home player1 at (68,92), clock135, score 0-0; it does not establish the missing intermediate rule or live original presentation.

Original routine $9e0d uses restart formation selection 10, now exported in CMJSHOTj. The original keeper Y at $0308 is retained through this sampled route; native now retains its captured value across the player5 interception and player15 restart. Private pack: ../Captain-Majid-analysis/field-ai-j-20261115.cmjpack. Older h and i packs remain readable. Full Windows build succeeded. The focused original/native checker ran with both h and i packs and matched the new represented checkpoints; 208 controlled journey boundaries remain matched. Full-match progress is unmeasured; halftime, full time and the result screen are unverified. Next trace and implement the goalkeeper outlet from the restart formation to player1, then repeat both kickoff routes through window controls. Suggested model: GPT-6.1 Terra High.


## 2026-11-15 - Recorded window route reaches goalkeeper defense

Reproduced the prior phase 336 stop in a private diagnostic window from first-match kickoff. The recorded pass to player 7 encounters opponents 19, 20 and 21. At the first defender, original CPU and native both produce result 1, loss 1; the original reduces pass power 7 to 6 during contact and changes facing. Defender 20 then intercepts; represented original/native states match preparation, both comparisons, contact, possession and player-20 control. Match-save roundtrips cover the new result-1 comparison and clocked state. The previous generic message called this flight contact, but the stop was a pre-flight defender comparison.

With the recorded native input sequence and explicitly injected provisional random bytes, original/native represented states match 65 subsequent player-20 control/field boundaries and his action-2 decision, then the single-defender skip menu and action-3 one-two choice. The one-two reaches defender 7: the original uses the one-two comparison table, giving result 2, not the ordinary-pass table's result 0. Native now uses that table for this observed route; the block, opponent player-14 recovery and control setup match. The retained defensive action is preserved from this observed block. Another 39 controlled player-14 boundaries and two AI choices match; its ordinary shot, nine flight/keeper-entry boundaries, keeper menu and catch match. The keeper Y from the original kickoff formation is retained for this sampled catch. The automatic outlet reaches home player 5; five flight cell/callback pairs and five represented outlet checkpoints match. A further 39 controlled control/field boundaries reach player 5's defended decision. His pass is intercepted by player 15; preparation, comparison and possession match after correcting the observed facing. Another 64 controlled player-15 boundaries and an intervening AI choice match.

Player 15 chooses an ordinary one-two with player 12. Original/native represented choice, preparation, clock, moved target, returned goal-area entry, goal-area setup, keeper selection, defensive prompt and four goalkeeper-menu states match. The headless replay reaches completed goalkeeper action 4 at clock 148, then stops at phase 72: the opponent goal-area AI continuation is not implemented for this case. An original-only controlled observation with the next random bytes 71/206 selects opponent action 5/subtype 0, power 5; it reaches result 0 and clock 147 before a later observer limit, so no native outcome beyond the completed menu is claimed.

Private captured inputs, RAM, temporary diagnostic executable and original traces are under ../Captain-Majid-analysis/window-diagnostic-20261115. `tools/check_window_route_20261115.py` runs the focused saved-state regressions and compares represented checkpoints against those private traces. The full Windows CMake build passed. All 65 registered test commands passed through a direct runner because ctest was not available on PATH or in the local CMake bundle; this is not a CTest invocation. The normal window was rebuilt, but the post-fix end-to-end retry was interrupted after player 7 possession when focus changed; the later route was exercised headlessly, not visually verified. Timing, random scheduling, presentation acknowledgements, live audio, halftime, full time and the result screen remain unverified. All pre-existing uncommitted work remains; no ROM-derived files were added to Git. Overall progress is unmeasured. Next trace and implement the observed action-5 goal-area continuation, compare its outcome with the original, then resume from the same controls and repeat both kickoff targets. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Player6 pass intercepted by player12

Continued the controlled opponent player17 journey through an ordinary shot: the original and native match shot preparation, 13 flight and goalkeeper-entry boundaries, and home goalkeeper0's result3 catch. The keeper outlet reaches home player6, and 377 further control boundaries match to a four-defender encounter at (207,157), clock91. With captured pass target inputs, defender choices are 1, 2, 0, 2 for players12, 13, 15 and21. The first defender intercepts: the original and native match pass preparation, defender preparation, comparison, handoff at clock90 and subsequent player12 control at (201,157), side11. The sampled third defender's block and terminal interception are narrowly guarded to the observed context; unsupported cases remain explicit. Handoff and control snapshots roundtrip.

The continuous private original/native checker passes through player12 control. The Windows full build passed; the 65-test CTest run is in progress for the current engine build. Original input and random samples are controlled and presentation requests are acknowledged; this is not live timing, audio, rendering or general match coverage. Private evidence: ../Captain-Majid-analysis/home6-four-defender-pass-20261114. Work remains uncommitted. Next compare player12's continuation and next decision against the original, then extend only observed behavior. Overall progress is unmeasured; a complete playable match and desktop acceptance remain unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Opponent passes onward to player17

Continued the controlled goalkeeper-outlet sequence from player19 control. Original/native states match 24 control boundaries to player19's decision at clock131, its action2 choice and clock, and 38 more boundaries to another decision at clock128. Both then choose action1 toward player17, initially cell97. Corrected the captured pass-presentation facing for this specific player19 scenario; original/native represented states match pass preparation, clock, handoff, target, flight setup, player17 reception and control setup. The route uses controlled random samples and acknowledged display requests; it is not evidence of unsimulated live timing, audio or graphics. The continuous checker passes through this player17 control boundary.

Full Windows build and all65 CTests passed before the latest narrow facing change and new private replay regressions; rerun the full suite for the latest tree. Private original observations stay outside Git. Next continue player17's control to the next decision or contact and compare original behavior, then extend any evidenced gap. Current work remains uncommitted; overall progress is unmeasured, and a complete playable match and desktop acceptance remain unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Player19 next decision traced in original

After the compared player21-to-player19 pass and control setup, a separate controlled original CPU continuation with the corresponding provisional random sequence reached player19's next cell decision after24 control/clock/field boundaries: owner19 at (135,120), clock131, no defenders. The original choice for the following controlled seed is action2/subtype0; an additional original-only observation returns to player19 control at clock130. These new observations have not yet been compared to native checkpoints and are not proof of a live match. Private original checkpoint: ../Captain-Majid-analysis/player8-direct-outlet-control-20261114/player19-next-original.ram. The existing replay checker now accepts a future player19 journey log but no native journey is asserted yet. The full Windows test run is underway after the player21 pass changes. Next capture the corresponding native journey and compare each original boundary, choice and continuation. Overall progress remains unmeasured; a complete playable match and live desktop acceptance remain unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Player21 pass reaches player19 control

With corrected original random-byte injection, the controlled player21 continuation matches through 13 movement/control boundaries and contact with home defender4. Traced the original to its defensive menu; native now reproduces the observed field presentation resets and menu cursor/flash changes for this scenario. Original/native snapshots match the menu, defender4 skip direction, confirmation, registration and completion. With these explicitly supplied inputs, both choose player21 ordinary pass action1 initially toward player19, prepare power7, and match the pass clock and handoff. Following the field movement, the target is player19 at cell137, distance3. Flight setup and three cell/callback pairs match, including defender4 entering the flight prefix; the skip-defense continuation reaches player19 and original/native control setup matches. Ball ownership at that final compared boundary is side11/player19.

This is one controlled input/random sequence with display acknowledgements, not general confrontation, unassisted AI, live presentation or a complete match. The corrected continuous checker passes through player19 control; private original state remains outside Git. Full Windows build and all65 CTests passed on a preceding intermediate tree; a fresh full run is required for the latest changes. Current work remains uncommitted. Next continue player19's control to its next decision or interaction, compare every boundary, and extend only evidenced behavior. Overall progress is unmeasured and live desktop acceptance remains unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Player21 contact matches after correcting replay input

Corrected the comparison harness for the first player21 field round: the original must receive the random bytes at the start of the round, while the earlier diagnostic incorrectly supplied the byte left after the native round had consumed random bits. With the corrected input19/217, the original and native represented states match through all13 control and movement boundaries, reaching contact with home defender4 at clock134. The prior movement mismatch and original-only defender observation were artifacts of the incorrectly injected random byte; the temporary native guard has been removed. The complete controlled outlet now continues from goalkeeper11 possession through player21 reception and defender4 contact. As before, presentation acknowledgements and fixed random inputs are not evidence of live hardware timing or graphics.

The corrected continuous checker passes. A Windows full-build/65-CTest run was started on the prior guarded tree; rerun it after these final source and checker changes. Next trace the actual original confrontation menu for player21 versus defender4, compare its inputs, attacker choice and contact, and continue until control changes. Private data remains outside Git; work is uncommitted. Overall progress is unmeasured and a complete playable match and desktop acceptance remain unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Player21 outlet continuation and guarded movement mismatch

After goalkeeper11's result3 possession, preserved original ball fractions181/106 through the goal-area entry and outlet, reproducing flight initialization and four original cell/defender-callback pairs. The controlled outlet arrives at cell174, opponent player21 receives, and original/native represented states match through control entry and setup at (163,132), clock135. Another 12 native control/clock boundaries match the original up to field-round pending at clock134. The original-only next round selects home defender4, but two actors' movement/target bytes differ from the native calculation. The sampled native transition is now guarded as unsupported and leaves the input state unchanged; no defender-contact or later result is claimed as native parity.

The preceding full Windows build and all65 CTests passed before the final guarded-round and diagnostic changes; run the full suite again for the latest tree. The continuous private original/native checker passes through the 12 matched player21 boundaries. Evidence for the original disputed round: ../Captain-Majid-analysis/player8-direct-outlet-control-20261114/player21-first-round-original.ram. The original CPU observer uses controlled random inputs and cooperative display acknowledgements, not NMI, live rendering, audio or hardware timing. Next isolate the two movement/target differences against original field-round actor polling, implement the evidenced correction, remove the guard only after a regression matches, and continue confrontation/control. Current work remains uncommitted; overall progress is unmeasured and a complete playable match and desktop acceptance are unverified. Suggested model: GPT-6 Astra High for original actor-poll tracing.

## 2026-11-14 - Goalkeeper outlet reaches player21 control

Preserved the existing ball fractions when the controlled player8 journey enters the captured goal-area action. The original retains fractions181/106 throughout this route; the native previously discarded them. The goalkeeper outlet now initializes direction128 and velocity(-256,0), traverses cells222, 210, 198 and186 with four empty defender callbacks, arrives at cell174 and transfers possession to opponent player21. Original/native represented state matches at each of those flight cells, callbacks, arrival, player21 handoff, control entry and control setup. Player21 controls at (163,132), clock135. The native flight and intermediate possession states save/reload. This is a guarded, controlled sequence with acknowledged presentation; it does not establish general goalkeeper-outlet coverage, live timing/rendering, or a completed match.

Continuous original/native replay passed through player21 control. Full Windows build passed; the all65 CTest run was started after the final code changes and is still running at the time of this log entry. Private stack-preserving evidence: ../Captain-Majid-analysis/player8-direct-outlet-control-20261114. Current work remains uncommitted. Next continue the controlled player21 control cycle to the next decision/contact and compare its original behavior; finish and record the running test suite. Overall progress remains unmeasured and desktop acceptance is unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Goalkeeper outlet target reproduced

Continued goalkeeper11's captured result3 possession through original C633/DDFD. The native replay now selects outlet player21 from the captured random byte, places the ball at (204,132) using the saved goalkeeper position, chooses ordinary pass action1, and resolves target cell174, distance4 and counter26. Added saved phases511..514; each roundtrips, and the target is validated against player21's position. Original/native represented snapshots match at DE11, DE2B, DE35 and DE64. Original-only flight initialization at E773 is captured but not yet implemented or compared: player21 has not yet been shown to receive the pass. Original presentation waits remain explicit acknowledgements, not live rendering, audio or frame scheduling.

Full Windows build and all65 CTests passed; the complete continuous original/native checker passed through the new target state. Private traces: ../Captain-Majid-analysis/player8-direct-outlet-flight-20261114; current work remains uncommitted. Next implement and compare this outlet's numeric flight and each defender/arrival boundary, then follow actual possession and control. Overall progress is unmeasured; a complete playable match and desktop acceptance remain unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Direct goalkeeper possession reached in native replay

Connected the controlled player8 direct shot to goalkeeper11 preparation, comparison and result3 possession in saved native phases508..510. Original and native represented session bytes match at bank26:873A preparation, bank26:8771 comparison and fixed-bank C633 possession; the native keeper owns the ball on side11 at (197,124). Each new state saves and reloads; tests reject an incorrect owner and an inappropriate presentation input without changing the state. The transition uses the verified action5 content, base8/effect152/cost50 and comparison strength4/score64/result3. It is narrowly guarded to this captured route, not general goalkeeper-action or live-match coverage. The original comparison reads a prior shot-distance byte that is not represented here; this path only proceeds when the keeper timer is zero, for which that byte cannot affect the adjustment.

A full Windows build and all65 CTests passed. The h-pack continuous replay and original checker passed through the new possession boundary. Original display effects are acknowledged rather than rendering or hardware timing. Older g content remains supported for earlier replay stages but lacks the new direct-keeper section. Private original evidence remains outside Git under ../Captain-Majid-analysis/player8-direct-shot-handoff-20261114; current work is uncommitted. Next trace original C633 goalkeeper possession to its next playable action, then implement and compare its represented boundaries. Overall progress remains unmeasured; a complete playable match and live desktop acceptance are unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Direct goalkeeper preparation verified; original possession traced

Added optional CMJSHOTh content for direct goalkeeper actions5/6, exporting each move by its own original pointer (action6 aliases an earlier record), the skill selectors and ordinary-shot comparison tables. Previous pack versions remain readable; a private h pack is identical to its g predecessor apart from the version byte and the appended 20-byte section. Implemented subtype0 goalkeeper preparation using the existing profile and strength curves. A controlled original-CPU differential matches 1,536 constructed cases across actions5/6, all 256 levels and three low-stamina values; in the captured action5 case the original and native preparation yield base8, effect152 and cost50. Preparation does not itself debit stamina. This validates preparation, not other subtypes or the later match-runtime transition.

Extended the stack-preserving original shot observer through the result3 handler. In the controlled player8 shot, original possession changes from side0/player8 to side11/goalkeeper11 at bank30:C633; ball coordinates remain (197,124). This is original-only: native still stops after shot preparation, before direct goalkeeper preparation, comparison and possession. The observer acknowledges 322 cooperative presentation waits and does not emulate live timing, rendering or audio. Full Windows build, all65 CTests, 512 direct-comparison differential cases, and the continuous original/native replay using the h pack passed. Private output is in ../Captain-Majid-analysis/player8-direct-shot-handoff-20261114 and field-ai-h-20261114.cmjpack; no original data is committed. Next add saved, validated runtime phases for goalkeeper preparation, comparison and result3 possession, compare each boundary with the original, then continue from the keeper handoff. Current worktree remains uncommitted. Overall progress is unmeasured; a complete playable match and live desktop acceptance remain unverified. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Direct goalkeeper comparison arithmetic verified

Implemented a separate direct goal-area keeper comparison: original 64-based attack ratio, keeper state adjustment divided by4, saturation and original thresholds. The original special-action context is the menu route, not the variation-table selector: an initial action6 test exposed this distinction and the implementation keeps them separate. Added check_direct_keeper_comparison_original.py; 512 constructed original CPU comparisons match for actions5/6 across varied power, goalkeeper base strength, random bytes and timer/penalty values. The supplied goalkeeper base and original action0 table entries are controlled inputs; this does not yet verify goalkeeper preparation or a live match outcome. Full Windows build, all65 CTests, continuous replay and existing original checker pass.

Original bank28:828F chooses keeper skill selectors from82C0 (action5=28, action6=27), then move pointers from959E+2*action. Subtype0 records for both cost50; the action6 pointer aliases an earlier address, so do not assume sorted move lists. Original direct mode4 variation pointer is8D9B with action0/action5 index0 and action0/action6 index1, eligibility at87D7 and thresholds87DD. Private source remains in ../Captain-Majid-analysis. Next export bounded direct-keeper move and comparison content in a backward-compatible pack section, implement goalkeeper preparation, then connect the verified comparison and original result handler. Current worktree remains uncommitted. Overall progress unmeasured; complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Player8 direct goalkeeper shot prepared

Implemented the captured route3 ordinary-shot preparation after player8 selects action0 against goalkeeper11. The keeper's preselected action5 is retained; player8 spends80 stamina and the shot power is4. Native and stack-preserving original represented states match at bank26:871B, and the prepared state saves/reloads. The continuous checker reconstructs the original from E2AB with the two captured menu-poll random seeds and verifies this boundary. Full Windows build, all65 CTests, continuous original checker and 256-value direct keeper AI differential passed.

The original next prepares goalkeeper action5 and compares through873A/8771 (result3 in the controlled sample). Native deliberately stops after attack preparation: action5 keeper preparation and its separate mode4 comparison/handler remain unimplemented. Trace the original goalkeeper profile/move tables and mode4 range/threshold content before implementing; preserve original arithmetic and record possession. Controlled random/presentation acknowledgements are not live original frame, rendering or audio evidence. Private trace: ../Captain-Majid-analysis/player8-direct-shot-repro-20261114. Current worktree remains uncommitted. Overall progress unmeasured; complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6 Astra for original-call tracing.

## 2026-11-14 - Direct goalkeeper choice sampled and retained

Traced player8's route3 goalkeeper selection from goal-area entry E2AB with its caller stack intact. The goalkeeper chooses before the human menu, based on the entry random byte. For this first-fixture generic keeper, 256 constructed byte samples produced original action5/subtype0 for128 values and action6/subtype0 for128; the native selector now matches all256. Other keeper profiles and route/action combinations remain guarded. The captured entry random32 selects action5, which native now retains through both shot-menu polls and save/reload. Added tools/check_direct_keeper_ai_original.py and a reproducible --shot-poll-seeds option to trace_goal_area_action.py. Full Windows build, all65 CTests, continuous original checker and 256-sample differential passed.

The stack-preserving original shot replay with menu poll seeds4037149555 and2840287669 reaches action0 power4, goalkeeper action5/subtype0 and result3 at8771. This is an original-only observation: native shot preparation and goalkeeper comparison/outcome remain unsupported. A diagnostic that restarted at8732 initially appeared to produce action5 for every random byte because it reused the previously selected action; the corrected verifier starts at E2AB and observes selection before the menu. Private trace: ../Captain-Majid-analysis/player8-direct-shot-repro-20261114. Next trace the selected keeper-action5 comparison data and handler, then implement and compare preparation, contact and resulting possession. Current changes remain uncommitted; overall progress is unmeasured, and a complete playable match and live desktop acceptance remain unfinished. Suggested model: GPT-6 Astra for original-call tracing.

## 2026-11-14 - Player8 direct goalkeeper menu and shot selection

Traced original player8 goal-area action E2AB through bank26:86F6 to the human menu: it selects goalkeeper11, sets menu route3 and preserves the earlier defender cursor2/flight flag1. Native now reproduces the captured menu state and ordinary-shot direction/confirmation polls; all represented boundaries match, and the menu saves/reloads. Added tools/trace_goal_area_action.py and integrated the original menu and poll comparisons into the continuous checker. Windows build, all65 CTests and the private continuous original comparison passed. Acknowledged menu presentation does not verify live graphics, audio or frame timing.

Next trace the selected action0 shot and goalkeeper choice/comparison in the original from this route3 menu, preserving its call stack. Native currently returns unsupported phase at the selected-shot preparation boundary; do not infer a goalkeeper outcome. Private checkpoints: ../Captain-Majid-analysis/player8-direct-goal-menu-20261114 and rebound-two-defender-repro-20261114/player8-goal-area.ram. The original trace sets no extra menu choices, uses captured state, and acknowledges107 display waits. Current changes remain uncommitted. Overall progress unmeasured; complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6 Astra for original-call tracing.

## 2026-11-14 - Player8 reaches attacking goal area

Continued from player8 control at (163,124), clock145. Original/native represented states match through 129 control and movement boundaries to goal-area action at (197,124), clock135. The saved prior pass leaves defender cursor2 and flight flag1 at this boundary in the original; the native phase validator now preserves that captured state. Added this bounded goal-area transition and save/reload test. The control-clock runtime now converts unsupported invalid-argument transitions into an atomic capability error instead of throwing out of step_match. Windows build, all65 CTests, continuous replay and extended original comparisons passed.

Next trace and implement the goal-area action/menu with the actual captured goalkeeper positions. The original still has retained kickoff formation and pass residue; do not clear these without observing original writes. Private original checkpoints: ../Captain-Majid-analysis/rebound-two-defender-repro-20261114/player8-goal-area.ram; native checkpoint: equalizer-continuous-verified-rebound-player8-journey-128.cmjsession. Random inputs and display acknowledgements are controlled, not live original timing/rendering. Current changes remain uncommitted. Overall progress unmeasured; complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Two-defender pass reaches player8 control

Implemented the sampled pass dispatch after defender20, including a separately verified clock tick and field movement. Original/native match the dispatch, target, seven flight boundaries, arrival, recipient handoff and control: home player8 controls at (163,124), clock145. Control saves/reloads. Extended the original observer with explicit independently verified defender-action inputs and numbered contact/flight snapshots; a fresh private replay reproduced the full comparison via --two-defender-original ../Captain-Majid-analysis/rebound-two-defender-repro-20261114. Actions1/1 and random137/92 are controlled; presentation is acknowledged, not live NMI/audio/rendering. Windows build, all65 CTests and continuous private replay/checker passed.

Next follow player8 possession toward a playable match. The implementation is bounded to captured contexts; overall progress remains unmeasured, and visible desktop acceptance is unfinished. Current worktree remains uncommitted. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Two-defender contact comparisons verified

Traced original writes to ball variant without resetting the menu call stack. For the sampled pass, variant stays0 through first defender17; it becomes2 before defender20. The same original boundaries show facing0/last-cell1 at the first defender, then facing64/last-cell129 at the second. Updated the bounded runtime transitions and result1 handling accordingly. Original/native represented states match both defender preparations, both comparisons (score149, result1, strength3, loss0), and both contact-clock updates. The continuous test asserts arrival at the second contact clock; the next dispatch remains explicitly unsupported. The reusable checker accepts --two-defender-original for these six boundaries. All65 CTests, Windows build and full private original comparison passed.

Original choice actions1/1 were independently checked with the native-sampled bytes. The original replay explicitly sets those verified actions, fixes random137/92 at preparation/comparison, and acknowledges presentation; it is not live original rendering or timing. Next trace original dispatch at80ED and compare the subsequent pass flight and recipient possession before extending the runtime. Private checkpoints: ../Captain-Majid-analysis/rebound-variant-write-observation; native files use equalizer-continuous-verified-rebound-two-defender-pass prefix. Current changes remain uncommitted. Overall progress is unmeasured; complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Two-defender ordinary pass investigation

At player5's clock148 encounter with defenders17/20, selected ordinary pass and aimed at player8. Original/native action-menu polls and pass-target initialization match; the reusable checker now covers these boundaries. Original generic AI choices at the native sampled random bytes are action1/subtype0 for both defenders. The native continuous diagnostic reaches the first defender comparison but returns unsupported capability7. All65 CTests and the extended original checker pass; the diagnostic intentionally records that unsupported result rather than treating it as a passing contact comparison.

A constructed original replay with both verified choices explicitly set and random137/92 before attacker preparation/comparison gives first result1, strength3/loss0, and eventually player8 control. However, its defender-prepared RAM has ball variant0 while the native checkpoint has variant2; the full represented boundary comparison therefore fails. Do not implement the result or claim end-to-end parity until this discrepancy is traced through the original presentation/callback and sampling order. A separate controlled155/195 replay gives first-defender interception and player17 control, but is a different sample and does not validate the native sequence. Private observations: ../Captain-Majid-analysis/rebound-two-defender-pass-real-20261114 and rebound-two-defender-pass-20261114; native diagnostic files share equalizer-continuous-verified-rebound-two-defender-pass prefix. Next trace ball-variant writes without resetting the original call stack, reconcile presentation semantics, then compare both defender contacts and possession. Overall progress unmeasured; playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6 Astra for original-call tracing.

## 2026-11-14 - Home kickoff reaches two-defender action menu

Continued the 1-2 kickoff with player5 moving right. Original and native represented states match through 65 control, clock and field boundaries, then contact with defenders17 and20 at clock148 and the resulting human action menu. Extended the continuous replay and original checker to cover the journey and menu. All65 CTests and the private original comparison passed. No new gameplay rule was inferred; this increment verifies existing behavior. Controlled random samples and presentation acknowledgements are not live NMI, audio or rendering.

Next choose and trace an action against both defenders, compare contact outcomes and possession, and continue the playable match. Current private original checkpoints are ../Captain-Majid-analysis/rebound19-shot-original/journey-last.ram and contact-menu.ram; native snapshots share prefix equalizer-continuous-verified. The current worktree remains uncommitted. Overall progress is unmeasured; complete playable match and visible desktop acceptance are unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Rebound goal restart and kickoff compared

Continued player19's verified 1-2 rebound goal through post-goal cleanup, kickoff formation, receiver selection, ball placement, handoff and control. All six represented boundaries match the original: home player5 controls at (108,108), clock153. The restart saves/reloads byte-identically. The reusable original checker now includes these boundaries. Windows build, all65 CTests and the continuous private replay/original comparison passed. Controlled presentation acknowledgements do not verify live original rendering, NMI, audio or frame timing.

Next follow player5's possession from this 1-2 kickoff and trace the next unsupported gameplay action. The represented match remains incomplete; overall progress is unmeasured, and visible desktop acceptance remains pending. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/rebound19-shot-original.

## 2026-11-14 - Player19 rebound shot and goal compared

Continued the goalkeeper punch recovery to player19's unopposed shot. Original/native represented states match defensive selection, shot choice/preparation, clock and field movement, goalkeeper entry and comparison, and goal registration: score 1-2. Original retains the previous ball cell5 and fractional bytes249/166 during recovery; its next shot checks that retained cell before calculating flight, reaching the keeper without a flight. Native now preserves that observed bounded behavior and the intermediate states and goal save/reload. Extended the private original checker with --rebound-shot-original. Windows full build, all65 CTests, continuous replay and original comparisons passed.

This is one controlled sequence, with acknowledged presentation rather than live original rendering. Next compare and implement the post-goal restart and continue the match; restart is not yet verified for this goal. Private evidence: ../Captain-Majid-analysis/rebound19-shot-original. Overall progress remains unmeasured; a complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Unopposed shot, goalkeeper punch and rebound verified

Continued player17's power7 shot through no-defender dispatch, all five flight boundaries, goalkeeper entry and result2 punch. Original/native represented states match through player19 recovering the rebound at (60,140), clock154, and entering goal-area phase65. Rebound goal-area state saves/reloads byte-identically. Added durable comparisons for these shot/save/rebound boundaries to check_confirmed_pass_contact.py via --shot-original. Full Windows build, all65 tests, continuous replay and original comparisons passed.

The no-defender prefix uses one tick (90DD/table9109), not the earlier defended prefix. The subsequent result0 handler8410 retains defender4/action2 and calls9095, charging another tick before flight without another field-movement round. A continuous original execution from the earlier one-two decision independently confirmed clocks155/155/154 at shot clock/field/keeper boundaries, so this is not an isolated-observer stack artifact. Runtime preserves the observed scratch/facing bytes and remains bounded to this captured sequence. Private evidence: interceptor17-area-shot-original, including continuous-shot-clock/field/keeper.ram. Current native state is equalizer-continuous-verified-equalizer19-rebound-area.cmjsession. Next trace player19 goal-area defensive selection and attacking choice; original state has route1, random62/69, ball variant1. Overall progress unmeasured; complete playable match and live desktop acceptance remain unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - Interceptor goal-area shot chosen and prepared

Original selects no defenders at player17 (77,107), clock156. Native now reaches choices-done, samples seed697902401 (random65/37), chooses action0 subtype1, and prepares power7. All represented states match, including the empty selection. The reusable checker now verifies twelve one-two/goal-area boundaries plus the six defended-pass boundaries. Windows build, all65 CTests and continuous original comparison pass. This remains a bounded captured runtime sequence, not generalized AI or live presentation.

Next implement the unopposed shot dispatch. Private interceptor17-area-shot-original contains 829d-1,82a0-1,83f5-1,83f8-1,e773-1..5,e7cc-1,dd1c-1 RAM. Original no-defender route82AA calls90DD, whose action-indexed elapsed table is9109 (distinct from defended prefix908E). For this shot, clock156 becomes155 with field.elapsed1 at83F5; field step resets elapsed/random-first at83F8; first flight starts at clock154. Do not reuse the old defended shot two-tick prefix or the current empty-pass zero-tick helper. Current native stops deliberately after shot preparation (phase79); shot flight/keeper outcome still unimplemented for this sequence. Overall progress remains unmeasured. Suggested model: GPT-6.1 Terra High.

## 2026-11-14 - One-two saves and goal-area setup verified

Extended save validation for the observed interception/one-two sequence. Preparation, outward setup, receiver swap, return setup, contact and goal-area setup save/reload byte-identically. Missing new comparison content fails atomically. The new player17 reception at (77,107), clock156 now proceeds to goal-area phase65; represented state matches the original. The original checker covers nine one-two boundaries. Independent review found no remaining important defect in the pass/comparison/save increment; the final goal-area setup extension was verified separately. Next continue the defensive choices and attacking decision from phase65. Overall progress remains unmeasured; complete playable match and visible desktop acceptance remain unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-13 - Interceptor one-two reaches defended return flight

Continued the verified player17 interception through 37 movement/control boundaries, action2 continuation, then another 39 boundaries and the original action3 one-two choice at clock158. Added the original first-eligible-teammate selector (strict x/y distance below20, roster order, excluding carrier); 2,048 constructed original comparisons passed. Runtime support remains bounded to the observed choice and presentation sequence. Player18 receives at (108,108), player17 advances24 pixels, and the return flight targets cell39. Six represented setup/swap boundaries match the original; native arrival coordinates (76,108) and defender4 selection also match. These are controlled CPU observations and acknowledged presentation, not live animation or frame timing.

Windows build, all65 CTest checks, continuous replay, and the extended original checker passed. Resolved the return-contact discrepancy using original routine bank26:88A2 selector5, pair index14 (one-two action3/defense2). New optional CMJSHOTg data supplies its comparison separately from ordinary-pass pair6; older packs still load and explicitly lack this new capability. Original/native result1 reduces power11 to10. Represented contact-cleanup and receiver states match: player17 enters goal-area possession (77,107), clock156. The extended checker now verifies eight one-two boundaries. Private interceptor17-one-two-original holds the observations; field-ai-g-20261113.cmjpack supplies the new private data. Full Windows build, all65 tests and continuous original comparison passed after this change. Next continue the goal-area decision. Visible desktop acceptance is still pending; the generated control bitmap explicitly labels player17. Overall progress remains unmeasured; a complete playable match is unfinished. Suggested model: GPT-6.1 Terra High, or GPT-6 Astra for tracing.

## 2026-11-13 - Defended pass contact and opponent control compared

Aimed player5's ordinary pass at player8 with defender17 selected. With explicitly controlled random155/195 before original preparation and comparison, original/native represented states match at preparation, defender preparation, result3 interception, handoff, control-ready and the next neutral control poll. Opponent player17 controls at (118,107), clock163. The native control state saves and reloads byte-identically. Added reusable original observer and six-boundary checker.

Corrected the investigation observer: resuming target polling at D80A with reset SP50 discarded the menu return stack, sending execution into a different comparison routine. Replaying from menu entry preserves that stack. No production arithmetic or content-table change was justified. The isolated control test also requires a nonzero demo random seed. Focused Windows test build and all65 registered CTest checks passed. The extended continuous replay now passes through the new control helper, and all six new represented boundaries match the original. Visible-window acceptance remains pending. Controlled CPU acknowledgements are not live rendering, NMI, audio or timing. Private evidence: ../Captain-Majid-analysis/equalizer5-contact-corrected. Overall progress remains unmeasured; a complete playable match is unfinished. Next complete continuous replay/window acceptance, then follow opponent17's next decision. Suggested model: GPT-6 Astra for original-call tracing.

## 2026-11-13 - Home player5 reaches defended pass target

After the 1-1 equalizer, continued the controlled replay through 39 movement, clock and field steps. Original and native represented states match at each step, at contact with defender17, at the human action menu, and through selection and initialization of an ordinary pass target. Player5 is at (119,108), clock165; the target state saves and reloads. No engine behavior changed in this verification increment.

Windows CMake build, all 65 tests, the continuous private replay and original comparisons passed. Random inputs and presentation acknowledgements are controlled; real rendering, NMI, audio and timing remain unverified. The pass has not yet been aimed, resolved against the defender or followed to possession. Next trace those boundaries in the original and continue the native replay. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High.

## 2026-11-13 - Second-half equalizer and home kickoff

Continued player17's controlled goal-area shot through its two-tick clock update, field movement, four flight boundaries, goalkeeper menu and original result0. Native and original represented states agree through goal registration: the score becomes1-1. The subsequent acknowledged goal cleanup, kickoff formation, receiver, ball placement, handoff and control also match; home player5 controls at (108,108), clock168. The goal and kickoff control save and reload. Corrected stale move flags during the sampled shot preparation and added a reusable private-output original shot observer.

Windows CMake build, all 65 tests, the continuous private replay and original comparisons passed. Random samples and presentation acknowledgements are controlled; real rendering, NMI, audio and frame timing remain unverified. This is one controlled match sequence, not a complete playable match. Next follow player5 possession and implement the next original-observed missing behavior. Overall progress remains unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Second-half one-two reaches goal-area shot

Extended the controlled replay through player21's ordinary pass to player17, then the original player17 action3 one-two with player18. Original/native comparisons match the choice, preparation, clock, both flight setups and fractional arrivals, player swap, return possession and goal-area setup. Player17 receives the return at (70,104), clock170. The original selects goalkeeper0; native and original match the keeper selection, the sampled action4 defense menu, and the opponent's subtype1 shot choice and preparation at power8. Both flight states and the prepared shot save and reload.

This is bounded to the captured route and explicitly acknowledges the original's runner movement and presentation-dependent values. The earlier partial trace stalled while the original waited for the defensive menu; advancing the menu exposed the next shot. Original random samples and host presentation acknowledgements are controlled; live NMI, rendering, audio and timing are not simulated. Windows CMake build, all 65 tests, the continuous private replay and original comparisons passed. Next trace and implement the shot through goalkeeper resolution. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Second-half three-defender encounter and pass

Continued opposing player20 through 39 controlled movement/clock steps to field contact with home players5, 8 and 9. The original prompt clears two presentation fields and updates its menu cursor/flash state; the sampled native route now preserves those observed effects. Native and original match the prompt, all three skip choices, the opponent's pass choice/preparation, pre-clock, handoff, target, flight setup and eventual control. Opposing player21 receives at (98,172), clock173; the native control state saves and reloads. The original presentation-facing value is normalized at intermediate presentation boundaries, with final control compared normally.

Corrected field pass presentation to select the displayed defender using the original random-derived index. A separate original CPU survey matched all 1,024 random-byte/count combinations for counts1..4. Added reusable field-prompt observation and route0 menu polling. Windows CMake build, all 65 tests, private continuous replay and original comparisons passed. Inputs/random samples and presentation waits are controlled, not live NMI, rendering, audio or timing; the selected defenders chose skip, so this is not evidence of a successful tackle. Next continue player21 and investigate the next interaction. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Second-half opponent pass reaches player20

Extended the continuous replay through four player18 control input samples, 37 controlled control/clock/field steps to the next AI decision, and an ordinary pass to opposing player20. The existing native calculations match original represented states at the AI choice, preparation, pre-clock, handoff, target, flight setup, reception and ready control. The original/native arrival trajectory fractions and cell also match; the transient field ball position is held in the native trajectory until arrival. At one intermediate control-entry boundary the original presentation's facing is normalized; final control matches. Player20 controls at (128,116), clock178, and the match save reloads.

The original checks inject the provisional runtime's sampled random values and acknowledge presentation; this is not live NMI, rendering, audio or hardware timing. Windows CMake build, all 65 tests, the continuous private replay and original comparisons passed. No engine code changed in this verification increment. Next follow player20 toward the next interaction and implement any observed missing behavior. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Player18 controls after the interval

Connected the controlled second-half kickoff handoff to the existing player-control setup. Native and original represented states match at the original E145 boundary: opposing player18 controls at (148,108), score1-0 and clock180. Original kickoff presentation/NMI-dependent ball mode and travel are acknowledged as captured values; ball fractions0/0 and the control state survive a match save and reload. The original calculation moves the ball to the receiver's existing formation coordinates; no separate live player animation is claimed.

Windows CMake build, all 65 tests, the continuous private replay and original comparisons passed. The scene and captured presentation do not emulate live NMI, rendering, audio or timing. Next compare player18's control polling and subsequent decisions with the original. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Controlled second-half kickoff handoff

Extended the continuous replay through the interval reset and opposing kickoff. Original/native represented state matches at initialization, selected side, formation, receiver selection, ball placement and handoff; the score remains1-0, clock180 and opposing player18 receives at (132,132). The interval restart, stamina and final kickoff handoff save and reload. The controlled route reuses the original-derived formation and receiver calculations and explicitly acknowledges the sampled presentation scratch/facing effects.

After this handoff the original presentation moves the ball and players before control; the native runtime stops atomically until those effects are represented. The trace uses a chosen menu input, acknowledged waits and stubbed PPU/mapper writes, not live rendering, NMI, audio or timing. Windows CMake build, all 65 tests, the private continuous replay and original comparisons passed. Next trace and reproduce the kickoff presentation handoff and resume player18 control. Overall progress is unmeasured; a complete playable match is unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Interval stamina and observed restart

The original period-end route enters an interval menu; repeatedly confirming its default choice caused the previous observer to loop. Supplying a directional input then confirmation reaches a new kickoff with score1-0 preserved, clock180 and opposing player18 receiving at (132,132). This controlled CPU trace acknowledges presentation and input, stubs PPU/mapper writes and does not execute live NMI or rendering; it is not a completed playable match.

Implemented original home-team interval stamina recovery: maximum stamina is profile-derived, with period-dependent fractions, the type32 adjustment and original 16-bit arithmetic. The controlled replay now acknowledges the interval scene and reaches a saved native recovery checkpoint; the 11 resulting stamina values match the original. An independent survey matched 512 constructed original/native cases across period selectors0..3, varied stamina and type32. Added a reproducible private-output interval tracer. Windows CMake build, all 65 tests, private replay and original comparisons passed. Only stamina is compared at the scene checkpoint because the original reuses gameplay RAM for scene data; the native next kickoff is not connected yet. Next reconstruct the reset and compare each existing kickoff boundary. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/period-restart-original-20261113.

## 2026-11-13 - Defensive choice registration survey

Extended the private original comparison tool to cover both captured opponent-area lineups and constructed home-area lineups, and restored its Windows executable path. Across 1,793 ordinary action-registration and return cases, represented snapshots and ordered presentation requests matched the original. The additional opponent-area cases cover goalkeeper and field defenders, actions3..6 and five confirm-button combinations. This checks registration up to the next menu boundary, not special moves, stamina charging, AI, rendering or live timing. No engine behavior changed in this increment. The Windows build and all 65 tests passed at the preceding engine checkpoint. Next investigate the period-end scene and remove evidenced obstacles to a continuous match. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/area-registration-20261113-review2.

## 2026-11-13 - Goalkeeper defense directions and presentation

A broader opponent-area survey found that the original overrides the route direction table when selected defender ID is zero, uses a separate goalkeeper icon table, and selects title 13 for that goalkeeper. Other defenders use their route's direction and title tables. Corrected polling, backward navigation, prompt and registration presentation; the earlier description of a shared goalkeeper row was incomplete. The optional CMJSHOTf private pack extends e with the original four directions and seven icons. Older packs remain readable but do not supply this goalkeeper-menu capability.

Controlled original/native comparisons now match 1,024 opponent-area and 1,024 home-area input cases, including represented state and presentation requests. The f pack preserved the e payload, matched all 11 new original bytes, and rejected truncated, trailing and invalid-direction variants. Windows CMake build, all 65 tests, the continuous controlled replay and its original comparisons passed. The input surveys use constructed states and acknowledged presentation; actual rendering, audio and timing remain unverified. The period-end scene remains incompletely traced; next pursue its transition or another original-observed match behavior. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/opponent-area-poll-20261113-review4 and ../Captain-Majid-analysis/area-defense-poll-20261113-review5.

## 2026-11-13 - Corrected goal-area defensive input routing

A broad original-game comparison exposed a regression in the recent goal-area menu change: the home-area route uses direction table 2 for field players, while the sampled opponent-area route uses table 2 for the goalkeeper and table 1 for field players. The engine now selects the table by route and role; a focused regression covers both. Updated the original comparison tool for current snapshots and Windows executable naming.

The home-area survey matched 1,024 controlled original/native input comparisons; the separate controlled opponent-area match replay and original comparisons also passed. Windows CMake build and all 65 tests passed. The comparisons sample constructed inputs and acknowledged presentation, not live rendering, audio or timing. Next investigate the period-end dispatcher toward the next playable period. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/area-defense-poll-20261113-review4.

## 2026-11-13 - Observed period-end return boundary

Continued the controlled original from the period-end clock boundary. It clears ball and script clock modes, requests display51, then clears the high byte of experience slot10 and returns to the higher-level dispatcher with selector255. The engine now exposes the display request, accepts an explicit acknowledgement, and reaches a saved dispatcher boundary. Original/native represented states match at both boundaries, and both save and reload.

The original observation acknowledged display waits and stubbed PPU and mapper interrupt-control writes; it did not execute real PPU, audio or NMI. A later CPU trace entered a higher-level scene and has not yet established the next playable period, so no halftime or match-completion claim is made. Windows CMake build, all 65 tests, private replay and original comparisons passed. Next investigate the dispatcher and scene transition toward the next playable period. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Controlled match reaches period end

Extended the continuous controlled first-match replay from player8's added-time possession to the original period-end boundary. With explicit rightward input and sampled random bytes, all 194 represented movement and clock boundaries match the original. The period ends with player8 at (146,109), remaining time0 and added time exhausted; the native period-end state saves and reloads. This is a meaningful period milestone, not a completed playable match.

The replay still requires the explicit captured keeper Y coordinate and follows one controlled sequence; it does not establish general play, live NMI, rendering, audio or hardware timing. Windows CMake build, all 65 tests, private integration and original comparisons passed. Next trace and implement the original transition after period end, then extend toward a complete playable match. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player8 recovers during added time

Continued player5's result3 contact after the added-time announcement. Native and original match the field movement, loose-ball relocation and recovery; home player8 receives at (95,109), with clock0 and 14 added-time units. The control setup matches the original and saves and reloads. This confirms that defender18 did not take possession in the sampled action4 outcome.

The observed terminal route reuses the area dispatch and recovery calculations while preserving the original action and carried state for this captured case. Windows CMake build, all 65 tests, private replay and original comparisons passed. Inputs/random samples are controlled, the home keeper Y comes from the original capture and presentation waits are acknowledged; live NMI, rendering, audio and frame timing remain unverified. Next continue player8 possession through added time and toward period end. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Home area contact enters added time

Defender18's action4 against player5's prepared pass produces result3 in the controlled original. Native and original match the defender's 60-point preparation, comparison strength/loss and represented contact state. The subsequent contact clock takes the remaining time from 1 to 0 and triggers an added-time presentation with 14 units. After acknowledgement, native and original match the resumed clock, contact presentation and terminal result; that state saves and reloads.

The area-specific continuation is restricted to the captured choices and samples. The period has not ended; the original retains added time and the terminal contact must still be dispatched. Windows CMake build, all 65 tests, private replay and original comparisons passed. The replay supplies the captured keeper Y coordinate, controls random samples and acknowledges presentation waits; live NMI, rendering, audio and hardware timing remain unverified. Next trace the contact's loose-ball dispatch during added time. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Home player5 prepares an area pass

Continued the goalkeeper outlet into home player5's goal-area action menu. With controlled inputs, player5 selects a pass and moves the free target to cell39. The original defender18 chooses action4, and player5's pass preparation spends 20 stamina and yields power6. Native and original represented menu, target, defender choice and preparation states match; the prepared state saves and reloads.

The area-specific action4 choice is bounded to this observed sample; the original produces result3 at the ensuing contact, which remains to be implemented. Windows CMake build, all 65 tests, private replay and original comparisons passed. The replay supplies the captured home goalkeeper Y coordinate; random samples and presentation waits are controlled, while live NMI, rendering, audio and hardware timing remain unverified. Next implement the area contact and trace the one-tick period boundary. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Goalkeeper outlet reaches home player5

The controlled original goalkeeper catch automatically passes to home player5, who receives at (71,109) inside the home goal area with clock1. Native and original match outlet selection, pass setup, flight fractions, reception, goal-area setup and the resulting action menu, which selects opposing defender18. The menu saves and reloads. Corrected the keeper comparison's carried defender cursor and the outlet's goal-area handoff.

The replay explicitly supplies the keeper Y position (124) from the original RAM capture; it is not present in ordinary field snapshots, so an uncaptured position remains an explicit limitation. A previously stalled outlet observation was resolved by tracing the actual goal-area entry rather than assuming a field-control return. Windows CMake build, all 65 tests, private replay and original comparisons passed. Inputs/random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and frame timing remain unverified. Next trace player5's action and period transition. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player16 shot caught at clock1

Player16's prepared shot flies toward (52,124). Native and original match flight setup, defender selection, arrival and fractional coordinates. Defender2's result1 reduces power from 8 to 7 and consumes one tick. With goalkeeper action0 and controlled random samples, the original keeper returns result3 and catches the ball; native and original match the goalkeeper menu, comparison and home goalkeeper possession at clock1. The catch saves and reloads.

The continuation uses existing shot-flight, defender and keeper calculations, with routing limited to the captured sequence. The subsequent automatic outlet remains to be traced; an initial isolated attempt reached the original scheduler without completing, so it is not evidence of an outlet or period result. Windows CMake build, all 65 tests, private replay and original comparisons passed. Inputs/random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and frame timing remain unverified. Next trace the goalkeeper outlet and end-of-period behavior. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player16 shot prepared at clock2

The controlled original selects a subtype1 shot for player16. Native and original match the AI choice, the 90-point shot preparation, the two-tick clock update and the subsequent field movement, leaving clock2 and shot power8. The field-update state saves and reloads. The native continuation is restricted to the sampled state and choices.

The original trace continues through flight to defender2, but its result1 and subsequent period behavior are not yet implemented for this sequence. Windows CMake build, all 65 tests, private replay and original comparisons passed. Random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and frame timing remain unverified. Next implement flight and defender contact. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player16 faces the goalkeeper

The original player16 goal-area scan selects no field defenders and then adds goalkeeper0. The engine reproduces the selected goalkeeper and the controlled action4 choice, with original/native represented menu states and choice/blink arrays matching at each step. The completed menu saves and reloads.

The subsequent original trace chooses a subtype1 shot, reaches clock2, and produces result1 against defender2 in flight; that continuation is not yet implemented. Goalkeeper selection is bounded to the sampled state. Windows CMake build, all 65 tests, private replay and original comparisons passed. Random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and frame timing remain unverified. Next implement the observed shot and flight. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player13 passes into player16's goal area

Continued the controlled player13 possession from clock5 to clock4. The original preserves a defender cursor from the earlier contact; the engine now accepts it through movement, the AI decision and pass. Player13 selects an ordinary pass to player16. Native and original represented movement, choice, preparation, flight and goal-area entry match; player16 reaches (68,141), clock4, with no preliminary cell defenders. The goal-area setup saves and reloads.

The sampled pass uses the original high-bit defender threshold and this particular goal-area handoff is bounded to the captured state. Windows CMake build, all 65 tests, private replay and original comparisons passed. Inputs/random samples are controlled and presentation waits acknowledged; live NMI, rendering, audio and frame timing remain unverified. Next trace the full defensive lineup and the attack. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player13 wins the relocated ball

After defender3's result3 and the contact field update, the controlled original runs a scripted relocation to (76,84), then a four-step loose-ball race. The engine reproduces the observed two-round contest between players10 and 13; opposing player13 wins. The native race field, including player coordinates and fractional bytes, matches the original, as does the resulting player13 control state at clock5. That control state saves and reloads.

The relocation is bounded to this captured result and random sample; the existing race and experience routines perform the numeric continuation. Windows CMake build, all 65 tests, private replay and original comparisons passed. Inputs/random samples are controlled and presentation waits acknowledged; live NMI, rendering, audio and frame timing remain unverified. Next continue player13 possession toward period end. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Shot contact clock and field update

Continued the player19 goal-area shot after defender3's result3. The engine applies the original contact clock cost, reaching clock5, then reproduces the following field update and random-byte result. Native represented snapshots match the controlled original at both boundaries. The observed recovery next runs a scripted relocation and a loose-ball race; the original gives the ball to opposing player13, but that recovery remains to be implemented.

Windows CMake build, all 65 tests, private replay and original comparisons passed. This is a captured continuation with controlled randomness and acknowledged presentation; live NMI, rendering, audio and frame timing remain unverified. Next reproduce the relocation and race rather than treating result3 as automatic possession by defender3. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player19 shot contact

The sampled subtype1 goal-area shot meets defender3, whose selected action3 costs 80 stamina. The engine now uses the original shot-defense comparison data and reproduces the observed result3, including defender stamina, contact strength and loss; the state saves and reloads. Represented native and original state match at the comparison boundary.

The original continuation reduces the clock to 5 and gives the ball to opposing player13 at (76,84); the engine has not yet implemented that recovery. The contact continuation is limited to the captured situation. Windows CMake build, all 65 tests, private replay and original comparisons passed. Random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and hardware timing remain unverified. Next reproduce the clock and player13 recovery. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player19 goal-area shot choice

After the controlled four-defender choices, the original generic goal-area AI selects candidate0, producing shot action0 subtype1. Native selection uses the extracted candidate table and matches the original represented state at the choice and preparation boundaries. The shot preparation costs 90, and its state saves and reloads. The continuation is restricted to the captured position, choices and random sample.

The original trace continues to a defender3 contact and a result3 at clock5, but the engine has not yet reproduced that contact. Windows CMake build, all 65 tests, private replay and original comparisons passed for the implemented boundaries. Random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and hardware timing remain unverified. Next reproduce and verify that contact and ownership. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Corner defensive menu choices

Continued the player19 goal-area prompt through four controlled defensive choices. The original and native agree at each sampled menu input, confirmation and registration: direction1 chooses action4 for goalkeeper0 and action3 for field players3, 4 and 7, producing [4,3,3,3]. Represented state, choice arrays, subtypes and blink state match; the completed prompt saves and reloads.

Fixed the general goal-area direction lookup to use the selected player's goalkeeper or field-player table. Corrected the observed initialization blink counter to zero. The runtime continuation is bounded to this captured prompt. Windows CMake build, all 65 tests, private replay and original comparisons passed. Inputs and random samples are controlled, with presentation waits acknowledged; live NMI, rendering, audio and hardware timing remain unverified. Next trace the opponent's resulting attack and contact outcomes. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Corner goal-area defense initialized

Continued the original player19 goal-area entry beyond the preliminary single-cell defender4 selection. The subsequent proximity scan selects players3, 4 and 7, and the original adds goalkeeper0 ahead of them. The engine reaches the same initialized four-slot defensive choice state for this controlled continuation; represented state matches the original at the initial menu boundary, and the state saves and reloads. This corrects the earlier impression that defender4 was the final lineup.

The goalkeeper insertion is explicitly limited to this captured state and sampled random values; it is not a general implementation of every goal-area keeper-selection case. Windows CMake build, all 65 tests, private replay and original comparison passed. The trace acknowledges presentation waits and uses controlled randomness; live NMI, rendering, audio and frame timing remain unverified. Next implement and compare the four defensive choices and ensuing attack. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player17 pass into the goal area

Continued the second-corner possession through player17's movement and decision. With controlled random samples, player17 passes to player19 at (52,124), clock6; the original selects home defender4 in the goal-area setup. Native and original represented movement, pass preparation, flight and goal-area setup match, and the prepared state saves and reloads.

Fixed the pass-flight defender threshold: the original uses 38 when the action auxiliary high bit is set, otherwise 255; the observed corner passes use 77. The previous threshold incorrectly detected defenders on this pass. The goal-area handoff is bounded to the observed continuation. Windows CMake build, all 65 tests, private integration and original comparisons passed. Random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and frame timing remain unverified. Next trace defender4's decision and the subsequent attack. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Two corners through player17 control

Continued the original corner sequence beyond formation. Player20's first pass targets player17 and encounters defenders [2,7,5,1]; defender2 produces result2, and the loose ball goes out again at (44,148), retaining fractions (22,209). The second corner uses the other original formation, consumes 18 clock ticks, adds one more unit of added time, and passes to player17. Original/native represented setup, both formations, clock, flight, block, boundary, second flight and player17 control match; player17 receives at (60,92), clock8. The second control state saves/reloads.

The corner continuation is bounded to these observed states and requires the private CMJSHOTe formation extension. Existing numerical pass, defender comparison, clock and recovery routines are reused; the observed result2 boundary no longer skips directly to an unsupported recovery. Windows CMake build, all 65 tests, private integration and original comparisons passed. Traces use sampled randomness and acknowledged waits without live NMI, rendering, audio or hardware timing. Next continue player17 possession toward period end. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Opponent corner formation and clock

Continued the saved goalkeeper rebound into the original opposing corner route. The engine clears the observed temporary status, selects corner position6 and player20, places both teams, and prepares the corner pass through the original 18-tick clock update. Controlled original/native represented states match setup, position, taker, all represented formation positions and the clock at 28 with one added-time unit. Formation and clock snapshots save/reload; missing formation content rejects atomically.

The new optional CMJSHOTe data-only extension exports the original eight restart position tables and taker cells into a private pack. Older pack bytes remain unchanged after the header; missing content stops this continuation. The placement routine preserves player fractional coordinates and mirrors the original side11 positions. The private export command is `.venv\Scripts\python.exe tools/export_shot_content.py ..\Captain-Majid-analysis\Japanese-base-md5-77012436.nes ..\Captain-Majid-analysis\field-ai-e-20261113.cmjpack --team-id 3 --include-corner-formations`. No ROM or derived pack is committed.

Windows CMake build, all 65 tests, private integration, malformed/truncated pack rejection and original comparisons passed. Random samples and presentation acknowledgements are controlled; live NMI, rendering, audio and hardware timing remain unverified. The original trace continues into a corner pass, which is the next engine task. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player21 shot saved out of bounds

The observed player21 continuation reaches defender2 at clock49; with that defender explicitly set to skip, the original selects an ordinary shot. The shot meets defender5, whose comparison result is 0, and reaches the home goalkeeper at clock46. With goalkeeper action0, original and native comparison result is 2. The original then sends the loose ball out at (44,116), preserving fractional bytes (7,91). Native represented states match the controlled original through the keeper decision, save and boundary restart; the boundary state saves/reloads.

Fixed the captured shot variant and presentation state, carried cursor validation, and the previously rejected rebound boundary when kickoff context remained. The boundary change is restricted to the observed case; an existing unrelated unsupported boundary still rejects atomically. Windows CMake build, all 65 tests, focused replay and original comparisons passed. The trace uses explicit skipped defense, goalkeeper choice, sampled randomness and presentation acknowledgements; it does not establish live NMI, rendering, audio or timing. The restart after the out-of-bounds boundary is not yet implemented for this sequence and is next. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player14 passes after defender skip

Following the interception, player14 advances to clock55 and meets defender3. The original retains the earlier defender cursor value1 through this contact and the following pass. Validation now accepts the observed carried state through the defender menu, flight and player21 control, rather than throwing or resetting it. With defender3 explicitly set to skip, original and native choose a pass to player21; player21 receives at (69,167), clock54, and the saved control state reloads.

Controlled comparisons match 67 original/native movement boundaries, skip confirmation, attacker preparation, clock, pass handoff and recipient setup. Windows CMake build, all 65 tests and the private replay passed. These traces use explicit inputs and injected random samples, and acknowledge waits without live NMI, rendering, audio or hardware timing. Next continue from player21 control. Overall progress is unmeasured and a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player14 intercepts player4's pass

At player4's five-defender contact, the controlled pass to player3 produces original defender choices [1,2,1,2,0] for players12,14,17,18,19. Defender12's contact returns 0; defender14's contact returns 3 with subtype128, and opposing player14 takes control at (98,139), clock60. Native/original represented states match target confirmation, all five choices, both defender preparations and comparisons, and interception/control. The subtype128 compared state and player14's subsequent control save/reload.

Extended the observed fifth-defender block, deferred presentation state and second-defender interception instead of incorrectly continuing the pass. Original trace injects the same samples before AI choices and attacker preparation and acknowledges presentation; it does not run live NMI, rendering, audio or frame timing. Windows CMake build, all 65 registered tests, focused replay and controlled original comparisons passed. Next continue the intercepted possession. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player4 reaches five-defender contact

Continued player4's sampled possession with rightward input from clock68 to clock63. All 65 native/original control and field-update boundaries match represented state. Player4 meets opponents12,14,17,18,19 at (101,140), and the original action menu matches and saves/reloads.

The previous pass leaves the original's defender cursor at 2 even after player4 receives the ball. The engine previously threw an exception when this carried-over cursor reached the next contact. Validation now accepts this precisely observed five-defender context without inventing a reset. Windows CMake build, all 65 registered tests, private integration and original comparisons passed. Inputs and random samples are controlled; live NMI, timing, rendering and audio remain unverified. Next trace player4's chosen action and the five defenders. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Home player3 passes through two defenders

Continued from player3's interception with an explicit rightward input. At clock71 player3 meets opponents15 and16 and chooses an ordinary pass to player4. In the controlled original, both defender comparisons return 0; the pass reaches player4 at (84,140), clock68. Original/native represented states match movement, menu, target initialization, AI choices, both contact preparations/results/clocks, dispatch, flight and control. Player4's control state saves/reloads.

Fixed ordinary pass-target initialization to clear stale move flags, as the original did for five tested input values (0,1,3,128,255). Added the observed left-facing presentation and player4 control handoff for this specific continuation. A first original trace injected the attack random sample too late and falsely suggested an interception; replaying with the identical sample before original attack preparation produced the two verified result0 contacts. Windows CMake build, all 65 registered tests, focused replay and original comparisons passed. Random samples and presentation acknowledgements are controlled; real NMI, graphics, audio and timing remain unverified. Next continue from player4 control. Overall progress is unmeasured and a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player19 action3 intercepted by player3

Extended the controlled first-match sequence beyond the two skipped defenders. Player19 chooses the observed action3 at clock77, with teammate14 selected. The engine now reproduces its two observed flight legs: the first arrives at (84,132), the second at (52,132), preserving both fractional bytes. The second leg encounters defenders3,4,5,7. Original field-comparison data yields result3 for defender3, who takes possession; native and original then agree at home player3's control at (77,135), clock74.

The action3 route is bounded to this captured state and sampled inputs; it is not a general implementation of every one-two or AI choice. Choice, first-flight arrival and second-flight defender selection save/reload. The private replay compares the represented choice, preparation, clock, both flight setups, interception and control against controlled original CPU observations. Windows CMake build, all 65 tests, focused integration and original comparison passed. The Windows integration-test executable uses an 8 MiB stack because this long replay nests large value snapshots. Original traces inject random values and acknowledge waits without live NMI, graphics, audio or frame timing. Next continue from player3 control. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Two skipped defenders and player19 fallback

The sampled player19 possession reaches a field-defense prompt at clock80 with defenders3 and5. With both set to skip, controlled original/native comparisons match both confirmations, the generic opponent's candidate3/action2 choice, preparation, clock, handoff and control setup. Player19 keeps possession on side11 at clock79. The original menu confirmations and subsequent CPU routine were run from the captured field state with explicit choices and random bytes.

Fixed the generic opponent action router to accept the observed empty-option action2 after a defensive menu, instead of rejecting it. For the captured sequence, also preserve the original menu cursor and carrier-cell changes. The broader original presentation and live timing remain unverified; this trace acknowledges waits and does not simulate NMI, rendering or audio. Windows CMake build, all 65 tests (before the final defensive null guard), focused replay and original comparisons passed. Next continue from player19 control. A complete match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player21 passes to player19

Continued the sampled side11 possession after player16's pass to player21. Original/native comparisons cover 37 idle and world-step boundaries, two action2 decisions, another movement cycle, and an ordinary pass choice by player21 to player19. The pass encounters no defender in this observation; player19 controls the ball at (98,140), clock84.

The comparison exposed an original presentation-facing change at this specific player21 pass handoff. The provisional engine now reproduces that observed case; it is intentionally bounded, not a general inference about pass animations. Original/native represented states match pass preparation, handoff, target, flight and recipient control. Windows CMake build, all 65 tests, focused replay and original comparisons passed. Original traces inject sampled random bytes and acknowledge presentations without real NMI, live timing, rendering or audio. Next continue player19 possession. A complete match remains unfinished; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player16 pass survives defender6 contact

Fixed a continuity gap in the sampled same-cell goal: the post-goal restart now retains the known fractional ball coordinates instead of discarding them when no trajectory was created. A saved goal reload followed by kickoff retains fractions (79,152). This lets the sampled opponent pass begin without fabricating a position.

The private original/native chain continues through player16's AI pass choice, movement, pass preparation and flight. Defender6 is selected along the path and the original contact result is 0; both sides continue the pass, and side11 player21 receives the ball at (119,172), with clock88. Compared represented states match at preparation, clock, handoff, target, flight, after contact and control. Native regression checks selected defender6 and player21 possession.

Windows CMake build, all 65 tests, private end-to-end replay and original comparisons passed. The original trace uses injected sampled random inputs and presentation acknowledgements; live frame/random timing, rendering and audio remain unverified. Next continue from player21's possession. A complete match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Opponent kickoff reaches the first field round

Extended the private original/native integration sequence after player3's 1-0 goal. Opponent kickoff formation, receiver selection, ball placement, presentation handoff and control setup match represented original state; side11 player16 controls the ball at (148,148). Eleven idle control polls expire the decision timer, the clock advances from 91 to 90, and the next field round returns to player16 control. All compared represented state matches, including movement. The original receives the same sampled random inputs as the native provisional generator; the field-round input is captured before the original consumes it.

Windows CMake build, focused private integration and controlled original comparisons passed. Kickoff/field behavior reuses the existing implementation; this increment extends end-to-end coverage rather than claiming a new general rule. Traces acknowledge presentations and do not simulate NMI, rendering, audio or live timing. Next continue player16's possession to the next original decision or contact. A complete match remains unfinished and progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player3 goal and opponent kickoff handoff

The sampled player3 shot now continues past four defenders into a goalkeeper decision and a goal. The original's stored ball cell already equals the target, so this observed route reaches the keeper without inventing a flight. Represented original/native states match movement, dispatch, target, keeper entry, choice, result, goal and kickoff handoff. The keeper chooses action1 and result0; the score becomes 1-0 and player3 gains 15 experience. The scored state saves and reloads, and the restart switches to side11 with kickoff marker4.

Windows CMake build, all 65 registered tests, the private integration sequence and controlled original comparisons passed. The original trace injects sampled random values and acknowledges presentation without live NMI, graphics or audio; this is a bounded reconstruction, not evidence of a complete playable match. Next trace the opponent kickoff and continue the match. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.

## 2026-11-13 - Player3 shot clears four goal-area defenders

The sampled player3 shot now passes all four goal-area defender contacts. Controlled original/native represented states match each defender's preparation, result0 comparison and contact clock, followed by the exhausted-prefix clock at 92. The new private CMJSHOTd extension supplies the original shot-versus-field-defender comparison tables; c and older packs remain readable and reject this continuation atomically when the data is missing. Partial contact progress saves/reloads. A synthetic format check rejected malformed d packs, and a private pack check matched the original data.

Windows CMake build, all 65 registered tests and the original contact comparisons passed. The original trace injects sampled random bytes and acknowledges presentation without live NMI, rendering or audio; only this bounded sequence is implemented. Next trace the shot's movement, goalkeeper/flight and resulting possession. A complete match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.


## 2026-11-13 - Player3 shot and four defender choices

The observed player3 goal-area shot now calculates the original four opposing defender choices from the existing private AI tables: 2,3,2,2 for defenders12,15,17,21. The original and native represented states match shot confirmation, each choice and shot preparation at power11. Partial defender selection and completed choices save/reload. The new AI routine is restricted to the observed generic records and position; unobserved candidates reject rather than guessing.

Original-only continuation observes four result0 contacts and a clock92 prefix, but these contacts are not yet implemented for this new route. The trace injects sampled random bytes and acknowledges presentation without live NMI, graphics or audio. A Windows CMake build, all 65 registered tests and the controlled original comparison passed. Next export the original shot-versus-field-defender goal-area comparison data and reproduce those contacts, clocks and the resulting shot. A complete match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-shot-original-20261113.


## 2026-11-13 - Player3 faces four goal-area defenders

The player4 rebound now continues into player3's attacking goal-area menu. The original and native represented states match at area entry, area setup and the action menu; field defenders12,15,17,21 are selected while the goalkeeper is stunned. The selected four-defender menu saves and reloads. Selection uses the existing field-defender scan and is guarded to the observed state.

The original trace uses injected prior state and random samples with presentation acknowledgements, without live NMI, rendering or audio. Windows CMake build, all 65 registered tests and the focused original comparison passed. Next trace player3's choice and the four defenders' original responses. A complete playable match remains unfinished, and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player4-shot-original-20261113.


## 2026-11-13 - Player4 goalkeeper confrontation recovered by player3

The player4 rebound now continues through an ordinary goal-area shot against goalkeeper11. In the sampled original and native sequence the goalkeeper chooses action3, the shot is prepared at power6, the comparison returns result2, and player3 on the home side recovers at 180,124 after the goalkeeper is stunned. Original/native represented states match shot confirmation, AI choice, preparation, comparison, clock, movement, recovery entry and recovered owner. Ball fractions 79/152 survive a runtime save/reload.

The original observer injects the sampled provisional random bytes and acknowledges presentation without real NMI, rendering or audio. The behavior is restricted to the observed state and is not general goal-area parity. Windows CMake build, all 65 registered tests and the private original comparison passed. Next follow player3's recovered goal-area interaction and continue toward a complete playable match. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player4-shot-original-20261113.


## 2026-11-13 - Player6 shot saved; player4 recovers

The sampled player6 goal-area shot now computes its target, travels through six original-matched flight-cell crossings and reaches opponent goalkeeper11. The original and native goalkeeper choose action1 and result2; after the saved shot, player4 on the home side recovers at 196,124 with fractional ball coordinates 79/152. The recovery and the subsequent player4 goal-area menu, including goalkeeper11 selection, match controlled original represented states and save/reload. The original shot clears the earlier pass flight flag before flight; the engine now does the same for this observed route. The goalkeeper-save presentation's facing change is acknowledged explicitly.

A Windows CMake build, all 65 registered tests and the focused original comparisons passed. Original traces use injected random/state/target data and acknowledged presentation, not live NMI, graphics or audio. Continue with player4's goalkeeper confrontation and original-observed outcomes. This is a bounded reconstructed match path, not a complete playable match; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player6-shot-original-20261113.


## 2026-11-13 - Player6 goal-area shot reaches dispatch

The observed player6 ordinary shot from the attacking goal-area menu now reaches its shot dispatch. Controlled original/native represented states match selection with subtype2, preparation at power9, first clock, field movement and the second clock/dispatch; runtime save/reload preserves that dispatch. The next original-only trace reaches shot target cell233 at distance27 and flies to the goalkeeper boundary; that flight and outcome have not yet been connected in the native route.

The original trace supplies sampled random bytes 34/217 and acknowledges presentation; it does not simulate NMI, rendering or audio. A Windows CMake build, all 65 registered tests and the focused original comparison passed. Continue with original-compared target, flight and goalkeeper resolution. Complete match behavior remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player6-shot-original-20261113.


## 2026-11-13 - Player6 reaches attacking goal-area menu

The player9 pass timeout now continues into player6's attacking goal-area setup and action menu. The controlled original/native represented states match at recovery area entry, route1 setup and the menu, where no defender or goalkeeper is selected for the sampled position. The menu survives runtime save/reload. The runtime acknowledges the original facing change before displaying it. The previous pass action and original retained defender cursor and flight flag survive the entry; the selection guard is restricted to this observed state.

Windows CMake build, all 65 registered tests and the private original comparison passed. The original trace injects represented state, target and random values and acknowledges presentation without real NMI, rendering or audio. Next select and trace player6's goal-area action and its outcome; other goal-area selections and complete match behavior remain unfinished. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player6-goal-area-original-20261113.


## 2026-11-13 - Player9 five-defender pass recovered by player6

From the provisional rebound continuation, player9's ordinary free pass now crosses five defenders and reaches player6 at 180,156 after a three-round timeout. Controlled original/native comparisons match the injected encounter menu, each original AI choice (1,2,0,1,1), pass preparation, all five contact preparations/comparisons/clocks, dispatch, field movement, target, each flight cell, arrival defender16 contact and the player6 recovery. The recovered ball fractions 16/17 survive runtime save/reload. The original selects its pass-presentation defender by the random-derived index; this sample waits until defender3, so the earlier contacts retain ball variant0 and the later presentation retains cursor130. The completed defender prefix retains cursor5. The engine now handles these observed boundaries without prematurely applying presentation.

The original trace injects represented native state, random bytes and target scratch values; presentation is acknowledged, not live NMI, rendering or audio. It does not establish general five-defender behavior. An initial trace omitted the target scratch byte and led to a different apparent recipient; it was corrected before the final comparisons. A Windows CMake build, all 65 registered tests and the focused original checks passed. Next trace player6's recovered goal-area entry and continue toward a complete playable match. Overall progress remains unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player9-pass-contact-original-20261113.


## 2026-11-13 - Rebound continues through player9 control

The player9 rebound now proceeds through acknowledged control entry and normal control setup. Both represented states match controlled original execution, including the goalkeeper selection retained until control setup; control-ready saves and reloads. Continued neutral provisional play reaches another five-defender contact with selected opponents13,14,18,19,20 at clock108. The separately continued original also reaches those five IDs at clock108, but field positions and random bytes differ because its cooperative observer does not simulate the provisional RNG timing; this is not claimed as contact-state parity. Next inject matching native state at the original contact and trace the menu and the player's next action.

The Windows CMake build, all 65 registered tests and the controlled player9 control comparison passed. Original presentation waits and random scheduling remain approximations, and a complete match is unfinished. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player9-after-rebound-original-20261113 and player9-next-field-original-20261113.


## 2026-11-13 - Player8 blocked goal-area shot recovered by player9

The seeded player8 shot now continues from goalkeeper action3/result2 through the original contact clock, field movement, goalkeeper stun and loose-ball recovery. Controlled original/native represented states match at the clock, movement, recovery entry and recovered owner: player9 on the same side controls the rebound at 172,124, with the original retained goalkeeper selection and jitter byte. Recovery saves and reloads. The clock and movement use shared engine calculations, while observed presentation changes are acknowledged. Windows CMake build, all 65 registered tests, and the private original comparison passed.

A controlled original-only continuation reaches the next player9 control entry with facing64; native control after this recovery is the next task. The original run injects random bytes and acknowledges presentation without live NMI, rendering or audio; other random outcomes are guarded. A complete playable match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player8-goal-area-seeded-original-20261112 and player9-after-rebound-original-20261113.


## 2026-11-13 - Player8 shot goalkeeper contact compared

The seeded attacking goal-area shot now calculates goalkeeper11's action3 contact using an optional private CMJSHOTc comparison extension. Original/native represented state matches the controlled comparison boundary: the keeper's rolled strength is 9, comparison score 78 and result 2. The continuation is guarded to the observed sample; the subsequent loose ball and recovery remain unimplemented. The goalkeeper comparison survives a runtime save/reload, and missing comparison data rejects atomically. C packs preserve earlier payloads; older formats still load and omit the new comparison. The exporter reads its selected values from the verified original cartridge and keeps the pack outside Git.

Windows CMake build and all 65 registered tests passed. A synthetic pack regression rejected truncated, trailing, invalid and mislabelled c packs, and the private pack checker matched its original tables. The original comparison injects random bytes and acknowledges presentation, not live NMI, graphics or audio. Continue from result 2 through clock, movement and player9 loose-ball recovery, comparing each original boundary. A complete match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player8-goal-area-seeded-original-20261112 and player1-shot-original-20261112.


## 2026-11-13 - Seeded player8 goalkeeper choice and shot preparation

The provisional player8 goal-area menu now accepts the observed ordinary shot, computes opposing goalkeeper11's action3 from the original AI data, and prepares the player's subtype2 shot at power11 for random bytes 248/243. The guarded goalkeeper-choice and shot-prepared represented states match controlled original execution; the goalkeeper-choice runtime save reloads. The automated replay test sets the sampled RNG state explicitly, so this does not establish live timing parity. Windows CMake build and all 65 registered tests passed; the private original comparison passed. The original trace injects random bytes and acknowledges presentation without NMI, graphics or audio.

A separate original-only continuation with these bytes produces area result2 and a loose ball recovered by player9 at 172,124; this outcome is not yet implemented. A different controlled sample produced a goal after explicit presentation acknowledgements; it remains original-only evidence. Next compare and implement the seeded goalkeeper contact, loose-ball movement and player9 recovery before extending subsequent control. A complete playable match remains unfinished and overall progress is unmeasured. Suggested model: GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player8-goal-area-seeded-original-20261112 and player1-shot-original-20261112.


## 2026-11-12 - Player8 attacks selected goalkeeper

The player8 loose-shot recovery now opens the human attacking goal-area menu when the observed scan selects opponent goalkeeper11 and no field defenders. The narrowly guarded selection, retained original cursor and menu represented state match the controlled original; the runtime menu saves and reloads. The uninterrupted seed-3 provisional replay reaches this menu at clock125. A Windows build, all 65 registered tests and the private original shot/menu comparison passed; the save/reload test passed after the full suite.

An original-only continuation selecting an ordinary goal-area shot recorded goalkeeper action3, shot power12, and area sequence result1. The cooperative observer then remained in presentation/scheduler work until its instruction limit; it does not establish the final goalkeeper outcome or a game defect. Continue diagnosing the original input/presentation sequence and compare the goalkeeper resolution before connecting that shot. Live timing, most goal-area branches and a complete match remain unverified. Overall progress is unmeasured; suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player1-shot-original-20261112 and player8-goal-area-original-20261112.


## 2026-11-12 - Defended player1 shot recovers to player8

The first-fixture continuation now supports the captured player1 ordinary shot against defender12's action1 tackle. Original/native represented state matched the injected AI random selection, defender choice, attack and defender preparation, comparison result0, contact and dispatch clocks, field movement, shot target, all 12 flight crossings and arrival, loose-ball recovery, and player8's attacking goal-area setup. The shot lands as a loose ball and player8 recovers it near the opposing goal; it is not a goal. The original direct shot-tackle and existing pass-tackle comparison bytes were independently checked equal for the verified cartridge. This path is guarded to the observed player, positions and random sample; other shot-defense decisions remain unsupported.

The original field movement shifts random byte101 to0 in its scratch routine; the native path acknowledges this observed effect. Two motion/facing changes during presentation are also explicitly acknowledged, not simulated. The original traces inject random bytes and use cooperative waits without NMI, audio or rendering. A fresh seed-3 provisional replay reaches player8's attacking goal-area phase65 at clock125 and stops there. Full Windows build, all 65 registered tests and the private original comparison passed. Next trace the human attacking goal-area menu and extend it against original behavior. Overall progress remains unmeasured; a complete match is unfinished. Suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player1-shot-original-20261112.


## 2026-11-12 - Player2 free pass times out to player1

In the continued provisional fixture, player2's defended pass reaches an open target; a four-round race times out and player1 recovers the ball. Controlled original/native represented states match the recovery handoff and control-ready state, including position fractions 173/87. The timeout path is guarded to this observed state and winner. The subsequent defender12 contact and action menu match the original with injected provisional random bytes; the original retains defender cursor1 through both, so validation now accepts that observed continuation. The fresh seed-3 replay reaches the new action menu at clock128.

Original traces inject represented flight/field states and acknowledge presentation waits; live timing, rendering and audio remain unverified. The full Windows build, all 65 registered tests and the private timeout/contact comparisons passed. Next choose and trace player1's encounter, while retaining guards for other timeout outcomes. Overall progress remains unmeasured; a complete match is unfinished. Suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player2-second-flight-original-20261112 and player1-second-contact-original-20261112.bin.


## 2026-11-12 - Player3 pass reaches player2 and next encounter

In the provisional first-fixture continuation, player3's defended ordinary pass reaches an open target. The existing numeric race takes three rounds and gives the ball to player2; controlled original/native represented states match the race winner, control handoff and control-ready state. The scoped runtime guard now admits this observed three-round case. Continued neutral play reaches defender16 at clock135. The original retains the prior defender cursor into field contact and the action menu; validation now allows this captured state instead of throwing. Both contact and menu represented states match controlled original execution, with the provisional random bytes injected. Known ball fractions 109/215 survive the encounter.

The fresh seed-3 provisional replay reaches that next menu from startup; original comparisons inject native state and acknowledge waits, not live presentation or NMI timing. Full Windows build, all 65 registered tests and the private race/contact comparison passed. Next choose and trace the defender16 encounter, including its effect on possession. Other race outcomes and remaining match situations stay guarded. Overall progress is unmeasured, and a complete match is unfinished. Suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/player3-flight-original-20261112 and player2-next-contact-original-20261112.bin.


## 2026-11-12 - Five-defender pass rebounds to player3

The five-defender pass now supports the third selected defender14's action2 result2 in the observed first-fixture state. Controlled original/native represented state matched the third preparation and comparison, terminal contact clock and loose-ball entry, recovery, control handoff and player3 control-ready. The first two action1 result1 contacts have zero power loss in this case; the third terminal result ends the remaining defender sequence. Sixteen original recovery trials varying both fractional bytes preserved them, and the native continuation retains the known bytes for this captured state.

The uninterrupted seed-3 provisional replay now continues from the opening through both player1's interception and this player3 recovery, then reaches a new one-defender action menu at clock142. Original CPU traces injected represented native state and acknowledged presentation waits; this is not live timing, rendering or audio parity. Full Windows build, all 65 registered tests and the private original comparison passed. Next trace the new encounter and continue towards a complete fixture. Other result2 cases and remaining match routes remain guarded; overall progress is unmeasured and a complete match is unfinished. Suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/five-defender-original-20261112.


## 2026-11-12 - First two contacts in the five-defender encounter

After player1's interception, a fresh-start seed-3 provisional replay selects an ordinary pass against defenders 12, 13, 14, 15 and 18. The first two action1 defenders each produce result1 with zero power loss. Starting from the represented native preparation injected into the original CPU, both comparisons and contact clocks, plus the second preparation, matched original represented state. The runtime now supports these bounded result1 cases and reaches the third defender. The private original-only continuation gives the third defender's action2 result2 and enters loose-ball recovery; that outcome has not yet been implemented or compared in the runtime.

The trace injects state and acknowledges presentation waits; original live timing and general result1 cases are not established. The full Windows build and all 65 registered checks passed, along with the focused private runtime and original comparisons. Next compare and implement the third contact and its loose-ball recovery, then continue the fixture. Overall progress is unmeasured; a complete match is unfinished. Suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/five-defender-original-20261112.


## 2026-11-12 - Player1 intercepts the rebound pass

The provisional first-fixture rebound pass now processes the first of four selected flight defenders. Controlled original/native represented states matched defender announcement, preparation, comparison, ball-variant restoration, result presentation, terminal clock, possession transfer, field movement and player1 control-ready. Both produce result3 and give the home side player1 possession; the other three selected defenders do not act after this terminal outcome. The original control-ready setup retains the previous action byte, which the runtime now preserves.

An uninterrupted seed-3 provisional replay from the first-fixture constructor reaches the same interception, returns to player1 control, and advances through neutral control/field cycles to another action menu with five selected defenders at clock151. This replay uses provisional RNG and automatic presentation acknowledgements; the controlled original comparison injects random bytes and acknowledges waits. The full Windows build, all 65 registered tests and the private original comparison passed. Next trace a chosen action through that five-defender encounter and compare each new contact with the original. Live timing, other contact results, remaining match routes and a complete match remain unverified. Overall progress is unmeasured; suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/first-opponent-area-pass-original-20261112 and first-opponent-area-contact-original-20261112.


## 2026-11-12 - Rebound pass reaches four-defender contact

The first-fixture opponent17 rebound pass now continues through empty-area dispatch, movement, flight setup, ten cell crossings and four-defender contact entry. Controlled original/native represented state matched at each boundary, including exact trajectory bytes; defender IDs 1, 3, 4 and 9 were selected in order. A stale original ball-cell byte after the rebound is handled only for the observed state, and the first crossing follows the original single velocity addition. Sixteen controlled original recoveries using varied position fractions preserved both bytes; the runtime retains known fractions for this narrowly identified rebound. The original-only continuation resolves the first contact with result3 and reaches player1 control entry, but native contact resolution and player1 control are not yet claimed.

The original trace injects the provisional AI random bytes and acknowledges presentation waits; live frame scheduling, rendering and audio are not reproduced. Full Windows build, all 65 registered checks and private recovery/flight comparisons passed. An intermediate general runtime test segfaulted after the dispatch grew; moving the new handlers into separate functions fixed it and the full suite passed on rerun. Next compare the first defender preparation and result3, then implement the possession handoff and continue the match. Private evidence: ../Captain-Majid-analysis/first-opponent-area-pass-original-20261112 and first-opponent-area-contact-original-20261112. Overall progress remains unmeasured; a complete match is unfinished. Suggested model GPT-6.1 Terra High.


## 2026-11-12 - Opponent goal-area pass preparation

The provisional runtime now continues the first-fixture rebound into the opponent goal area when the original goalkeeper and field-defender scan selects nobody. The route uses a new opt-in CMJSHOTb extension for original goal-area AI profiles; it preserves earlier formats. A controlled original CPU survey of 5,760 constructed cases matched profile/category/candidate selection and 240 supported ordinary passes; the remaining 5,520 candidates are guarded. For the first rebound, intervening the original random bytes to match the provisional runtime selects opponent19 and cell79. Original/native represented state matched the empty-defender boundary, the AI choice and attack preparation. The new phases save and reload successfully. A private original-only continuation traversed the pass flight and reached a boundary with player1 holding the ball; four human defenders were selected during flight. This is not yet implemented or compared in native flight, and the observed boundary does not establish a general interception rule.

The original traces inject represented state and random bytes and acknowledge cooperative waits; they do not model live presentation, NMI, audio or timing. The Windows build, all 65 registered tests, private runtime/save tests, original survey and pack compatibility/malformed checks passed. The runtime stops after goal-area attack preparation; other goal-area choices and defender scans remain guarded. Next compare the original pass dispatch, movement, flight and four-defender arrival before connecting them. Overall progress remains unmeasured; a complete playable match is unfinished. Suggested model GPT-6.1 Terra High. Private evidence: ../Captain-Majid-analysis/first-opponent-area-original-20261112 and first-opponent-area-pass-original-20261112.


## 2026-11-12 - Generic opponent pass and defended shot to rebound

Generic opponent field AI now resolves team-mapped candidate and recipient profiles while using the raw type-zero special-option gates. Across 11,520 constructed original CPU cases, candidate rows and the supported outcomes matched: 3,780 passes, 1,800 pass fallbacks, 3,600 action2 choices and 300 ordinary shots; 2,040 other candidates remain guarded. A controlled continuation of the fresh fixture matched opponent16's pass to player21 through nine original preparation, movement, target, flight and control boundaries.

The uninterrupted provisional seed-3 replay then advances player21 to a human defensive menu. With the defender explicitly skipped, the original chooses an ordinary shot. The reconstructed state matches original preparation, skip/dispatch clock, field movement, shot target, all four flight crossings, home goalkeeper entry and the selected catch menu. The controlled original/native keeper comparison yields result2; save and loose-ball recovery match, with opponent17 recovering near the home goal and reaching a goalkeeper-area interaction. `tools/check_first_generic_shot_original.py` checks the private snapshots; original state was injected at the shot-preparation boundary and waits were acknowledged. The Windows build and all 65 registered tests passed, as did the private generic-AI, complete-pass and shot/keeper comparisons. The replay now reaches goalkeeper-area phase65 and stops there; the area decision and subsequent play are not yet covered. Live timing, general defended-shot combinations and a complete match remain unfinished. Overall progress is unmeasured; suggested model GPT-6.1 Terra High.


## 2026-11-12 - First fixture reaches opponent control after defended pass

An uninterrupted provisional seed-3 run from the first-fixture constructor now reaches the first encounter, selects a pass, processes a tackle and block, then carries the ball through two flight defenders. In this run the first flight defender, 16, produces the captured special result3 and gains possession before defender18 acts. Original CPU execution with represented native flight state explicitly injected matched opponent16 possession and control-ready. Another controlled input state produced two nonterminal flight contacts followed by a free-ball contest and player2 possession; all five arrival/contact/winner/control boundaries matched. The original choices, presentation waits and random samples are controlled or acknowledged, not live emulator timing.

The mixed tackle/block choices, attacker preparation, six defender preparation/comparison/contact boundaries and dispatch also matched a separate original trace with intervened choice random bytes. The engine now retains a known ball fraction through field-contact entry; in the captured original first encounter $0634/$0636 remained zero from control/field entry through the action menu, matching the constructed kickoff fraction. Other unsupported multi-contact outcomes remain guarded. From the uninterrupted native run, neutral opponent16 possession reaches an AI cell decision at clock168; the current runtime stops because generic opponent field-AI choices are unsupported. The full Windows build, all 65 registered tests, three private runtime checks and the three controlled original comparisons passed. Next trace and compare that decision before extending the generic selector and opponent action. Private evidence: ../Captain-Majid-analysis/first-encounter-tackle-block-original-20261112, first-match-defended-free-flight-original-20261112 and first-match-continuous-flight-original-20261112. Overall progress is unmeasured; full match and live timing remain unfinished. Suggested model GPT-6.1 Terra High.


## 2026-11-12 - Two-defender action-2 pass through player2 control

The provisional match runtime now records generic opponents in selected order, processes supported ordinary action-2 defenses through multiple defenders, and resolves an unopposed free-target race using the existing numeric race model. In a constructed continuation of an original first-fixture encounter (carrier 9, defenders 19 and 20, both action 2), represented original/native state matched both choices, attacker preparation, both defender preparations/comparisons/contact clocks, dispatch clock, field movement, target, flight setup and four cell crossings, player2 free-race win, and player2 control entry. A further control-ready, control-clock and field-round-pending comparison matched with provisional random bytes normalized. `tools/check_first_match_action2_original.py` checks those private evidence files; its older comparison helper normalizes the original loop cursor at later boundaries. Original target random bytes were intervened, presentation and cooperative waits acknowledged. The subsequent provisional field round did not match original player motion and is not claimed as parity.

The first-match launcher path now gets past two-defender pass resolution. With neutral kickoff seed 3 and the sampled target input, its provisional random/positions select two flight defenders (16 and 18) and execution stops at the still-unsupported defended free-target arrival. The controlled unopposed case returns player 2 to control; it is not the outcome of that separate fresh-start seed. Action-2 direct comparison data is opt-in private CMJSHOTa, retaining the Z payload; older formats remain readable. Action2 special/terminal outcomes, multiple flight-defender contacts, complete match and real timing remain unverified. Full Windows build and all 65 registered tests passed, along with private runtime and pack checks. Next trace the fresh-start defended flight against original with explicit input-state intervention. Overall progress is unmeasured; suggested model GPT-6.1 Terra High.


## 2026-11-12 - First-fixture generic pass-defense choices

Z content packs extend Y with the original three generic pass-defense profile rows for team 3. The generic selector resolves the selected opponent through the team mapping for candidate choice while preserving raw type zero for the original special-option lookup. A 6,400-case original CPU comparison covered players 12?21, two roster flag/alternate setups, 20 positions, eight random inputs and two ball variants: 1,120 action-0, 4,080 action-1 and 1,200 action-2 choices matched; none were out of scope. These are constructed inputs, not probabilities or live presentation. Y and earlier content remain supported; Z table bytes and malformed/truncated/mislabelled packs were independently checked.

An original-only cooperative trace started from a captured first-fixture action menu with carrier 9 and defenders 19 and 20. After explicit menu inputs and random-byte intervention at target confirmation, both defenders selected action 2, the pass continued, and player 2 controlled the ball at the final observed handoff. Waits were acknowledged; this is not hardware timing, and the runtime does not yet execute the two-defender or action-2 route. Next compare individual action-2 preparation, comparison, clock and movement boundaries before connecting that route. Private evidence: ../Captain-Majid-analysis/first-encounter-pass-original-20261112. Windows build and 65 registered tests passed; the generic survey and pack checks passed. Overall progress is unmeasured; a complete playable match remains unverified. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - First fixture startup

The provisional engine can construct the original first fixture without a RAM snapshot using private Y content and reach opening kickoff/control. Original lineup and stamina routines matched the captured roster; eight controlled original kickoff choices matched all five receivers through represented control, with presentation RNG normalized. The window exposes `--first-match`; only an off-screen render has been checked. A neutral native run reached a two-defender encounter, where general opponent choices remain unfinished. Real timing, other fixtures and a complete playable match remain unverified. Fresh Windows build and all 65 tests passed. Next compare generic opponents and multiple-defender encounters. Overall progress is unmeasured; suggested model GPT-6.1 Terra High.

## 2026-11-12 - Defended ordinary-pass flight

A selected flight defender is retained across ball cells, with a guarded single-defender result0 continuing to player7 and result3 handing control to defender16. The original CPU comparison uses explicitly injected flight-start state and acknowledged waits; ordinary and subtype128 interception samples matched represented possession. A constructed 4,096-seed menu survey reached control-ready throughout, which is not proof of live timing or a complete match. Multiple flight defenders and other results remain guarded. Fresh Windows build and all 65 registered tests passed. Next broaden original-compared branches and verify the window route. Overall progress is unmeasured; suggested model GPT-6.1 Terra High.

## 2026-11-12 - Ordinary pass action0

The bounded one-defender ordinary pass now also supports action0: a controlled result0 continues to player7, and six controlled result3 cases matched original represented defender17 possession. Twelve action0 boundaries matched through control entry. These are intervened CPU traces with acknowledged waits, not live presentation or timing parity. X adds original action0 option and comparison data; older formats remain readable. Other outcomes and special effects remain guarded. The fresh Windows build and all 65 registered tests passed. Overall progress is unmeasured and a complete match remains unfinished. Next expand original-compared outcomes and repeat the window route. Suggested model: GPT-6.1 Terra High.

## 2026-11-12 - Contested pass to control

One guarded ordinary pass against one defender now reaches either player7 reception/control or defender17 interception/control in controlled scenarios. Fourteen represented original/native boundaries matched for the reception path; six controlled interception cases matched through control-ready. The original CPU traces use intervened random values and defender selection, acknowledged waits and a documented cursor normalization. They do not establish live frame, random, audio or presentation parity. Player7's post-reception facing is restricted to the captured position; other defense choices, effects, results and intervening flight defenders remain unsupported. The development window showed the reception and next menu from a preconfirmed snapshot, but the final full menu-to-interception GUI repeat could not be visually checked because its capture was black. A headless post-fix menu run reached defender17 control-ready. W packs include direct comparison data while preserving old candidate-only U and extended V reading; experimental earlier U layouts remain incompatible. The fresh Windows build and 65 registered tests passed. Overall progress is unmeasured and a full playable match remains unfinished. Next verify the complete visible menu route, then collect a single consistent original startup capture covering roster, stamina, formation and first control. Suggested model: GPT-6.1 Terra High.

## 2026-11-12 - Pass pack version separation (partial plan execution)

The extended pass-defense pack now uses V; the loader accepts the last candidate-only U layout (field-ai-u4) without requiring special-option data. The new V preserves the earlier payload and includes the validated special-option tables. The format check failed before the change and passed afterward for U4 and V. Original/native final-choice survey on V matched 2,224 supported cases (408 type23), with 1,264 unsupported and 96 original traces skipped. The V table/malformed-pack check passed. The Windows build and 52 available test executables passed; the full registered CTest suite was not run. Earlier experimental U packs u/u2/u3 remain incompatible because their candidate payloads have older lengths; extended experimental U packs are rejected as trailing data and must be regenerated as V. The initial recovery note incorrectly treated the earliest U pack as representative of the last candidate-only layout. The old-U regression uses a private fixture. No new contact, live pass, or complete match was verified. Next validate old-U missing-special handling and malformed U/V regressions, then trace the live defender17 contact before implementing it. Overall progress unmeasured; suggested model GPT-6.1 Terra High.


## 2026-11-12 - Defender final-choice validation and compatibility finding

Regenerated a private U content pack including special-option rules. The T payload was preserved, new table bytes matched the original and malformed packs were rejected. A constructed original/native final defender survey matched 2,224 supported ordinary choices, including 408 type23 cases; 1,264 cases were guarded unsupported and 96 original traces were out of scope. The previous U pack without the appended special rules is rejected as truncated under the same U signature: this is a compatibility regression requiring a distinct format version or a safe backward-compatible reader. The provisional runtime reaches attacker preparation but its presentation handler explicitly rejects selected defenders; it does not yet perform initial defender contact or prove subsequent live possession. The previously captured player2 contact and possession replay remains separate evidence, with captured presentation/timing. No live match or complete match was performed in this increment. Private regenerated pack: ../Captain-Majid-analysis/field-ai-u-recovery-20261112.cmjpack. Next fix format compatibility with regression tests, compare and implement the initial defender contact and its continuation against the original, then repeat the live playtest; fresh startup and full match remain unfinished. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Pass defender profile range

Extended the provisional U pass-defense candidate mapping to original direct types 1 through 117, including type 23 used by the defender in the live-window scenario. The original selector wraps the type-minus-35 byte before looking up its profile row. Native and original candidate/category/row matched 3,360 constructed cases across seven direct types, alternate-type flags, positions and all eight relevant random values. The U tables preserve T, match original bytes and reject malformed packs. This remains candidate-only: the final defender choice and contact are not yet connected to the match runtime. Windows build and all 65 checks passed. Next compare original final action and special-move gating, then connect the supported contested-pass path and repeat the live test. G: remains unavailable; the 15:30 checkpoint is staged locally. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Contested pass defender candidate

Added an optional private U content pack and native opponent pass-defense candidate calculation. After an initial isolated survey used the wrong situation, a continuous constructed original trace established situation 0 for the reproduced human pass. The corrected original/native comparison matched 2,880 constructed candidate cases across six direct defender types, alternate-type flags, field positions and all eight relevant random values. The U payload preserves the T payload; its new tables matched original bytes and truncated, trailing and invalid-row packs were rejected. This is candidate selection only: special-move lookup, final defense, contact and the playable runtime path are not yet connected. Generic defender types and live random/presentation timing remain unsupported or unverified. Windows build and all 65 registered checks passed. Next compare the final defender action and connect the supported contested pass before repeating the Windows playtest. The 15:30 checkpoint remains staged locally because G: was unavailable. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Live contested pass and backup status

The live-window pass stop was reproduced with a temporary private diagnostic: the native state was ordinary_human_pass_confirmed with one selected defender (player 17), before pass preparation. This is a contested-pass gap, not a confirmed same-cell diagnosis. A constructed original CPU trace using the same home-control capture and an intervened single defender reached attack preparation with defender 17 choosing action 1/subtype 0. Isolated original decision surveys at the corresponding defender candidate routine show that the candidate depends on situation and random bytes, so the runtime must not assume one fixed defense. The trace omits live NMI/audio/PPU and does not yet establish general AI choice or contact outcomes. Next compare/export the defender decision table, implement guarded selection and outcomes, and repeat the live playtest. The 15:30 Drive snapshot could not be copied because Windows no longer exposes G:. A locally staged snapshot at ../Captain-Majid-analysis/pending-drive-checkpoints/snapshot-2026-11-12_153053 contains 650 hash-verified source files and a Git history bundle; it is not a Google Drive backup and did not trigger sync. Overall progress is unmeasured; a complete playable match remains unfinished. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Windows playtest and short key taps

A live Windows development-window playtest started from a private home-control snapshot. Space unpaused, X opened the action menu, Left selected pass, Z opened targeting, and switching focus away paused the window. A very short Right tap initially failed to move the target: the key was released before the 50 ms poll, so the held state was lost. The client now presents a queued press as held for one poll even if already released; the focused regression failed before the fix and passes after it. A second live run showed the same short Right tap moving the target. Confirming that nearby target then stopped at an unsupported session phase; the snapshot was a development capture and this was not a complete match. Windows build and all 65 registered checks passed. Next reproduce and trace the exact pass blocker, then continue fresh startup and end-of-period work. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Keeper catch returns to teammate control

The provisional runtime follows the automatic home goalkeeper outlet through uncontested flight, teammate reception and player-control setup. Across 72 related constructed catches with keeper Y values 112, 124 and 140, native and original matched the receiver, represented session fields and ball fractions at reception/control-ready; the same test compared 576 flight-cell callbacks and saves/reloads at every native boundary. Facing and selected-defender presentation fields were normalized in the session comparison. A defender selected during flight remains unsupported and stops atomically. Keeper Y must still be explicitly supplied at a supported opponent-shot entry; ordinary match snapshots do not establish it. Cooperative waits were acknowledged, not live presentation, NMI/audio or verified random timing. The Windows build and all 65 registered checks passed. Next establish keeper-position provenance during normal play and unblock fresh match startup, end-of-period flow and an actual complete Windows match playtest. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Uncontested goalkeeper outlet flight

The provisional runtime follows the automatic home goalkeeper outlet through all observed flight cells and stops at arrival. The original/native comparison matched 576 defender callbacks and flight coordinates across 72 related constructed catches (keeper Y 112, 124 and 140), with native save/reload at each boundary; all observed passes had no selected defenders. If a scan selects a defender, the runtime stops atomically instead of assuming an interception outcome. The original also reached teammate possession in these scenarios, but native reception is not yet implemented. Cooperative waits were acknowledged; live presentation, NMI/audio and random scheduling remain unverified. The Windows build and all 65 registered tests passed. Next compare reception and resumed player control, then continue toward fresh startup and a complete Windows playtest. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - First goalkeeper outlet flight cell

The provisional runtime advances the automatic home keeper outlet from flight setup to its first ball-cell boundary, retaining the calculated trajectory across save/reload. All 72 constructed catch paths with keeper Y values 112, 124 and 140 matched the original's first cell and ball coordinates; missing ball fractions stop atomically. Original-only continuation found no flight defenders in these related cases. The runtime stops before the next defender callback, which still requires comparison. Cooperative waits were acknowledged and live presentation, NMI/audio and random scheduling remain unverified. Windows build and all 65 registered tests passed. Next compare defender callbacks, remaining flight and receipt, then work toward match startup and a complete Windows playtest. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Automatic keeper outlet flight setup

The provisional runtime now initializes the original automatic goalkeeper outlet flight from explicit ball fractions and private movement/velocity content, including clearing the selected-defender count. It stops before ball movement. The constructed original/native sweep matched setup in 72 catches with keeper Y values 112, 124 and 140 and saved/reloaded native states at the new boundary. Original-only continuation found no flight defenders in these 72 related cases; it does not establish general uncontested passes. The earlier full sweep included 48 punches and 384 goals. Cooperative waits were acknowledged; live presentation, NMI/audio and random scheduling remain unverified. The Windows build and all 65 registered tests passed. Next compare the movement and reception against uninterrupted original execution, then continue toward normal match startup and a complete Windows playtest. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


## 2026-11-12 - Automatic keeper outlet target

The provisional runtime now calculates the automatic home goalkeeper outlet receiver's destination cell and original distance, with counter 26 and saved flight flag 1. It stops atomically before flight. Original/native comparisons matched 72 constructed catch paths with keeper Y values 112, 124 and 140; the same sweep covered 48 punches and 384 goals. Native snapshots were saved and reloaded at the tested boundaries. The earlier exhaustive choice test covered all 256 random-byte values. Cooperative waits were acknowledged; live NMI, audio, presentation and random scheduling were not verified. The Windows build and all 65 registered tests passed. Next compare flight and reception against uninterrupted original execution, then establish normal-match keeper position provenance and fresh match startup. A complete playable match remains unverified; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.


**Latest - 2026-11-12 keeper outlet:** A supported home keeper catch now selects and prepares the original automatic outlet, then stops before flight. All 256 receiver-choice random bytes and 72 catch preparation cases were original-compared; Windows build/all 65 checks passed and save v16 preserves the selection. Flight, normal-match position provenance and a complete match remain unfinished; overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 caught-keeper correction:** The original automatically passes to a teammate after a catch; 72 uninterrupted constructed traces reached player 6 or 7 control. Earlier keeper-menu work below used isolated states and did not demonstrate the actual catch continuation. The runtime stops safely at the catch while the outlet is implemented. Complete match remains unfinished and progress is unmeasured. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 goalkeeper pass cursor:** A caught home keeper with known position can move the pass target and scan destination candidates. Original checks covered 2,048 keeper scans and five cursor inputs in 72 related caught paths; Windows build/all 65 checks passed. Confirmation, distribution, normal-match keeper-position provenance and a complete match remain unfinished. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 keeper pass target:** With explicitly known keeper Y from a supported original keeper-entry snapshot, the provisional runtime reaches the caught keeper's ordinary pass-target initialization. Original comparisons varied Y across three values and matched 72 catch paths plus 48 punches and 384 goals; match save v15 preserves the optional metadata and Windows build/all 65 checks passed. Target input, fresh startup and a complete match remain unfinished. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 caught keeper pass choice:** A caught home keeper can open the action menu and select/confirm ordinary pass through an original-compared boundary. Seventy-two related catches and the broader 504-case sweep matched; Windows build/all 65 checks passed. Targeting still needs keeper-position provenance, and a complete match remains unfinished. Overall progress is unmeasured. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 caught goalkeeper menu handoff:** Supported catches now reach an original-compared action-menu handoff; 72 caught cases, 48 punch continuations and 384 goals matched their represented boundaries. Windows build/all 65 checks passed. Keeper menu choices and a complete match remain unfinished. Overall progress is unmeasured. Next compare caught-keeper menu choices. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 caught goalkeeper control:** The provisional runtime advances a home keeper catch to original-compared control setup; later keeper input is unsupported. Seventy-two catches and 48 punch continuations were compared; Windows build/all 65 checks passed. Fresh startup and a complete match remain unfinished; overall progress is unmeasured. Next trace keeper controls. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 home keeper saves:** Successful home keeper catches and punches reach their original-compared save handoffs in provisional mode. Original comparisons covered 72 catches and 48 punches; Windows build/all 65 registered checks passed. Possession/recovery after those handoffs and a complete match remain unfinished. Overall progress is unmeasured. Next trace those continuations. Suggested model: GPT-6.1 Terra High.

**Latest - 2026-11-12 home goalkeeper:** The provisional runtime accepts ordinary home goalkeeper catch/punch input and follows supported opponent goals through home kickoff to control. Controlled original checks matched 504 constructed selections, including 384 goal-to-control paths; T private content adds menu data without changing S. Windows build/all 65 registered checks passed. Goalkeeper saves, fresh startup, live presentation and a complete playable match remain unfinished; progress is unmeasured. Next compare and connect home goalkeeper saves. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-12 opponent shot defenders:** The provisional runtime handles one or two ordinary nonterminal field-defender attempts on an opponent shot, then reaches home-keeper entry. Original comparisons matched 144 nonterminal outcomes and verified atomic rejection of 144 terminal outcomes; intermediate presentation fields were excluded. Fifty-six native post-kickoff integrations reached the currently unsupported home goalkeeper prompt. Windows build/all 65 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed. Fresh startup, terminal blocks/redirects, goalkeeper interaction and a complete match remain unfinished. Overall progress is unmeasured; next implement the originally compared goalkeeper prompt. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-12 opponent ordinary shot:** Supported provisional opponent shots reach numeric arrival and unopposed home-keeper entry with the optional private S content pack. Controlled original comparisons covered 108 shots, 1,476 flight/keeper boundaries and 108 skip confirmations; 24 original fallback-to-control cases preserved metadata. Fifty-six native shot-to-goal-to-kickoff continuations reached an opponent shot and stopped at field-defender contact; the post-kickoff segment is native integration, not uninterrupted original parity. Windows build/all 65 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed. Fresh startup, shot-flight defense, human goalkeeper interaction and a complete match remain unfinished. Overall progress is unmeasured; next trace shot-flight defender contact. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent unopposed pass:** Supported provisional candidate-2 passes now reach receiver control. Seventy-two constructed original passes matched their represented stages, numeric flight and final fractions; 72 defended cases were excluded and intermediate presentation-facing was not compared. Fifty-six existing native shot-to-kickoff runs then continued through a fallback and pass to receiver control; that continuation is native integration, not uninterrupted original parity. Windows build/all 65 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed. Fresh startup, contested/special actions, period lifecycle, live presentation and a complete match remain unfinished. Overall progress is unmeasured; next identify the receiver's next blocker. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent cell decision:** Supported provisional opponent action-2 cell-change choices now continue to the control clock. Original comparisons matched 460 supported decisions and rejected 1,076 unsupported cases; 28 control-to-AI polls matched. Optional private R content supplies the required option gates, and Q remains readable. Fifty-six native shot-to-kickoff cases continued through one fallback before stopping at a second candidate-2 decision. Windows build/all 65 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed. Fresh startup, unopposed opponent passes, live UI verification and a complete match remain unfinished. Overall progress is unmeasured; next connect the candidate-2 pass. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 fractions through kickoff:** The provisional runtime carries computed shot fractions through supported goals and opposing kickoff, repairing stale fraction metadata from saved trajectories. Fifty-six original shot-to-kickoff cases and 64 constructed kickoff sequences matched, including varied fractions and save/load. Windows build/all 65 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed. Live UI interaction, opponent cell decisions, fresh startup and a complete match remain unfinished. Overall progress is unmeasured; next investigate opponent decisions after kickoff. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 move before action:** Known ball fractions now survive supported control movement and pass targeting; unopposed passes consume pending field movement before handoff. Original checks covered 1,960 control boundaries, 192 target openings and 112 native/original handoffs; 200 native control cycles matched original fractions/movement. Four constructed native moved passes returned to control and four moved shots reached flight, with explicit timer/stamina interventions. Windows build/all 65 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed. Live UI interaction remains unverified because the helper could not connect; fresh startup and a complete match remain unfinished. Overall progress is unmeasured; next investigate ball fractions through goal/kickoff. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 provisional Windows window:** A Windows development view now renders runtime state and accepts keyboard input from a private control-ready capture. It is explicitly provisional and stops on unsupported routes. Off-screen control/menu renders were inspected, the process reported responding, and 56 original-compared shot-to-kickoff sequences passed through its input adapter. The Windows computer-use helper was unavailable, so live interaction remains unverified. Windows build/all 65 checks, selected synthetic acceptance and Windows/Linux warnings-as-errors syntax passed. Fresh startup, M1/M2 acceptance and a complete match remain unfinished. Overall progress is unmeasured; next extend possession and verify the real window when possible. Suggested model: GPT-6.1 Terra High; see PLAYABLE_DEMO, CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 retained action:** The provisional runtime derives the action from goalkeeper AI and retains it across supported goal/kickoff, control and empty-pass home-winner paths. Controlled original observations covered 532 control boundaries and 140 empty-pass paths; 168 native original-compared arrival/control cases passed. Unverified paths clear the value. Fresh initialization, complete possession, graphical play and a full match remain unfinished. Windows build/all 64 checks, selected synthetic acceptance and Linux warnings-as-errors syntax passed; earlier Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next improve practical interaction and resolve startup/possession blockers. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 goal to kickoff:** Supported provisional human goals now continue through opposing kickoff to control. Sixty-four constructed kickoff sequences and 56 uninterrupted confirmed-shot-to-opponent-control sequences matched bounded original CPU observations using explicit development metadata. Optional private CMJSHOTQ supplies formation and receiver data. Fresh startup, normal metadata provenance, further action/outcome routes, graphical play and complete match remain unfinished. Windows build/all 64 registered checks and Linux warnings-as-errors syntax passed; earlier Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next continue the opponent possession and track the retained action. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 keeper save recovery:** Supported rebound and punch results now reach calculated recovery and then player control or keeper-area setup. Sixty-nine constructed original cases matched: 54 keeper-area and 15 control-ready continuations; nine keeper catches were excluded. Keeper-area decisions, catches, kickoff, graphical play and a complete match remain unfinished. Windows build/all 64 registered checks and Linux warnings-as-errors syntax passed; earlier full Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next connect kickoff and remaining recovery routes. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 goalkeeper AI and scoring:** Supported provisional human shots now compute an opposing goalkeeper choice and can score or reach a save handoff. Fifty-six constructed uninterrupted confirmed-shot-to-restart sequences matched the original; additional controlled comparisons covered 288 keeper decisions, 210 goals/restart handoffs and 78 saves across four explicitly selected teams. Optional private CMJSHOTP supplies keeper AI tables. Snapshot metadata is still required; kickoff, normal provenance tracking, graphical play and a complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier full Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next connect kickoff and keeper recovery. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 shot to keeper entry:** With explicitly known development-state metadata, provisional unopposed human shots reach normal goalkeeper presentation; 56 constructed original cases matched setup and 1,624 selected flight/keeper boundaries. A separate 56-case defender survey matched 1,512 flight boundaries; defended outcomes remain unsupported. Save version14 preserves the optional metadata, while old saves load it as unknown. Normal provenance tracking, keeper AI/results, graphical play and complete match remain unfinished. Windows build/all 64 registered checks and Linux warnings-as-errors syntax passed; earlier Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next trace original keeper choice and outcomes. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 human shot dispatch:** Provisional unopposed human shots now reach the attack presentation after preparation, clock and field movement, with 24 constructed original CPU cases matching all represented session bytes at those boundaries. The next continuation stops because the original's retained defensive-action byte is unknown; flight, keeper, scoring, graphical play and a complete match remain unfinished. Windows build/all 64 registered checks and Linux warnings-as-errors syntax passed; earlier full Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next trace and retain the missing byte. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 same-cell empty pass:** Provisional same-cell empty passes reach recovery; original comparisons matched 12 home winners, 12 timeouts and four opponent winners, with eight opponent-survey cases excluded. Synthetic possession acceptance passes its selected cases but is not evidence of autonomous play or a complete match. Human shooting, graphical play and match lifecycle remain unfinished. Windows build/all 64 registered checks and Linux warnings-as-errors syntax passed; earlier full Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next integrate human shots. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 empty-pass timeout:** Provisional empty-target races now reach winner control or timeout recovery through five rounds; 24 constructed original timeout recoveries and 36 of 48 longer winner-survey contests matched, with 12 other paths excluded. The synthetic acceptance still reports same-cell passes incomplete. Graphical play and a complete match remain unfinished. Windows build/all 64 registered checks and Linux warnings-as-errors syntax passed; earlier isolated full Linux Make attempts hit unrelated GCC/linker failures. Overall progress is unmeasured; next compare same-cell passes. Suggested model: GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opposing empty-pass winner:** Provisional human empty-target races can now award possession to either side; 12 constructed original opposing-winner handoffs matched. Timeout recovery, longer contests, graphical play and a complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier isolated Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next trace timeout recovery. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 empty-target pass race:** Provisional human passes to empty cells can reach a home winner's control after up to three race rounds; 12 constructed original handoffs/races plus a previously verified startup race matched. Opposing winners, timeouts, same-cell flight, graphical input and a complete match remain unfinished. Optional CMJSHOTO adds private race speeds. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier isolated Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next trace opposing winners and timeouts. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 special automatic defender roll:** Provisional passes now handle the original special-strength automatic roll; 48 constructed original cases plus four later-defender cases matched. A confirmed empty pass target remains blocked, and a graphical client and complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier isolated Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next connect empty-target flight and contest. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 later flight defenders:** Provisional passes now retain processed defender history and support later-defender interceptions/deflections; ten constructed original CPU cases matched across both sides. Runtime checkpoints use version 13. Special defender rolls, graphical input and a complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier isolated Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next investigate special outcomes. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 human-pass defender outcomes:** Provisional human passes now handle supported ordinary non-stopping, interception and deflection outcomes; 27 constructed original CPU cases matched across all four result classes. The synthetic possession check still fails on later-defender interception. Special moves, a graphical client and a complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; prior isolated Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next handle later defenders. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent pass deflection:** A supported first defender's result-2 deflection now proceeds through loose-ball recovery to control; five constructed original CPU cases matched the bounded handoff. Human-pass defended flight, later-defender interceptions, a graphical client and a complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier isolated full Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next tackle human-pass encounters and later defenders. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent pass interception:** A supported first home defender can intercept an opponent ordinary pass and return the provisional runtime to home control; nine constructed original cases matched through possession and field movement. Loose-ball deflection, later-defender interceptions, a graphical client and a complete match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed; earlier isolated Linux Make attempts hit GCC/linker failures. Overall progress is unmeasured; next trace loose-ball recovery. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent pass defender continuation:** Provisional opponent passes can survive supported original-compared flight defenders and reach receiver control. Twenty-six constructed non-stopping original cases plus one two-contact case matched through clock cleanup; interception/deflection, human-side flight encounters, graphical input and a complete match remain unfinished. Windows build/all 64 checks passed; Linux syntax passed, but three isolated default Make attempts hit GCC/linker failures in unrelated files. Overall progress is unmeasured; next trace interception outcomes. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 contested pass flight:** Provisional passes now accumulate opposing defenders through flight for both sides and stop explicitly at contested arrival. Ninety-nine constructed original CPU callbacks matched the accumulation kernel; encounter resolution and a complete playable match remain unfinished. Windows build/all 64 checks and Linux warnings-as-errors syntax passed. Overall progress is unmeasured; next trace defender resolution. Suggested model GPT-6.1 Terra High; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 multi-teammate chooser:** The provisional runtime can select among two to four teammates in an ordinary pass target; 162 controlled, constructed original CPU polls matched represented chooser behavior. The synthetic possession check now reaches its contested-flight blocker; presentation, graphical input and a complete match remain unfinished. Windows build and all 64 registered checks passed; Linux syntax passed with warnings as errors. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG. Next investigate defender contact. Suggested model GPT-6.1 Terra High.

**Latest - 2026-11-11 target cancellation:** Ordinary pass targeting can now be canceled back to the action menu in the provisional runtime;96 controlled original CPU cases matched represented state. The synthetic possession check still fails on the multi-teammate chooser, and contested flight, other AI paths, a graphical client and a complete match remain unfinished. Windows build/all64 checks passed; Linux syntax passed with warnings as errors. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent ordinary pass:** The opt-in runtime can now select an original-compared zero-special-option opponent pass and return control to its recipient after uncontested flight. Twenty-four constructed original cases match the bounded path with supplied starting fractions; contested flight, special options and actual live timing remain unimplemented. A manual synthetic check demonstrates two human passes and one opponent pass but still fails target cancellation; a graphical or complete match remains unsupported. Windows build and64 checks passed, as did an isolated Linux `make -j2 check` and Linux syntax with warnings as errors. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent possession continuation:** The provisional runtime can return from the supported opponent skip-defense/fallback action to opponent control; 44 constructed original CPU cases matched bounded preparation, clock, movement and control setup. Other AI choices, opponent passes, period transitions, live presentation, startup and a graphical match remain unfinished. Windows build/all64 checks passed; Linux source syntax passed. Complete playable match unverified and overall progress unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent field AI:** The opt-in provisional runtime computes an original-compared candidate2 fallback after skip defenses and stops at opponent action execution. Field candidate and fallback behavior has controlled original comparisons; other candidates, passes needing special options, generic team profiles and action execution remain unsupported. Optional private CMJSHOTL content adds field AI data; older content and checkpoints remain readable. Windows build and64 checks passed, plus Linux syntax checks. An interactive or complete match remains unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 opponent-contact menu:** Provisional runtime now accepts and saves defensive menu input and the original-observed skip choice, then stops at opponent attack selection/resolution. Controlled original CPU cases matched 264 menu polls and 144 registration cases, including constructed defender-count changes; live timing and full presentation remain unverified. Other defensive choices, opponent attack resolution, interactive client and a complete match remain unfinished. Windows build and 64 checks passed; Linux syntax checked with warnings as errors. Overall progress unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - 2026-11-11 runtime checkpoints:** Versioned development save/resume now preserves represented session, runtime random state, input sequence and pass flight, and checks content identity and corruption. Synthetic continued-flight and private CLI split-run tests passed, as did the Windows build and 64 registered checks; Linux syntax checked with warnings as errors. The CLI only advances neutral ticks, the saved session is not a complete original game state, and opponent defensive decisions/AI, a graphical client and a complete match remain unfinished. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest runtime checkpoint (2026-11-11):** Two synthetic human-side possession cycles complete in the opt-in provisional mode. Eight constructed original CPU cases match bounded flight/reception, but timing/field movement differ and opponent defense/AI remain unsupported. Full match unverified; progress unmeasured.

**Latest runtime checkpoint (2026-11-11):** Opt-in provisional human passing reaches unopposed teammate target calculation. Eight controlled constructed original cases match target/distance; flight and opponent AI remain unsupported, full match unverified and progress unmeasured.

**Latest runtime checkpoint (2026-11-11):** Opt-in provisional human passing reaches an explicitly acknowledged unopposed handoff; subsequent dispatch/flight and opponent AI remain unsupported. Empty-target handoff matches 24 prior original-compared cases. Windows 64 checks passed; full match unsupported, progress unmeasured.

**Latest runtime checkpoint (2026-11-11):** Opt-in provisional human passing reaches general unopposed preparation for two synthetic cases; dispatch/flight and opponent AI remain unsupported. Preparation matches 24 previously original-compared empty-target cases; full match unsupported and progress unmeasured.

**Latest runtime checkpoint (2026-11-11):** Opt-in provisional human menu and pass targeting reach recipient confirmation in synthetic cases. Unopposed pass preparation, opponent AI and full match remain unsupported; Windows 64 checks passed and progress unmeasured.

**Latest runtime checkpoint (2026-11-11):** With explicit user approval, an opt-in labeled provisional timing/random mode advances control polls without supplied trace samples. Random values differ from the original; action routing and complete match remain unsupported. Overall progress unmeasured.

**Latest runtime checkpoint (2026-11-11):** The reusable runtime owns a partial player-memory projection and has an explicit three-case possession acceptance executable; all cases currently stop at missing timing/random scheduling. Windows 64 registered checks and Linux Make check passed. This is not a playable match; overall progress is unmeasured.

**Latest match checkpoint (2026-11-11):** Eleven neutral player21 control polls match the original through the next clock entry. Later clock/field play and a full match remain unsupported; all 62 Windows checks passed, progress unmeasured.

**Latest match checkpoint (2026-11-11):** Player21 control entry matches the original after four supplied NMI/travel pairs and a ball-mode sample. Later control decisions and a full match remain unsupported; all 62 Windows checks passed, progress unmeasured.

**Latest match checkpoint (2026-11-11):** The captured opponent20 pass now reaches player21 field-control setup matching the original, including defender selection. Subsequent decisions and a full match remain unsupported; all 62 Windows checks passed, progress unmeasured.

**Latest match checkpoint (2026-11-11):** Supplied facing, motion and timing samples match opponent21's reception presentation through random index91. Remaining presentation/control and full match unsupported; all 62 Windows checks passed, progress unmeasured.

**Latest match checkpoint (2026-11-11):** 142 supplied reception NMI/travel pairs match the original following opponent21's receipt. The following facing/motion change and control handoff remain unmatched; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** 14 supplied reception NMI/travel pairs match the original following opponent21's receipt. Later presentation/control and full match remain unsupported; all 62 Windows checks passed and progress is unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's pass reception by player21 matches the captured original. Subsequent control remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20 pass defender clock, power reduction and defender cleanup match the captured original. Player21 reception remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** 219 supplied defender presentation NMI/travel pairs match the original state and random index. Actual presentation, contact completion and full match remain unsupported; all 62 Windows checks passed and progress is unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20 pass defender2 preparation, comparison result1 and variant restoration match the captured original with supplied timing and comparison data. The following wait and pass outcome remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's pass matches destination arrival before and after snapping, with defender2 selected. Defender interaction remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's pass matches three cell crossings and selects home defender2. Destination arrival and defender handling remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's pass trajectory setup matches the original using supplied fractions and shared velocity kernels. Flight crossings remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's pass target and distance match the original using shared kernels and a supplied private table. Flight remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's pass field movement matches through original C612 using captured timing and presentation samples. Target/flight remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's captured pass presentation matches through the original field handoff using supplied events. Field update and flight remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's explicitly captured pass to player21 matches original preparation using the shared attack kernel. Pass presentation and flight remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's cell refresh and explicitly captured pass to player21 match the original. Pass preparation and autonomous AI remain unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Ten more opponent20 polls match; the original's next action1 pass/recipient21 decision is not yet native-matched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's fourth action2 field round matches 22 original updates with shared clock/random ordering. Further play remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's fourth cell refresh, explicitly supplied action2 and control clock match the original. The next field round and autonomous AI remain unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Ten more opponent20 polls match, including a defender switch with four captured waits. The next cell decision remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's next action2 field round matches 22 player updates with the original shared clock/random event. Further control remains unmatched; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's third cell refresh, explicitly supplied action2 and control clock match the original. The next field round and autonomous choice remain unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Ten further opponent20 polls match after the field round with interleaved waits. The next cell decision remains unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's action2 field round matches all 22 updates and four captured waits during a defender switch. Subsequent play and autonomous timing remain unsupported; all 62 Windows checks passed, full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's explicitly captured action2 now matches through its control clock. The next field round includes four extra wait frames that remain unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's next cell refresh and explicitly captured action2 match the original. The later clock/field continuation and autonomous choice remain unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-11):** Ten further opponent20 polls match after the first field cycle. The following ball-cell change and AI decision remain unmatched; all 62 Windows checks passed. A complete match remains unsupported and progress is unmeasured.

**Latest match checkpoint (2026-11-11):** Opponent20's first recovered-possession control cycle matches the original through 11 polls, the match clock and one 22-player field round using supplied events. Further cycles and a complete match remain unsupported; all 62 Windows checks passed and progress is unmeasured.

**Latest match checkpoint (2026-11-10):** Opponent20's captured post-recovery setup matches through the original control-ready boundary. Subsequent opponent control and a complete match remain unmatched; all 62 Windows checks passed and progress is unmeasured.

**Latest match checkpoint (2026-11-10):** Opponent20's captured recovery presentation and native control setup match the original, selecting defender2. Post-setup presentation and opponent decisions remain unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Opponent20's captured recovery presentation matches through control entry, including 53 supplied NMI/travel pairs. Opponent control setup remains unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** After the same-cell timeout, captured presentation, 22-player movement and opponent20's recovery match the original. Opponent control remains unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player2's same-cell pass now matches the first race round, captured random event and second-round timeout in their original order, with saved snapshots. Timeout presentation and opponent recovery remain unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The existing numeric race reproduces player2's same-cell pass timeout, candidates and all 20 player motions. The original random event and saved timeout continuation are not yet connected. No engine behavior changed; all 62 Windows checks last passed at the preceding engine checkpoint. Full match unsupported; progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player2's empty pass matches contact, clock, observed movement and calculated flight target. The original advances its defender loop cursor while the native contact retains the last index; the verifier checks this difference. The next pass outcome remains unmatched; previous engine checkpoint passed all 62 Windows checks. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player2's empty-target pass matches defender21 selection and nonterminal result0. Contact and flight remain unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player2's pass matches target initialization, 37 captured polls and empty-target confirmation while preserving original cursor/result residue. Defender continuation remains unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player2's encounter matches 115 captured polls through pass confirmation. Pass targeting is next; all 62 Windows checks passed. Complete match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player2 resumes after the stopped one-two and matches five captured control/clock/field cycles to an encounter with defender21. All 62 Windows checks passed; complete match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** After the stopped one-two, 22-player movement and player2 recovery match the captured original. Resumed control is unmatched; all 62 Windows checks passed. Full match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** The stopped one-two matches loose-ball jitter at (104,164); recovery remains unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches through terminal contact at clock135. Loose-ball recovery remains unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches all three captured defender comparisons, ending in a terminal result2. Its contact and recovery remain unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches the second defender's contact and power reduction to7. The third defender remains unmatched; all 62 Windows checks passed. Full match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches the second defender's result1; later continuation remains unmatched. All 62 Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches its first defender and contact clock, including experience. Defender19 remains unmatched; all 62 Windows checks passed. Full match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches its first defender's nonterminal result using explicitly supplied original direct-table content. Later defenders remain unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's one-two matches captured defender choices and attacker preparation, with stamina250 and power8. The defenders' results remain unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3's three-defender menu matches 174 captured polls through one-two selection. The action outcome remains unmatched; all 62 Windows checks passed. A complete match remains unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** Recovered player3 matches five captured control, clock and 22-player cycles to an encounter with defenders16/19/20. Events remain supplied; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Player3 resumes control after a blocked shot and matches 11 captured input polls through the next clock boundary. Timing/random events are supplied; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** After the blocked player7 shot, 22-player movement and player3 loose-ball recovery match the captured original with supplied timing/random events. Resumed control remains unmatched; all 62 Windows checks passed. Full match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** The player7 blocked shot matches the loose ball at (120,140), with captured random/travel events. Recovery remains unmatched; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The player7 blocked shot matches through its terminal contact clock at 144, using captured presentation events. Loose-ball recovery is next; all 62 Windows checks passed. Full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The player7 shot matches a captured terminal defender result2 using explicit stage0/team3 data and supplied presentation events. The subsequent contact clock and loose ball remain unmatched; all 62 Windows checks passed. Complete match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** The player7 shot path matches the observed defender20 handoff and shot preparation, with stamina305 and power5. The defender result remains unmatched; all 62 Windows checks passed. A complete match remains unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The player7 encounter now matches 121 original menu polls through selecting and confirming a shot. Presentation and random/travel timing remain supplied; all 62 Windows checks passed. A complete match remains unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** Directed player7 movement matches through a new defender20 encounter at ball(120,124). A frame-driven stamina write is supplied at its observed original order using a guarded sample; live stamina timing remains unimplemented. All 62 Windows checks passed; complete match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** After player7 recovery, a captured right-directed control path matches the original through two complete clock/field rounds and reaches the following clock boundary at ball (120,124). The next frame-driven stamina change is unverified; timing and presentation remain supplied. Full match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** After the third-return encounter, player7 recovers the loose ball and the captured path matches through control setup, 11 neutral polls, a clock tick and a 22-player round. Timing/presentation remain supplied; all 62 Windows registered checks passed. Complete match unsupported and overall progress unmeasured.

**Latest match checkpoint (2026-11-10):** The third-return loose ball and the following 22-player movement match the original through E0DE using supplied events. The next owner selection is unmatched; all 62 Windows registered checks passed. Full match unsupported, overall progress unmeasured.

**Latest match checkpoint (2026-11-10):** The third-return result2 contact now matches original clock, status and experience through the pre-C606 wait using recorded presentation events. Loose-ball continuation remains unmatched; all 62 Windows registered checks passed. Complete match unsupported, overall progress unmeasured.

**Latest match checkpoint (2026-11-10):** Third-return defender comparison and subsequent result2 classification now match original at separate boundaries. Subsequent contact remains unmatched; timing/presentation are supplied. All 62 registered Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The third-return defender comparison matches original 8132: stamina400-to330 and comparison score64. Native result classification and later contact remain uncommitted; timing and presentation are supplied. All 62 registered Windows checks passed; full match unsupported, progress unmeasured.

**Latest match checkpoint (2026-11-10):** After the timed defender menu, the captured action2 choice and shared attacker preparation match original to the second 8107 boundary with power4. The following defender comparison is original-only; timing/presentation remain supplied. All 62 registered Windows checks passed, full match unsupported, overall progress unmeasured.

**Latest match checkpoint (2026-11-10):** The third-return defender choice is registered and final confirmation matches original D568 after another 59 sampled menu polls. Later encounter action remains unmatched; timing and presentation are supplied. All 62 Windows registered checks passed; complete match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The recorded third-return defender menu now matches 220 timed polls through direction selection and A confirmation. A separate controlled check matches defender5 block registration; its continuous presentation wait remains unmatched. Inputs and presentation are supplied, all 62 registered Windows checks passed, full match unsupported, and overall progress unmeasured.

**Latest match checkpoint (2026-11-10):** A controlled original right-direction poll from the third-return defender prompt matches native action0, sprite12 and represented state. The continuous timed menu sequence and confirmation remain unmatched; timing/presentation are supplied. All 62 registered Windows checks passed; full match unsupported and progress unmeasured.

**Latest match checkpoint (2026-11-10):** The third return encounter now matches the recorded defender prompt initialization, including cursor and blink/flash state. The later defender selection remains original-only; input timing and presentation are supplied. All 62 Windows registered checks passed. Overall progress is unmeasured; a complete match remains unsupported.

**Latest match checkpoint (2026-11-10):** The third return encounter wait now matches through original C600 with 74 further recorded random/travel pairs. The subsequent encounter, autonomous AI/timing and a complete match remain unsupported. Overall progress is unmeasured.

**Latest match checkpoint (2026-11-10):** The third return encounter now matches through the sampled pre-presentation wait to original 85BF, using 21 recorded random/travel pairs and motion/display samples. Later encounter continuation, autonomous AI/timing and a complete playable match remain unsupported. All 62 registered Windows checks passed; overall progress is unmeasured.

**Latest match checkpoint (2026-11-10):** Captured action2 choice, clock154 to153 and a 22-player field round now match original through E4BE encounter with supplied inputs and presentation samples. Encounter continuation, autonomous AI/timing and a complete playable match remain unsupported. Windows 62 registered checks passed; overall progress is unmeasured.

**Latest match checkpoint (2026-11-10):** Ten more post-return control polls at clock154 match the original with recorded samples. At the eleventh boundary, original action.id changes from 3 to 2 while native retains 3; that decision remains unmatched. Autonomous AI/timing and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest demo checkpoint (2026-11-10):** Windows SDL shot scene builds and headless bitmap capture now works with the locally installed mixed-runtime SDL SDK; exclusive output and 62 registered checks passed. A real window was observed earlier, but keyboard shooting/reset and a complete graphical match remain unverified. Overall progress is unmeasured.

**Latest - second post-return field round (2026-11-10):** One captured startup matches through action3's return, 22 further neutral polls, two clock ticks and two 22-player field rounds, with recorded inputs and presentation samples. Later play remains original-only. Autonomous timing/AI and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - post-return field round (2026-11-10):** One captured startup matches through action3's return, eleven polls, the next clock tick and a 22-player field round. Recorded inputs and presentation samples are supplied; later play remains original-only. Autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - eleven polls after return (2026-11-10):** One captured startup matches through action3's return and eleven neutral control polls to the next clock boundary, with supplied timing and ball-mode samples. The following clock and field round are original-only; autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - return to player control (2026-11-10):** One captured startup now matches through action3's return and shared player-control setup with player18 owning the ball. Subsequent polls remain original-only. Autonomous timing/AI and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - pre-control presentation (2026-11-10):** One captured startup matches the observed pre-control wait after player18 receives the return, using supplied random/travel, facing and motion. Control setup remains original-only; autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - reception field entry (2026-11-10):** One captured startup matches through player18's return reception and original $E0DF field entry using recorded timing and facing. Subsequent control setup is original-only; autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - action3 return received (2026-11-10):** One captured startup now matches through the return pass received by player18 after defender8's result0. Subsequent presentation and return to control remain original-only. Autonomous timing/AI and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - defender result0 cleanup (2026-11-10):** One captured startup matches through defender status, clock tick and selected-list cleanup after the action3 return. The later flight continuation remains original-only; autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - defender result wait (2026-11-10):** One captured startup matches through original $88AD after the defender result0 wait, using recorded timing and a facing sample. The subsequent defender status, clock and list cleanup are original-only. Autonomous timing/AI and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - defender8 comparison (2026-11-10):** One captured startup now matches through the action3 return defender's result0 comparison, using explicitly supplied timing and action-specific table content. Result presentation and continuation remain original-only; autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - return-flight center snap (2026-11-10):** One captured startup matches through original $E7CC, with the ball centered and defender8 selected. Defender resolution remains original-only; autonomous timing/AI and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - action3 return flight (2026-11-10):** One captured startup matches through both action3 flights and unsnapped entry to a defender8 encounter, using recorded timing and presentation samples. Defender resolution, autonomous timing/AI and a complete playable match remain unsupported. Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - action3 first flight (2026-11-10):** One captured startup matches through opposing action3's first flight and arrival at player14's cell. The return flight and defender encounter remain original-only. Autonomous timing/AI, live presentation and a complete playable match remain unsupported. Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - action3 flight handler (2026-11-10):** One captured startup matches through goal, opposing kickoff, action3 and 22 ordered field updates to the original flight-handler entry, using recorded timing and presentation samples. Numeric flight, autonomous timing/AI and a complete playable match remain unsupported. Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - opponent action3 dispatch (2026-11-10):** One captured startup matches through goal, opposing kickoff, supplied action3 preparation, presentation acknowledgement and dispatch at $C606. The later field movement and flight remain unconnected. Autonomous timing/AI and a complete playable match remain unsupported. Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - captured opponent action3 (2026-11-10):** One startup matches through the 1-0 goal, opposing kickoff and a supplied action3 choice/preparation. Later action presentation and routing are original-only; autonomous AI/timing and a complete playable match remain unsupported. Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - opposing decision after kickoff (2026-11-10):** A captured startup now matches through goal, opposing kickoff, 33 further neutral polls, two clocks and two field rounds to an opponent AI decision. Timing and presentation samples are supplied; subsequent action3 is original-only. Autonomous timing/AI and a complete playable match remain unsupported. Full Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - live post-goal control (2026-11-10):** One captured startup matches through opposing kickoff and eleven neutral control polls, using recorded timing and presentation samples. The next clock has a known presentation-bit mismatch and remains partial. Autonomous timing/AI and a complete playable match remain unsupported. Full Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - captured goal restart (2026-11-09):** One captured 1-0 goal now matches through opposing kickoff and receiver18 possession, with recorded timing and presentation samples. An independent original CPU continuation with acknowledged presentation matches native control setup. Live presentation, autonomous timing/AI and a complete playable match remain unsupported. Full Windows build and all62 registered checks passed; overall progress remains unmeasured.


**Latest - captured startup goal (2026-11-09):** The startup replay matches original score0-0 to1-0 and scorer8 experience +15, with 226 recorded random/travel pairs and a sampled presentation motion. Goal celebration, post-goal menu/restart, autonomous match and a complete playable match remain unsupported in this continuation. Full Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - captured keeper result (2026-11-09):** The startup replay now matches the original keeper result0 and subsequent presentation entry using supplied action0/subtype0/team3 and recorded timing. Outcome presentation, scoring/restart and a continuous playable match remain unsupported. Full Windows build and all62 registered checks passed; overall progress unmeasured.


**Latest - live goalkeeper comparison (2026-11-09):** At the captured live $856B boundary, native goalkeeper arithmetic matches original cost, base power, strength, score and classification. The session is not yet connected through the result write, goal or restart; a continuous playable match remains unsupported. Overall progress unmeasured.



**Latest research - selected keeper arithmetic (2026-11-09):** Sixteen controlled original/native keeper preparations and results match for the captured input varied over four actions and random pairs; another5,248 goalkeeper routine cases pass. The live keeper choice/result and score/restart remain unsupported in this continuation. Overall progress unmeasured.



**Latest - selected goalkeeper timing (2026-11-09):** One captured startup matches active goalkeeper11 and one recorded timing event. Goalkeeper preparation scratch, outcome, scoring and autonomous match remain unsupported in this continuation. All62 Windows tests passed; overall progress unmeasured.



**Latest - same-cell goalkeeper arrival (2026-11-09):** One captured startup matches shot approach and direct unstunned goalkeeper selection without invented numeric flight. The keeper decision, scoring and autonomous match remain unsupported in this continuation. All62 Windows tests passed; overall progress unmeasured.



**Latest - recovered volley handoff (2026-11-09):** One captured startup matches the two volley clock updates, 22 field movements and shot handoff with supplied timing and presentation samples. The same-cell goalkeeper entry and outcome remain unverified in this continuation; autonomous match play remains unsupported. All62 Windows tests passed; overall progress unmeasured.



**Latest - goal-area volley preparation (2026-11-09):** One captured startup now matches48 area-menu polls through an explicitly sampled volley subtype and profile-based attack preparation. Later clocks, goalkeeper outcome and goal remain original-only for this continuation. All62 Windows tests and both phase317 replay sets passed; overall progress unmeasured.


**Latest - recovered goal-area menu (2026-11-09):** One captured startup now matches through blocked-shot recovery, both opponent-area defender scans and the route1 menu. Keeper entry arithmetic matched12,320 controlled original cases, but a selected keeper and menu input remain unsupported. All62 Windows tests and both phase317 replay sets passed; overall progress unmeasured.


**Latest - blocked-shot recovered owner (2026-11-09):** One captured startup now matches jitter,22 ordered player updates and nearest-player selection through side0 player8. Later goal-area entry, autonomous timing/AI and a complete match remain unsupported. All62 Windows tests and both phase317 replay sets passed; overall progress unmeasured.


**Latest - blocked shot recovery entry (2026-11-09):** The directed startup matches the result2 handler through ball placement, clock and recovery entry using captured timing/facing. Jitter, subsequent field movement and owner choice are still original-only; autonomous AI/timing and a complete match remain unsupported. All62 Windows tests and phase317 replays passed; overall progress unmeasured.


**Latest - returned shot-flight defender (2026-11-09):** The directed startup now matches the first queued flight defender through result2 using shared profile/comparison arithmetic; an earlier guarded loose-shot defender set still matches12 original cases. Recovery/race, autonomous AI/timing and a complete match remain unsupported. All62 Windows tests and phase317 replays passed; overall progress unmeasured.


**Latest - returned shot flight arrival (2026-11-09):** One captured startup now matches numeric shot setup, six steps and selection callbacks, and arrival with two queued defenders, using explicit event/presentation samples. The interruption and recovery remain original-only; autonomous AI/timing and a complete match remain unsupported. All62 Windows tests and phase317 replays passed; overall progress unmeasured.


**Latest - returned shot flight components (2026-11-09):** Original/native direction and velocity, seven cell steps and six intermediate defender selections match in standalone comparisons. A continuous native shot-flight replay and the original result2 interruption remain unverified. All62 Windows tests passed at the prior integrated target checkpoint; overall progress is unmeasured.


**Latest - returned shot target (2026-11-09):** The supported shot now matches the original target through $DD08 using shared approach arithmetic. Original-only flight then finds two players and defender14 yields result2 before any verified keeper comparison. Native shot flight/interruption, live AI/presentation and a complete match remain unsupported. All62 Windows tests passed; overall progress is unmeasured.


**Latest - returned shot field movement (2026-11-09):** One live startup now matches the evidence-fed field-player movement from shot dispatch through $C618, reusing the pass movement kernel. Original-only flight later selects two players; shot flight, goalkeeper outcome, live AI/presentation and a complete match remain unverified. All62 Windows tests and phase317 replay sets passed; overall progress is unmeasured.


**Latest - returned encounter shot through dispatch (2026-11-09):** One captured startup matches 75 action-menu polls, ordinary shot preparation, a supplied single defender choice, nonterminal comparison and contact/dispatch clocks. An earlier independent home-shot defender set still matches24 cases. Other defender outcomes, the new shot's keeper/scoring path, autonomous AI/presentation and a complete match remain unsupported. All 62 Windows tests and both phase317 replays passed; overall progress is unmeasured.

**Latest - returned encounter action menu (2026-11-09):** The directed startup continuation matches through a second encounter and action menu with captured event and presentation inputs. Menu choice, defender AI, autonomous timing and a complete match remain unsupported. All 62 Windows tests and both phase317 replays passed; overall progress is unmeasured.

**Latest - directed return reaches an encounter (2026-11-09):** A captured rightward input after the startup free pass matches 45 polls and five clock/field rounds through a second encounter, with supplied event ordering. The native path stops at the new encounter. All 62 Windows tests and both phase317 replays passed; AI, autonomous presentation and a complete match remain unsupported. Overall progress is unmeasured.

**Latest - returned control through three rounds (2026-11-09):** One captured startup continues after the free pass through 33 neutral polls and three clock/field rounds with explicitly supplied original events. The second trace matches all 35 overlapping full RAM control snapshots. All 62 Windows tests and both phase317 replays passed. Directed input, later encounters, autonomous timing/AI and a complete match remain unsupported; overall progress is unmeasured.

**Latest - startup free pass to control-ready (2026-11-09):** One original startup sequence now matches from confirmed target through defenders, free-pass contest and control_ready using supplied original event timing, choices and content; 24 earlier teammate passes also match through control_ready. Other contest outcomes, autonomous AI/presentation and a complete match remain unsupported. All 62 Windows CTest checks and both phase317 replays passed; overall progress is unmeasured.

**Latest - ordinary teammate pass through resumed control (2026-11-09):** Twenty-four earlier original encounters match the bounded general path from confirmed target through defenders, flight, teammate reception and control_ready. Choices, timing, fractions and facing are supplied. The independent startup free pass matches through flight setup but its loose-ball contest remains unsupported. All 62 Windows tests and both phase317 replays passed; autonomous AI/presentation and a complete match remain unsupported. Overall progress is unmeasured.

**Latest - ordinary pass flight setup (2026-11-09):** Shared recipient/distance and trajectory setup match one startup free pass and 24 earlier teammate-pass cases with supplied fractions and original-derived content. A separate phase preserves older scenario guards. Flight continuation, AI, autonomous scheduling/presentation and a complete match remain unsupported. All 62 Windows tests and both phase317 replays passed; overall progress is unmeasured.

**Latest - event-fed pass field movement (2026-11-09):** One startup and 24 earlier original encounters match the field-movement handoff after the defender sequence. The startup uses 22 captured random/travel pairs in player order; frames are not generated. All 62 Windows CTest checks and both phase317 replays passed. Native autonomous scheduling/AI, flight from the new path and a complete match remain unsupported; overall progress is unmeasured.

**Latest - ordinary pass dispatch clock (2026-11-09):** The bounded final clock and keeper recovery match one startup and 24 earlier encounters after the explicitly supplied defender sequence. The startup's subsequent field movement interleaves with frame events and is not yet connected. All 62 Windows CTest tests and both phase317 replays passed. Complete match, AI and autonomous presentation/scheduling remain unsupported; overall progress is unmeasured.

**Latest - repeated ordinary-pass defender contacts (2026-11-09):** Two startup and three earlier-encounter defenders match original preparation, nonterminal comparison and contact clock, with supplied choices, table and captured event ordering. The earlier set contains 24 cases. A verifier register mistake was corrected against original RAM. Final dispatch, AI, other results, live presentation and a complete match remain unsupported. All 62 Windows CTest tests and both phase317 replays passed. Overall progress is unmeasured.

**Latest - first ordinary-pass defender (2026-11-09):** Shared numeric preparation and nonterminal comparison matched one captured startup and 24 earlier original cases, with explicitly supplied defender choices, presentation samples, ball variant and direct table content. Later contacts, autonomous AI/scheduling and a complete match remain unsupported. All 62 Windows CTest tests and both phase317 replays passed. Overall progress is unmeasured.

**Latest - general ordinary pass preparation (2026-11-09):** Explicitly supplied action1 defender choices and profile-based pass preparation match the captured startup and 24 earlier original cases. Defender AI and processing from the new phase remain unsupported. All 62 Windows CTest tests and both phase317 replays passed; a complete match remains unsupported and overall progress is unmeasured.

**Latest - ordinary pass confirmation (2026-11-09):** Free/opponent-only and single-teammate targets can be explicitly confirmed and saved; six original checkpoints matched in two contexts, and multiple-teammate chooser cases reject. The captured startup also matched 25 polls through a free-pass confirmation. All 62 Windows tests and both phase317 replays passed. General defender continuation and a complete match remain unsupported; overall progress is unmeasured.

**Latest - preserved pass candidates (2026-11-09):** The side-zero target scan matches 2,048 original CPU cases; version148 saves the last scanned prefix while old version146 targets remain readable with unknown candidates. 160 full cursor checkpoints, 55 captured target polls, all 62 Windows tests and both phase317 replays passed. Confirmation, chooser and a complete match remain unsupported; overall progress is unmeasured.

**Latest - general pass cursor (2026-11-09):** Cursor movement matches 122,880 original CPU cases and 160 full controlled checkpoints in two contexts. A captured startup replay matches 55 target polls and one move using recorded random/travel plus an explicit presentation motion sample. Confirmation, recipient selection, live timing and a complete match remain unsupported. All 62 Windows CTest tests and both phase317 replays passed; overall progress is unmeasured.

**Latest - saved ordinary target (2026-11-09):** The captured startup reaches an initialized, score-independent ordinary-pass target using 571 recorded NMI/travel pairs and an acknowledged pass-type selection. Sixteen full target checkpoints matched across two encounter contexts and eight positions. General target movement/confirmation, autonomous timing and a complete match remain unsupported. All 62 Windows CTest tests and both phase317 replays passed; overall progress is unmeasured.

**Latest - ordinary pass initialization (2026-11-09):** The captured startup continues through 95 matched menu polls to ordinary pass confirmation. A separate pure target initializer matches 32 constructed original CPU cases across two encounters, including stale ball coordinates and carrier fractions. The pass-type submenu and generic saved target phase remain unsupported. All 62 Windows CTest tests passed; a complete match remains unsupported and overall progress is unmeasured.

**Latest - captured encounter menu (2026-11-09):** One original startup continuously matches 68 native represented-state/random-index boundaries through encounter, acknowledged action-menu entry and a neutral menu wait, using supplied NMI/travel events. An original-only down/confirm probe opens the pass target, which is not yet connected to the native sequence. All 62 Windows CTest tests and both phase317 replays passed. Live scheduling, AI and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - captured control chain (2026-11-09):** One original-emulator startup continuously matches 55 polls, five explicitly ordered clock intervals and five field rounds to a two-defender encounter, across 65 represented-state and random-index boundaries. Timing and NMI inputs are captured, not generated; this trace is not yet connected to the separate phase317 possession replay. All 62 Windows CTest tests, 12 earlier clock-output regressions, and both phase317 replays passed. A complete playable match remains unsupported; overall progress is unmeasured.

**Latest - observed control poll (2026-11-09):** Fifty-five independently seeded original-emulator polls match the native composition of supplied NMI inputs, travel and control input; five independently seeded field rounds match through a two-defender encounter. Clock/stamina interleaving is still unconnected and no continuous playable match is claimed. All 62 Windows CTest tests and both phase317 possession replays passed. Overall progress is unmeasured.

**Latest - NMI-input field round (2026-11-09):** Four original-emulator direction traces from one startup match322 original-derived session bytes, canonical context and final random index across22 polls when original NMI memory samples, carry and task events are supplied. Native random arithmetic computes the results; it does not generate the samples or timing. All62 Windows CTest tests, the random original oracle and both possession replays passed. A complete playable match remains unsupported; overall progress is unmeasured.

**Latest - evidence-fed field round (2026-11-09):** Four directional original-emulator traces from one startup each match322 original-derived bytes and canonical session context across22 polls when captured random and travel events are supplied. The previous frozen batch differed in37 fields in one live round;48 earlier legacy rounds remain byte-identical. All62 Windows CTest tests and both existing possession replays passed. The native engine does not generate the intervening frames or audio; automatic scheduling and a playable match remain unsupported. Overall progress is unmeasured.

**Latest - profiled control travel (2026-11-09):** The bounded travel step can resolve selector32 speed from the supplied private player/team content. The full original loader/travel routine matched4,082 controlled cases;36 existing live direction polls produced byte-identical profiled and explicitly supplied-speed states. All60 Windows CTest tests and both possession replays passed. Frame scheduling, live random/audio/presentation and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - explicit control travel (2026-11-09):** A shared supplied-speed control-travel step matched132,608 controlled original CPU fixtures and52 original-emulator instruction boundaries. Native poll plus this step matched non-random represented fields across36 directional polls in one startup context. Speed sourcing and live frame/random/presentation scheduling remain separate; all60 Windows CTest tests and both existing possession replays passed. A complete playable match remains unsupported; overall progress is unmeasured.

**Latest - control and NMI random evidence (2026-11-09):** Original-emulator kickoff control setup matched320 of322 native represented bytes; the two random bytes changed during live presentation. With cooperative presentation and no NMI, all322 matched. In this one live interval,62 consecutive frame/NMI random steps matched the shared native arithmetic using captured RAM and carry inputs. General frame scheduling and evolving memory/audio state remain missing; no complete playable match is claimed. Overall progress is unmeasured.

**Latest - prepared kickoff validation (2026-11-09):** General kickoff phases now accept observed flag0/4 and unplaced ball coordinates before placement. Actual original-emulator captures matched322 represented bytes at each of receiver, ball and post-presentation handoff boundaries;144 earlier saved kickoff transitions and both existing phase317 replays still match. All59 Windows CTest tests passed. The presentation interval is captured, and a full native startup or playable match remains unsupported. Overall progress is unmeasured.

**Latest - instruction-traced kickoff (2026-11-09):** Original-emulator instruction boundaries corroborate native side and receiver selection for one startup, and record ball placement and later control handoff. The captured initial kickoff flag0 is rejected by the existing restart session guard, which expects4. Full native startup and a playable match remain unsupported; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - emulated kickoff formation comparison (2026-11-09):** The shared native placement kernel matched44 raw coordinate words in each of four captures of one original-emulator startup layout (two fresh runs and two resumes of the same prior state). A private-path comparator reports the first differing player coordinate. All59 registered Windows CTest tests passed. The finding covers this placement, not complete native initialization or a playable match; overall progress is unmeasured.

**Latest - emulated repeatability diagnostic (2026-11-09):** Fresh original-emulator runs can diverge even when recorded input histories match; a saved state consistently reproduced one outcome over1,000 restores. Root cause is unresolved and full frame determinism is not claimed. No engine behavior changed. Overall progress is unmeasured; native live initialization and a complete playable match remain unsupported.

**Latest - emulated stage/team context (2026-11-09):** Across284 sampled frames in four independent original-emulator startups, stage0, opponent team3 and pointer $BAF6 agree with the earlier isolated original mapping. This is bounded evidence for that startup, not native initialization or a full match; overall progress is unmeasured.

**Latest - emulated startup observation (2026-11-09):** An isolated original-ROM emulator process reached kickoff and a first field encounter from power-on. Four repeated captures exposed RAM/picture differences, whose cause remains unresolved. The live sample and prior constructed checkpoint are different boundaries; no native startup parity is claimed. Native live initialization and a complete playable match remain unsupported; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - shared recipient target (2026-11-09):** Original/native controlled execution matched67,792 target-cell resolver fixtures. Both existing phase317 replays and24 earlier no-recipient targets match using resolved cell and calculated distance. The recipient is supplied, not chosen by AI; all58 Windows CTest checks passed. Live initialization and a complete playable match remain unsupported; overall progress is unmeasured.

**Latest - shared pass-distance kernel (2026-11-09):** All3,686,400 bounded coordinate/cell combinations match the controlled original routine, and the two existing phase317 replays match with calculated distance. Recipient/AI choice remains captured and live gameplay unsupported. Windows build/all56 CTest tests passed; the local Linux environment has independently reproducible compiler/linker/Python instability, so a complete Linux check is not claimed. Overall progress is unmeasured.

**Latest - shared core original comparisons (2026-11-09):** Existing isolated routine harnesses passed broad controlled fixtures for attack strength/power, keeper and energy state, random byte stepping, shot/defender outcomes, field interruption, selection and recovery. These do not establish live gameplay. Phase317 replay remains constrained to observed routes; a complete playable match is unsupported and overall progress is unmeasured.

**Latest - shared defender original comparisons (2026-11-09):** Existing isolated routine harnesses matched16,064 defender-preparation cases,91,392 profile/preparation fixtures,550 comparison-selection fixtures and19,200 contact cases. These are constructed inputs, not live match coverage. The phase317 replay remains bounded to observed routes; live initialization and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - replay metadata audit (2026-11-09):** The existing phase317 replay now checks flight context and reception trajectories and compares retained contact values to original defender preparation. It still matches1,728 boundaries across the two existing encounters; all53 Windows CTest checks passed. Scenario limits and unverified playable match remain unchanged; overall progress is unmeasured.

**Latest - phase 317 end-to-end replay (2026-11-09):** A private-evidence replay matches1,728 boundaries across the existing24-case 2-5 and48-case 3-6 pass encounters through resumed control. Shared defender preparation also matches an earlier24-case encounter. All53 registered Windows CTest tests passed. Inputs, choices and allowed transitions remain scenario-specific; live initialization, presentation and a complete playable match remain unsupported. Overall progress is unmeasured.

**Latest - player7 goal 4-6 (2026-11-09):** The 3-6 four-defender shot matches48 constructed cases through dispatch, numerical flight and keeper entry. With explicitly supplied keeper choices0/1 and controlled team3, 96 comparisons and goal registrations match. Full Windows build and all45 tests passed. Authentic startup, live AI/timing and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - 3-6 player7 four-defender contact (2026-11-09):** The player5 pass handoff, numeric flight, reception and ten further field rounds match48 constructed original/native cases. Player7 shot selection matches48; its subsequent four-defender original continuation is not yet connected natively. Windows build and all45 tests passed. Live initialization, timing and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - 3-6 home pass dispatch (2026-11-09):** Goal cleanup, kickoff, ten neutral field rounds and the explicitly chosen player7 pass match48 constructed original/native cases through all three defender contacts and dispatch. Pass flight remains to compare. Windows full build and all45 tests passed. Authentic initialization, live timing and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - opponent goal 3-6 (2026-11-09):** Across48 constructed cases, player19 control, shot target and numerical flight, explicitly supplied goalkeeper action and goal registration match controlled original boundaries. Restart remains to be traced. Windows full build and all45 tests passed. Live timing, authentic initialization and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - 3-5 opponent pass to player19 (2026-11-09):** Controlled goal cleanup and kickoff match48 cases. After eight rounds, player16's supplied pass choice, calculated field movement, target, numeric flight and return to player19 control match original boundaries in48 cases. Actual match startup, live presentation/timing and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - player7 goal 3-5 (2026-11-09):** Twenty-four constructed cases match target, numeric shot flight and goalkeeper entry. Both explicitly supplied keeper choices match original comparison and 3-5 goal registration across48 cases each. Live AI/presentation, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - player7 five-defender shot handoff (2026-11-09):** The full defender sequence, dispatch and field movement match528 constructed original/native boundaries across24 cases. Original shot flight is traced; native target, flight and goalkeeper outcome remain open. Real startup, live timing and a complete playable match are unverified; overall progress is unmeasured.

**Latest - player7 shot preparation (2026-11-09):** Ten field rounds lead to five defenders; all24 constructed original/native cases match menu, captured choices and numerical shot preparation. Defender comparison and completion remain open. Actual startup, live presentation and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - player7 pass to control (2026-11-09):** Numeric flight, reception and control setup match24 constructed original/native cases. A reusable private-evidence replay checks336 boundaries. Authentic startup, live timing/presentation and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - player7 pass target saved (2026-11-09):** All24 constructed original/native target states match; version147 saves target and cursor. Original-only flight and control are traced, but not yet compared natively. Complete match, authentic initialization and live presentation remain unverified; overall progress is unmeasured.

**Latest - corrected flight observer (2026-11-09):** The previous observer checked the wrong bank for flight/control hooks. With bank31 corrected, all24 constructed original cases reach five flight callbacks and control; native flight and reception remain unimplemented. Real match initialization, live presentation and a complete playable match remain unverified. Overall progress is unmeasured.

**Latest - numeric player7 pass handoff (2026-11-09):** Existing field advancement matches24 constructed original/native cases at $C612 after the 2-5 three-defender pass. Target and flight remain original-only, and the observer wait is unresolved. Actual match initialization, live presentation and a complete playable match remain unverified; overall progress is unmeasured.

**Latest - three-defender player7 pass dispatch (2026-11-09):** All24 constructed original/native cases match defender19, defender20 and dispatch at seven new boundaries. Original-only continuations reach the pass target, with a subsequent observer wait unresolved. AI choices and presentation remain supplied/acknowledged; authentic startup and a playable match remain unverified. Overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - player7 pass, first defender (2026-11-08):** All24 constructed original/native cases match the 2-5 teammate target and confirmation, supplied defender choices, numerical pass preparation, first defender17 preparation/comparison and contact clock. The other two defenders and subsequent dispatch are traced only in the original. Full Windows CMake build and all45 tests passed. Original traces use cooperative presentation waits and explicitly captured AI choices; live timing, presentation, authentic initialization and a complete playable match remain unverified. Overall progress is unmeasured.

**Latest - numeric shots and 2-5 contact (2026-11-08):** Two sampled opponent shots now use calculated flight, with24 original/native cases matching each setup, seven cell steps, six callbacks and goalkeeper prompt. Between them, a 2-4 dribble confrontation and possession transfer match24; the 2-5 restart and ten more field rounds reach a three-defender contact. Live presentation/timing, authentic initialization and a complete playable match remain unverified; overall progress is unmeasured. Windows full build and all45 tests passed. See CLI_HANDOFF and WORK_LOG.
**Latest - 2-3 exhausted pass to opponent dribble (2026-11-08):** Twenty-four constructed original/native cases match an exhausted shot rejection, same-cell pass and defender, calculated timeout/recovery to opponent19, resumed control and the explicitly supplied next action2 choice. The following clock and field round also match24; version146 saves the extended target cursor. Live presentation/timing, authentic initialization and a complete playable match remain unverified; overall progress is unmeasured. Windows full build and all45 tests passed. See CLI_HANDOFF and WORK_LOG.
**Latest - numeric recovery and 2-3 restart (2026-11-08):** The earlier empty-pass timeout and recovery are now calculated and match24 constructed original cases. Two-byte phase IDs extend snapshots while old layouts remain supported. Player14's pass, player19's next shot, goalkeeper decision, 2-3 goal and home kickoff match24 cases at the documented boundaries; five later rounds reach the next contact. The shot-to-keeper segment remains captured. Full Windows CMake build and all45 tests passed. Authentic initialization, live timing/audio/video and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - five-defender dribble to opponent AI (2026-11-08):** Twenty-four constructed original/native cases matched five defender choices, exhausted player5 dribble preparation, defender14's terminal result3, clock and numeric field movement, opponent possession and control. Three more field rounds matched through player14's next AI decision. Version142 snapshots preserve five defender choices. Live timing/audio/video, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - calculated pass contest to next five-defender menu (2026-11-08):** All24 constructed original/native cases matched player3's same-cell loose-ball contest, player5's win and positioning, and return to control. Five subsequent rounds and the next five-defender menu matched; the original cursor and flight flag are preserved. Prior handoff movement and a different earlier loose-ball recovery remain captured. Full Windows CMake build and all45 tests passed. Live timing/presentation, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - player3 pass through defender and same-cell target (2026-11-08):** Twenty-four constructed original/native cases matched defender17 preparation, result0 comparison, contact and dispatch clocks, captured pass handoff and empty same-cell target. The relevant original caller uses a different comparison table from the existing selector, so this sampled comparison takes explicit direct content. Loose-ball resolution, live timing/presentation, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - flight flag corrected and player3 weakened pass (2026-11-08):** The 2-1 shot-to-keeper transition now clears the original flight flag;24 keeper, goal, kickoff and control cases matched with that flag checked. Player3's exhausted ordinary pass target, confirmation and power0 preparation matched24 constructed original cases. Defender17's subsequent comparison remains original-only. The preceding loose-ball recovery is captured; live timing/presentation, authentic match initialization and a complete playable match remain unverified. Overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - human pass to player3 contact (2026-11-08):** All24 constructed cases matched player5's calculated empty-target pass preparation, captured recovery to player3, control and seven no-input rounds through contact with defender17; the contact menu matched24. The intervening loose-ball outcome and movement are captured. Original flight flag0 differs from native's retained1 at the preceding keeper prompt, goal, kickoff and home menu; pass target entry now corrects it and the recovery restores original1. Complete playable match, real initialization and live timing/presentation remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - human pass target cursor (2026-11-08):** Twenty-four constructed cases matched the initial 2-2 player5 target cursor,120 first polls and480 second polls; confirmation of the empty initial cell and cancellation matched24 each at pending original boundaries. A new snapshot version preserves the cursor and native evidence-bound move count. The actual pass and cancelled return are not yet connected. Live timing/presentation, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - 2-2 home kickoff and menu (2026-11-08):** Twenty-four constructed original/native cases matched the home kickoff through control and action menu. Player5's unaffordable shot returns to the menu without a stamina charge, matching all24 original states; pass selection and confirmation also matched24. Human pass continuation, live timing/presentation, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - 2-2 equalizer (2026-11-08):** Twenty-four constructed original/native cases matched player19's captured shot presentation, keeper prompt and ordinary keeper comparison, then the 2-2 goal and restart boundary. The keeper spent20 stamina and retained10. Next compare the home kickoff. Complete playable match, live presentation/timing and authentic match initialization remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - 2-1 return pass and player19 shot (2026-11-08):** Twenty-four constructed original/native paths matched player12's return pass through player19 control, then the no-input field path, shot choice and profile-calculated power22 preparation. A representative original-only trace reaches the home keeper prompt; native shot presentation and keeper comparison remain open. Complete playable match, live timing/presentation and authentic match initialization remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - 2-1 player12 pass dispatch (2026-11-08):** Twenty-four constructed original/native cases matched player12's no-input control cycle, pass choice, power21 preparation, presentation acknowledgement and dispatch. Nine initial input masks matched across all24 cases. The next captured pass movement, target and flight remain open. Live presentation/timing, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. Full Windows CMake build and all45 tests passed. See CLI_HANDOFF and WORK_LOG.
**Latest - 2-1 result4 pass to player12 control (2026-11-08):** Twenty-four constructed original/native cases matched target selection, numeric flight setup, reception, control handoff and control-ready states. The pass uses fractions232/255, reaches player12 at x137/y164/cell142, and includes168 matched ball-cell steps and144 callbacks. Next trace player12's subsequent field decision. Live timing/presentation, authentic match initialization and a complete playable match remain unverified; overall progress is unmeasured. Full Windows CMake build and all45 tests passed. See CLI_HANDOFF and WORK_LOG.
**Latest - player19 result4 pass handoff (2026-11-08):** The 2-1 mixed contact branches to result4 and a pass handoff; 24 constructed original/native cases matched each boundary. Native now retains the observed clock385/extra13, elapsed19 and facing0 at that handoff. Pass target, flight and player12 reception remain to be compared natively. Full Windows build and all45 tests passed; complete playable match unverified and progress unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - player19 mixed contact comparison (2026-11-08):** Twenty-four constructed original/native cases matched the second and third defender choices, final mixed confirmation, attacker action2/preparation and defender3 comparison. Defender3 stamina fell30 to0; the later branch remains unobserved because bounded original tracing did not reach $80DC/$80ED. Full Windows build and all45 tests passed. Complete playable match unverified and progress unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - player19 contact defender3 choice (2026-11-08):** Twenty-four constructed original/native cases matched the defensive prompt, ordinary defender3 choice confirmation and registration; 264 initial input polls also matched. The roster guard was extended only for the observed 2-1 contact. Remaining defenders and outcome are unverified. Full Windows build and all45 tests passed; complete playable match unverified and progress unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - player19 action2 contact (2026-11-08):** Twenty-four constructed original/native cases matched the next clock tick, field round and contact presentation, reaching player19 against defenders3,8,9 at 2-1. No engine code changed. The contact choice and outcome, authentic match initialization and a complete playable match remain unverified; progress is unmeasured. Windows build was current and all45 test executables passed. See CLI_HANDOFF and WORK_LOG.
**Latest - post-goal pass to player19 (2026-11-07):** Player16’s sampled pass now reaches player19 and its next captured decision; 24 constructed original/native cases matched at the connected boundaries. The pass uses captured movement presentation, and live timing and full-match completion remain unverified. Full Windows build and all45 tests passed; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - player16 post-goal pass (2026-11-07):** Twenty-four constructed original/native paths reached a matching captured player16 pass choice and preparation after the 2-1 kickoff. Original-only traces later reach player19; native pass flight and possession for this branch remain open. Full Windows build and all 45 tests passed. Full playable match remains unverified and progress unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - opponent kickoff to control (2026-11-07):** After the sampled 2-1 goal, 24 constructed original/native cases reached matching control-ready states with opponent16 in possession. A guarded reset now clears all player statuses in that observed restart route; varied injected statuses were checked against the original. Real-match initialization and a full playable match remain unverified; progress is unmeasured. Full Windows build and all 45 tests passed. See CLI_HANDOFF and WORK_LOG.
**Latest - home goal restart (2026-11-07):** A guarded fix clears the sampled defender status before the opponent kickoff. Across 24 constructed cases, score, restart and formation fields matched the original except for a presentation scratch player and facing. Real-match goalkeeper team initialization and a full playable match remain unverified; overall progress is unmeasured. Full Windows build and all 45 tests passed. See CLI_HANDOFF and WORK_LOG.
**Latest - sampled opposing keeper and goal (2026-11-07):** A sampled home shot now has an integration regression through the existing native keeper and goal APIs. Keeper strength/result and the 2-1 score/experience match 24 constructed original cases; presentation fields still differ and real-match team context remains unverified. Full Windows build and all 45 tests passed. A full playable match and overall percentage remain unmeasured. See CLI_HANDOFF and WORK_LOG.
**Latest - sampled home shot flight and original goal (2026-11-07):** Shot target and numeric flight matched 24 constructed original cases, including 336 flight steps and 312 callbacks for compared fields. Original-only traces of those cases reached a 2-1 goal presentation. The keeper calculation, native goal continuation and authentic match context remain unverified. A full playable match and overall percentage remain unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - home shot reaches handoff (2026-11-07):** The sampled defender contact now applies original-backed status, experience and clock changes, then captures movement to the shot handoff; each matches 24 original states. Original-only traces reach the opposing keeper end, but native flight and a verified real-match keeper context remain open. Full Windows build and all 45 tests passed; complete-match progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - home shot versus defender17 (2026-11-07):** A sampled opponent17 defensive choice is captured and its field comparison calculated; each matches 24 original states, and the shot remains at strength22. The original continues toward shot handoff; the native post-comparison clock and presentation are still unconnected. Full Windows build and all 45 tests passed; complete-match progress remains unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - alternate keeper and home confrontation (2026-11-07):** A second low-stamina goalkeeper action and its resulting goal match 24 controlled original cases. Home play from the other goal reaches a confrontation with opponent17; menu and isolated shot-preparation checks match, while the actual defender response remains unverified. Full Windows build and all 45 tests passed; complete-match progress remains unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - later shot to home kickoff (2026-11-07):** A sampled player19 shot now reaches a chosen home-goalkeeper action, the 1-1 goal and home kickoff/control-ready; the recorded boundaries matched 24 constructed original/native cases each. Shot flight and presentation are captured or acknowledged, and other goalkeeper choices remain open. Full Windows build and all 45 tests passed; a full playable match remains unverified and progress unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - calculated pass and next shot (2026-11-07):** The sampled player12 pass strength now comes from the original-backed attack table; player19's subsequent field play reaches a captured shot choice with profile-calculated preparation. Each new preparation matches 24 controlled original states. The shot's keeper prompt is original-only so far. Full Windows build and all 45 tests passed; a playable match remains unverified and overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - player12 passes to player19 (2026-11-07):** After matching input and field play, the sampled opponent path captures player12's next pass and follows numeric flight through seven cells to player19 control-ready. Each major boundary matched 24 constructed original/native cases. AI choice and presentation remain captured rather than general live simulation. Full Windows build and all 45 tests passed; overall progress is unmeasured and a complete playable match remains unverified. See CLI_HANDOFF and WORK_LOG.

**Latest - mixed result4 pass reaches player12 (2026-11-07):** A sampled opponent pass now travels through five numeric field cells to player12 and returns to control-ready; 24 constructed original/native cases matched the target, flight, reception and control boundaries. Captured presentation and live audiovisual timing remain unresolved. Windows build and all 45 tests passed. A complete playable match remains unverified and overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - native mixed-defender pass handoff (2026-11-07):** Native code now saves the sampled result4 and acknowledges its pass handoff; each matches 24 controlled original states. Presentation is acknowledged, not live, and pass flight/receipt is not yet connected natively. Full Windows build and all 45 tests passed. Full-match progress remains unmeasured and a playable match unverified. See CLI_HANDOFF and WORK_LOG.

**Latest - mixed-defender original continuation (2026-11-07):** The earlier suspected stall was an unobserved result4 branch: 24 constructed original cases continued through the opponent pass to a player-control handoff. This continuation is not yet implemented or compared in native code. Live presentation, actual opponent goalkeeper team context and a complete playable match remain unverified; overall progress is unmeasured. The previous Windows build and all 45 tests passed. See CLI_HANDOFF and WORK_LOG.

**Latest - equalizer, kickoff and return shot (2026-11-07):** A controlled sampled path now reaches a 1-1 goal, home kickoff, home shot flight and opposing keeper entry. Original/native boundary comparisons passed with explicit captured presentation/flight segments; the opponent keeper's actual generic-team context and result remain unverified. A complete playable match is not yet verified; overall progress unmeasured. Windows build and all 45 tests passed. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled home goalkeeper prompt and input (2026-11-07):** The sampled opponent shot now reaches a captured goalkeeper prompt, and initial keeper choices match 168 controlled original input states. The previously reported shot scheduler stall was a menu awaiting input. Confirmation, goalkeeper outcome, simulated shot flight and a complete playable match remain unfinished. Windows build and all 45 tests passed; overall progress unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - mixed field defender comparison (2026-11-07):** One ordinary defender and two skips now reach a computed insufficient-stamina comparison matching 24 controlled original cases. General defender choices, later presentation/possession and a complete match remain unfinished; the constructed observer stalls at the next presentation. Windows build and all 45 tests passed; overall progress unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled opponent shot handoff (2026-11-07):** A sampled match now reaches an opponent shot handoff through captured choice/movement and computed shot strength, with six boundaries matched across 24 controlled original cases. The observer stalls in scheduler/yield code beyond the handoff; flight and result remain unverified. Windows build and all 45 tests passed. Complete playable match remains unverified and progress unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - sampled field inputs and opponent power (2026-11-07):** Direction and defender-switch cases match controlled original field updates; a later observed opponent decision continues back into field play. The earlier sampled opponent action2 strength is now computed from profile data and matched 24 original snapshots. AI decisions and presentation movement remain partly captured; a playable match remains unverified and progress unmeasured. Windows build and all 45 tests passed. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled contact returns to field control (2026-11-07):** A captured presentation handoff now connects the sampled confrontation back to opponent field control. Controlled original/native comparisons cover the presentation checkpoint, control setup, eleven no-input polls, clock and one field update in 24 cases each. Presentation movement remains captured, and a complete playable match is unverified; overall progress unmeasured. Windows build and all 45 tests passed. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled contact opponent dispatch (2026-11-07):** Two explicitly captured opponent choice/preparation checkpoints each match 24 controlled original snapshots. Original-only tracing follows the selected action back toward field control; presentation movement and the native handoff remain unfinished. Windows build and all 45 tests passed. Complete playable match remains unverified and overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - three sampled field-defense choices (2026-11-07):** The sampled contact can register three action6 choices and reach final confirmation; controlled original/native comparisons and presentation requests matched at the tested boundaries. An original-only trace reaches the subsequent action-dispatch prelude; native continuation, special moves and a playable match remain unfinished. Windows build and all 45 test executables passed. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - sampled field confrontation input (2026-11-07):** The sampled opponent-pass path reaches a native field-defense prompt and accepts directional/confirm input, with 24 prompt, 264 poll and 24 confirmation state comparisons against controlled original traces. Registration and later confrontation outcomes are still pending. Windows build and all 45 tests passed; live presentation and a complete playable match remain unverified. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - generic keeper investigation (2026-11-06):** A constructed keeper outcome trace used an unverified generic-team pointer; its outcomes are not reliable match evidence. Valid team context and native comparison remain needed. Playable match is unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - result4 shot reaches goalkeeper (2026-11-06):** Sampled flight and keeper entry match the original. Keeper comparison needs missing generic team profile context; complete playable match and live presentation remain unverified. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - sampled result4 shot approach (2026-11-06):** The sampled recovery-to-shot route now matches 12 original cases at four shot boundaries; the Windows build and all 45 test executables passed. Flight, further routes and a playable match remain unfinished; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - result4 next shot investigated (2026-11-06):** Sampled recovered control and shot preparation match the original, but the next shot requires investigation of original action9 and motion-request effects before implementation. A substituted action0 is exploratory, not a parity pass. Full playable match and live presentation remain unverified; progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled result4 returns to control (2026-11-06):** One goalkeeper result4 restart path now reaches recovered player control; 12 original/native cases matched at each of two boundaries. Other match paths, live presentation and a complete playable match remain unfinished. Windows CMake build and all 45 test executables passed at the preceding implementation checkpoint. Overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - sampled result4 recovery (2026-11-06):** The sampled keeper result4 restart now reaches loose-ball recovery and a new owner, with 12 original/native session comparisons at each boundary. Recovered-owner continuation, other match paths and a complete playable match remain unfinished. Windows CMake build and all 45 test executables passed. Live presentation is unverified and overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - sampled result4 extra time (2026-11-06):** The sampled goalkeeper result4 restart now saves its captured action and original extra-time byte update. Ninety-six controlled original/native snapshots matched the timing boundary, including wraparound. Action dispatch, other match paths and a complete playable match remain unfinished. Windows CMake build and all 45 test executables passed. Live presentation is unverified and overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - captured result4 restart action (2026-11-06):** The sampled goalkeeper result4 path now saves its captured formation and action9/subtype128/context5/cost40/power21. Twelve original cases matched each checkpoint. Timing, action continuation, other match paths and a complete playable match remain unfinished. Windows CMake build and all 45 test executables passed. Live presentation is unverified and overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - captured result4 restart formation (2026-11-06):** The sampled goalkeeper result4 branch now saves its captured restart formation, with 12 original/native snapshots matched. The action choice, subsequent play and a complete playable match remain unfinished. Windows CMake build and all 45 test executables passed. Live presentation is unverified and overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - sampled goalkeeper result4 branch (2026-11-06):** The original-traced result4 keeper case now saves its observed restart branch, with 12 matching original/native snapshots. Restart formation/action, other match routes and a complete playable match remain unfinished. Windows CMake build and all 45 compiled tests passed; live presentation is unverified and overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled blocked-shot control (2026-11-06):** One original-traced goal-to-kickoff loose-shot route now returns to player control after defender result2. Twelve original/native cases matched at each of the recovered-owner control handoff and control-ready boundaries. Other keeper/match routes, live presentation and a complete playable match remain unfinished; overall progress is unmeasured. Windows CMake build and all 45 compiled tests passed. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled blocked-shot recovery (2026-11-06):** One original-traced goal-to-kickoff loose shot now continues through a defender result2 into recovery and player8 possession. Twelve original/native cases matched the represented session at both recovery entry and recovered-owner handoff. Windows CMake build and all 45 test executables passed. Live presentation, other match routes and a complete playable match remain unfinished; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - sampled loose-shot comparison (2026-11-06):** The first defender comparison on one original-traced goal-to-kickoff loose shot now matches 12 original cases. Result2 handling, other match situations and a full playable match remain unfinished. Windows CMake build and all 45 compiled tests passed. Live presentation is unverified and overall progress is unmeasured; see CLI_HANDOFF and WORK_LOG.

**Latest - loose-shot first defender (2026-11-06):** The sampled original-traced goal-to-kickoff loose shot now saves its first defender before comparison. Original-only evidence and native arithmetic establish one result2 case; its saved comparison and continuation remain pending. Windows CMake build and all 45 test executables passed. Live presentation and a complete playable match remain unverified; overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG.

**Latest - contested loose shot (2026-11-06):** One sampled original-traced goal-to-kickoff path reaches a loose shot with two defenders; the engine now saves the queue and first announcement. The defender comparison and subsequent match play remain unfinished. Windows CMake build and all 45 test executables passed. This is staged CPU coverage; a complete playable match and live presentation remain unverified, and overall progress is unmeasured. See CLI_HANDOFF and WORK_LOG for exact coverage.

**Latest - sampled post-goal shot setup (2026-11-06):** One original-traced goal-to-kickoff path reaches ordinary shot preparation. Sampled player input, menu and shot setup were compared against the original; a retained action-state discrepancy was corrected. Live presentation, other keeper/match routes and a complete playable match remain unfinished; overall progress is unmeasured. Windows CMake build and all 45 test executables passed. See CLI_HANDOFF and WORK_LOG for exact coverage.

**Latest - sampled post-goal kickoff (2026-11-06):** One side11 goalkeeper result0 goal path reaches side0 kickoff and regular control. Twelve original/native cases matched four sampled receiver, ball, possession and control boundaries (48 comparisons). Live presentation, other keeper/match routes and a complete playable match remain unfinished; overall progress is unmeasured. Windows CMake build and all 45 test executables passed. See CLI_HANDOFF and WORK_LOG for scope and next steps.

**Latest - action4 goalkeeper entry (2026-11-05):** The sampled no-encounter
goal-area route now saves goalkeeper selection, acknowledged presentation and
captured ordinary preparation. Twelve constructed original/native cases matched
each boundary. Stamina and keeper outcomes are not yet connected. The Windows
CMake build and all 45 compiled test executables passed. A playable match and
live presentation remain unfinished; overall completion is unmeasured.

**Latest - action4 control (2026-11-05):** Six constructed encounters match the
first field-entry boundary; the no-encounter path reaches prepared control and
sampled field rounds, with saved goal/clock boundaries. These are staged CPU
comparisons, not live gameplay. Encounter processing and full match remain
unfinished. The Windows build and all 45 compiled test executables passed.

**Latest - defended-pass continuation (2026-11-05):** Sampled defender
outcomes, subsequent defenders, capture and ordinary blocked recovery reach
prepared control and ordinary field rounds. Sampled capture reaches action-menu
entry and ordinary shot preparation. Two blocked-recovery cases also match menu
and basic-shot preparation. The previously mismatched original flight flag is
now retained through saved states; two constructed capture-to-shot cases matched
the original through ten flight cells and empty keeper entry. Two constructed
retained-flag empty loose arrivals now match through recovery. Defended arrivals
reach first-defender preparation, and a narrowly guarded zero-range result0
continues through ordered defenders and saved clock boundaries. Other inputs
and outcomes remain unfinished. These are bounded original CPU comparisons,
not live play. Several interruptions and added-time routes remain unverified or
rejected; see the latest WORK_LOG entry. The Windows build and all 45 compiled
test executables passed. Overall match completion remains unmeasured.

**Latest ? first defended-pass contact:** The first queued defender can be
prepared and compared at saved boundaries; 12 preparation and 352 contact cases
matched the stated original values. The comparison requires explicit captured
scratch inputs. Restoring the ball variant, result handling, later defenders,
and live presentation remain pending. See WORK_LOG.

**Latest ? defender announcement:** Queued area-pass defense can now save the
acknowledged announcement boundary before the original temporarily pushes the
ball variant. Twelve constructed cases matched the stated state fields; live
presentation and the defender contact/outcomes remain pending. See WORK_LOG.

**Latest ? defended pass entry:** A normal arrival with queued defenders now
saves the first-defender boundary; 12 constructed observations matched owner,
ordered prefix and reset cursor. Defender contact and outcomes remain pending.
See WORK_LOG for the precise scope.

**2026-11-04 area continuation checkpoint:** Saved pass flight, cell callbacks,
unopposed recipient/keeper preparation, action4 filtering, and action6 race,
ordinary recovery and prepared-control boundaries are connected and compared
with constructed original observations. Experience was added to the action
continuations and rechecked. Defended pass arrivals, action4 encounter outcomes,
action6 keeper/story routes, live control/presentation, and complete keeper or
restart flow remain unfinished. See the latest WORK_LOG entry for exact checks.

**Overall completion is not currently measured.** The previously repeated7% was an unsupported planning guess and is retired. The checkpoints below describe observable capabilities; they have different sizes and must not be averaged into a game-completion percentage.

## Latest verified step — 2026-11-03

The supported opponent area sequence now connects action/recipient selection,
attack preparation, prepared defender announcements, ordered supported defenders'
saved comparison/stamina, post-contact recovery/status/clock and prepared result
display. It handles skipped entries and terminal early exits while preserving
added-time and period-end boundaries. Final sequence timing now selects its elapsed value from private original game
data and has a saved continuation. Supported result dispatch and selected
recovery are connected. Other defensive choices and a complete playable match
remain unfinished. See [NATIVE_AREA_ATTACK_CHOICE.md](NATIVE_AREA_ATTACK_CHOICE.md)
and the later evidence in [WORK_LOG.md](WORK_LOG.md).

On 2026-11-04, 12 sampled original area recovered-owner continuations reached
the keeper-area interaction with the selected count preserved. Two separately
constructed ordinary-field and story-gate continuations reached the expected
control and story boundaries while retaining one selected defender. The native
keeper-area continuation is connected and matches 12 sampled original fields.
The prepared ordinary-field area continuation matches 11 constructed original
fields with captured facing. The prepared story-gate entry matches 10 constructed
original fields, with selected defenders and facing retained. Story execution,
broader coverage and live timing remain unverified.

The next area-attack dispatch was observed from original `$8A6F` through
`$8A80` for six constructed action/result combinations with zero elapsed time.
Six further constructed traces pass through the common `$8BBA` call and
presentation into action-table targets `$C612`, `$C627` and `$C62D`. The action
handlers and native continuation remain unimplemented.

Four constructed action 1 observations continued through `$C612`/`$DE52` to
`$DE5E`; byte `$061A` was 255 or 38 according to bit 7 of `$0628`.

Eight constructed action 1 traces now continue through the shared `$E059` call
to `$DE61`: selected recipients refresh the target cell, while recipient 255
leaves it unchanged. Eight constructed traces additionally reached `$DE64` after the
distance-related `$DF8B` call; native integration and full distance coverage
remain pending.
Ten constructed action 1 traces continued through `$E73E` to flight setup:
eight reached `$E773` and two already-at-target cases reached `$E7CF`, with
selected count cleared and flag `$061B` equal to 1. This area flight path has not
been connected to separate saved area-flight setup boundaries. Twenty-four
constructed original comparisons match represented field, trajectory, recipient,
counter and captured presentation inputs; actual area flight movement and
callbacks are still pending. See [NATIVE_AREA_ATTACK_CHOICE.md](NATIVE_AREA_ATTACK_CHOICE.md).
See the playable-match checkpoints in [ROADMAP.md](ROADMAP.md).

## Current capabilities

| Area | Current state | Completion checkpoint |
| --- | --- | --- |
| Original behavior research | Private CPU observations and many historical component comparisons; full frame/audio behavior remains outside the harness. | Supported gameplay phases have documented original inputs, outputs and timing boundaries. |
| Native shot calculation | Development lab joins preparation, initial contacts, one later burst, keeper comparison and immediate outcomes in both directions. | Gameplay supplies the inputs from a coherent match rather than a resettable constructed scene. |
| Movement | Native target-direction, speed profiles, formation/tactic targets and ordered field advancement implemented for staged interrupt-free inputs. Live frame/random scheduling and ball-flight progression remain pending. | Player and ball state advance coherently through action and possession transitions. |
| Persistent match state | Phase-session lab supports repeated ordinary walking cycles, selected encounter menus and ordinary shot preparation with clock, stamina, roster and selected defenders. Explicit selected shot calculations have saved boundaries; staged per-defender/final timing now preserves added-time pauses and now enters terminal selected-field dispatch with one reward, direct capture/control and selected blocked-ball recovery, direct/ordinary recovery return to control and capture-clearance arrival race with saved winner/timeout and ordinary winner/control and timeout/recovery handoffs, selected field/goal-area restart routing and prepared shared restart options with saved input/route state; tactical UI, actual restart action and keeper/story paths pending. Nonterminal selected results reach saved attacking-presentation entry and prepared selected/unopposed clock/status continuation into shot approach, including added-time save/resume and saved distance/destination setup and explicit fractional flight with saved per-cell defender accumulation through arrival; empty-arrival routing, prepared loose-ball recovery back to possession, keeper setup, saved stunned decision and prepared normal keeper skill/comparison/story decision and persistent rebound/catch/punch rewards, keeper possession, punch recovery and prepared score/scorer-reward registration and post-menu kickoff handoff, plus kickoff team/receiver calculations and saved prepared 22-player formation placement with keeper coordinates, receiver selection, initial ball placement and a prepared post-display possession handoff and connection to saved control setup, first button polling, the ordinary clock/energy handoff, chained directional field rounds, action-menu confirmation, ordinary shot preparation, unopposed timing/destination, numeric kickoff flight, prepared normal keeper comparison, goal registration, prepared post-goal restart and controlled non-goal keeper handoffs and punch and interior rebound recovery, ordinary control resumption and prepared keeper-area interaction setup; queued arrival encounters, defender AI, live flight scheduling, goals/saves, other action routes, live frame loop and full-match state remain unfinished. | Atomic roster/ball/clock/score/phase commits, save/replay snapshots and supported next actions. |
| Playable match | Not implemented. | Two teams can start, finish and restart a complete match with supported rules and controls. |
| Campaign and team AI | Not integrated. | Original team setup, progression, AI decisions and match scheduling work in native play. |
| Game presentation and languages | Private content analysis and placeholder native window; no complete runtime graphics/music/text/cutscene system. Fresh expandable translation content and right-to-left Arabic are planned; the runtime text pipeline is not implemented. | Arabic, Japanese and English game flows render and play correctly, including Arabic shaping and mixed-direction text. |
| Quality of life | Planned after a stable playable match loop; settings, input, save and presentation boundaries should be considered during the port. The exact options remain undecided. | Agreed PC conveniences work in a complete match without silently changing default or online rules. |
| Windows/Linux application | Linux development builds and historical optional-window capture; native Windows CMake build and C++ test executables previously passed. A complete Windows application and match remain unverified. | Installable builds, input, saves/settings and desktop behavior work on both targets. |
| Mods and visual/audio upgrades | Replaceable development data pack exists. User-facing asset/music replacement and shader systems pending. | Community packs can replace supported content and shaders without changing simulation or desynchronizing online play. |
| Online friend match | Ordered fixture and loopback proof exist; no playable online match. | Two peers complete an actual match with identity, invitations, synchronization and recovery. |
| Matchmaking/additional participants | Planned. | Supported rules, sessions, participant roles and random matchmaking operate with the real match simulation. |
| Release readiness | Not reached. | End-to-end compatibility, packaging and recovery evidence supports a public playable release. |

## Current engineering sequence

1. Connect selected keeper/story/boundary restarts and nonterminal shot followup, then approach/flight and keeper outcomes; extend other action/AI decisions, goal-area, restart/keeper/story routes and remaining reward callers.
2. Extend field snapshots into coherent match phases with clock/score, recovery and player actions.
3. Integrate live ball-flight and frame/random scheduling with atomic state commits.
4. Complete playable match, original presentation and desktop integration.
5. Build online match synchronization on that simulation, followed by invitations/matchmaking and broader participant rules.

Online constraints continue to guide state ownership and deterministic scheduling during the earlier steps. No server or networking success is inferred from isolated arithmetic or the loopback fixture.

See [WORK_LOG.md](WORK_LOG.md) for commits, evidence, corrections and resume notes. Production builds, original observations, static reviews and automated test results are recorded separately. A build does not establish original gameplay equivalence.


## 2026-11-06 - Explicit generic goalkeeper team data (newest checkpoint)

Original bank28:$8B39-$8B49 derives a team-data pointer using the explicit team ID and pointer table $BAB2. IDs3..6 were traced to mapped records; no real team identity is established for the constructed saved scenario. `tools/export_shot_content.py --team-id N` now exports an explicitly selected private record for IDs3..6; omission preserves the original output byte-for-byte and untraced IDs reject. Team choice remains the caller's responsibility, and private packs remain outside Git. A synthetic unit regression failed before implementation and passes; private CLI verifies selected output, existing-file protection, and untraced-ID rejection. The four new outputs exactly match the manually constructed private packs used below.

For each of those four explicitly supplied teams and keeper choices0/1, 12 original/native constructed keeper comparisons and 12 subsequent goal-registration comparisons matched represented session bytes 11..323 and keeper/goal fields (96 cases at each boundary); the observed score was 1-0 in these constructed inputs. These are not evidence of the actual match's selected team, AI choice, or live presentation. The earlier scratch-pointer outcome remains invalid for real-match inference. All 45 Windows test executables passed after this Python-only change; the last full Windows build passed at the preceding implementation checkpoint. An initial separate CLI attempt in sandbox temporary storage failed with an access error and cleanup error; repeating in the authorized workspace passed. No engine or Japanese-text files were changed in this increment. Next capture or trace the real scenario's team selection and valid team pointer, then continue its verified goal/restart or save route and broader match loop. Overall progress is unmeasured; a complete playable match remains unverified. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/keeper-generic-controlled-20261106-v1.


## 2026-11-06 - Supplied-team goal returns to kickoff control (newest checkpoint)

Continued the existing constructed result4-to-shot route for explicit original team IDs3..6, 12 saved variants and keeper choices0/1. All 96 original/native comparisons matched at each of six subsequent boundaries: post-goal cleanup, kickoff formation, receiver selection, ball placement, prepared possession handoff, and player-control setup (576 boundary comparisons). Cleanup, formation, receiver and ball comparisons cover represented session bytes 11..323 plus relevant score/formation/receiver bytes; handoff compares the complete saved snapshot; control compares bytes11..323. The sampled original goal has score1-0 and side11 kickoff; no live presentation is simulated and the original post-display handoff explicitly acknowledges display effects. Existing native transitions required no changes. The original formation trace initially exceeded a helper's 2,000-instruction bound; increasing the trace bound to 20,000 completed all 96 cases.

The scenario was constructed from prepared test states and its actual opponent team is not established. Supplying a traced team and keeper choice gives controlled evidence, not a verified real-match selection or AI decision. Next obtain a valid real original match/team capture or trace original match initialization, and then compare the corresponding team selection and subsequent live match route. Other match situations and a complete playable match remain unfinished; overall progress is unmeasured. The selected-team exporter unit test and all 45 existing Windows test executables passed in this increment; no engine code or Japanese text was changed and no fresh full build was needed. Existing Git status remains unavailable with "this operation must be run in a work tree"; all existing changes were preserved. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/keeper-generic-kickoff-20261106.


## 2026-11-06 - Original stage-to-opponent initialization (newest checkpoint)

Original bank2:$88AF-$88B6 loads stage byte $26 and writes opponent team ID $2B as stage+3. Original bank28:$8B39-$8B4B then uses that ID to initialize the generic-team pointer via $BAB2. Executed both original instruction sequences for stages0..3: IDs3..6 and pointers $BAF6, $BB00, $BB0E, $BB1C respectively; each pointed record matched the existing explicitly selected private exporter. All 12 constructed keeper-entry states have stage0 but inconsistent uninitialized team byte0. Restoring the observed stage0 initialization selects team3 for that constructed scenario, making the preceding team3 controlled comparison the initialization-consistent variant. This does not prove an actual live match was played or that these constructed states and team values correspond to a captured match; team3 is not a claim about an unrelated real save. Keeper choice remains supplied, not live AI.

The earlier 96-case supplied-team continuation reaches player-control setup across six compared boundaries; stage0/team3 is a 24-case subset (12 variants times two choices), with explicitly acknowledged presentation. No engine code changed in this investigation; selected-team exporter unit test and 45 Windows test executables passed at the immediately preceding checkpoint. Next trace real match initialization or capture a live original match to verify team/stage and unsimulated effects, then continue player input and remaining match situations. Overall progress remains unmeasured; a complete playable match is unverified. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/keeper-generic-kickoff-20261106.


## 2026-11-06 - Stage0 controlled kickoff input and field round (newest checkpoint)

Reconstructed 24 stage0/team3 kickoff-control states from the prior supplied-team goal continuation (12 saved variants, two explicitly supplied keeper choices), preserving their constructed nature and acknowledged presentation. Compared original/native represented session bytes11..323 for four held/pressed pairs 0/0, 1/0, 64/64 and 128/128: 96 input polls matched at control-poll wait. With the control timer deliberately set to zero in both inputs, 96 more polls matched at control-clock pending and all 96 subsequent clock ticks matched at field-round pending. From those ticks, three field input pairs 0/0, 1/0 and 64/64 produced 288 matching original/native field-round comparisons, returning to control-ready. Total 576 comparisons; existing native transitions required no changes. The selected-team exporter unit test and all 45 existing Windows test executables passed; no new build or engine-code edit was required.

Stage0/team3 follows the earlier traced original stage-to-team initialization, but this is a constructed scenario, not a live match capture or evidence of the actual goalkeeper AI choice. No rendering, audio, NMI or live timing is simulated. A valid live original match/team capture or trace from full startup remains necessary to establish real match initialization and unsimulated behavior; remaining match situations and complete playable match are unfinished, and overall progress is unmeasured. Next trace the next opponent-possession action or repeat control/field cycles through an interaction, comparing original and native, while pursuing live initialization evidence. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-kickoff-input-20261106.


## 2026-11-06 - Opponent possession reaches AI pass (newest checkpoint)

From 24 constructed stage0/team3 post-kickoff variants with no held/pressed input and acknowledged presentation, original/native represented session bytes11..323 matched through 480 control-poll waits, 24 clock-pending polls, 24 field ticks, 24 field rounds, and 24 opponent-carrier cell-decision boundaries (576 comparisons). The carrier moved from cell152 to140 and the existing native state reaches phase12; no native continuation exists for this field AI decision. For all 24, a constructed original CPU/task continuation from $E19B reached $E1B2 with action1/subtype0/power22, $E1CB with action1/subtype128/power21, and bank26:$8027 after nine cooperative host waits. These AI choice/attack-preparation boundaries are original-only observations, not native parity.

One representative continuation reached bank26:$8107 after 31 cooperative waits and fixed-bank $C612 after 66; the original cooperative execution changed many player positions during presentation. This does not emulate NMI, PPU, audio or hardware timing and does not prove the same later behavior for all 24 variants. Next trace the original field AI selection, action1 preparation and pass/position effects; implement only supported, tested saved boundaries, with live/frame-dependent effects explicitly captured or unimplemented. Stage0/team3 and keeper choice remain constructed inputs, not a live match capture; actual match initialization is not yet independently verified. Cinema's separate RetroArch session was not accessed. No engine code was changed; selected-team exporter unit test and all 45 existing Windows test executables passed. A complete playable match remains unverified and overall progress is unmeasured. Git status still errors "this operation must be run in a work tree"; do not reset or overwrite existing work. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-opponent-possession-20261106.


## 2026-11-06 - Sampled opponent AI pass handoff implemented (newest checkpoint)

Added strictly guarded phases194..199 for the constructed stage0/team3 opponent-cell case: capture the explicitly supplied original action1/subtype0; capture prepared subtype128/power21; acknowledge the original presentation flag changes; advance the original carrier-cell reset; acknowledge a private captured pass-presentation field; and acknowledge the observed pass handoff. These operations do not calculate general AI choice, attack power, live animation, or frame scheduling. The field capture can replace motion values and the observed elapsed/movement-region values only; serialized unrelated field data must match. The guarded handoff records the observed ball variant and control fields, preserving other state.

For 24 controlled original variants, all six consecutive native stages matched represented session bytes11..323 (144 comparisons), including the captured field and acknowledged presentation. The original used 31 and 66 total cooperative host waits to pass-handler and $C612 handoff, respectively; these are not NMI/PPU/audio or real timing emulation. The first handoff comparison failed because recovery byte $44E was incorrectly mapped to special-owner flags; the regression exposed the mismatch, and correcting it to ball variant yielded 24/24 matches. Focused tests cover state preservation, snapshot roundtrip, invalid/replay cases and captured-field protection. Full Windows CMake build and all 45 test executables passed.

Original-only continuation from $C612 reached $DE5E/$DE61/$DE64 in all 24 cases: captured receiver19, destination103, counter255, distance3. These are not yet native pass target or flight parity. Next preserve the pass recipient, counter, destination and distance in a versioned saved context, trace/compare pass flight and subsequent possession, then connect remaining match paths. The AI and presentation inputs were captured from constructed states; actual match initialization, live AI/rendering and a complete match remain unverified. Cinema's RetroArch session was not accessed. Overall progress is unmeasured. Git status still errors "this operation must be run in a work tree"; preserve all prior changes. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-opponent-ai-pass-20261106.


## 2026-11-06 - Sampled opponent pass target captured (newest checkpoint)

Added phase200 and version72 marker138 to retain the explicitly supplied pass recipient19, destination103, counter255 and distance3 after the sampled action1 handoff. The guarded capture checks that the recipient's current field position maps to the supplied destination; phase validation enforces the same invariant after reload. Version72 is restricted to this new context and prior snapshot versions retain their existing layouts. The saved state, context values and represented session bytes11..323 matched 24 original $DE64 cases. Focused tests cover capture, input preservation, snapshot roundtrip, wrong/replayed input, malformed/truncated snapshots, old-version rejection, and a receiver-position mismatch. Full Windows CMake build and all 45 test executables passed.

Original-only traces for the same 24 constructed cases reached flight setup $E773, then crossed cells128, 116, 115 and103 with no selected defenders; flag1 was retained. After explicit frame acknowledgements the original returned to control handoff with side11 player19 owning the ball at119,140. The observed 176 cooperative waits are not NMI, rendering, audio or hardware timing. Native flight setup, per-cell flight, reception, and subsequent control have not yet been compared or implemented for this new field-pass route. A prior draft flight observer used the wrong bank number for $E773, was interrupted, and the corrected observer completed all 24 cases. Actual live-match initialization, live AI and presentation, other routes and a complete playable match remain unverified; overall progress is unmeasured. Next connect the saved target to numeric flight using the existing shared ball/trajectory code, compare each original boundary and retain the captured flag, then trace reception and resumed opponent control. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-opponent-pass-target-20261106.


## 2026-11-06 - Sampled opponent pass reaches control (newest checkpoint)

Connected phase200's explicitly captured stage0/team3 pass target to existing area/numeric ball flight using observed starting fractions127/0, shared direction/velocity arithmetic and original flight flag1. The sampled recipient19/destination103/counter255/distance3 remains constrained; this is not general AI target selection. Original/native comparisons matched 24 setup states, 96 cell steps, 72 defender callbacks, 24 recipient handoffs and 24 ball placements. All passed through cells128,116,115,103 without defenders and returned possession to side11 player19 at119,140.

Added a strictly guarded continuation from this received-pass position to player-control entry. It acknowledges the observed facing change, preserves flag1 in saved state, and clears consumed flight/target contexts. Original/native represented session bytes11..323 matched 24 control entries and 24 control-ready setups; a further 96 held/pressed input polls matched and preserved the flag (384 comparisons total across setup, flight, reception, control and input). Original 176 cooperative waits are acknowledged, not live NMI/rendering/audio or hardware timing. Focused tests cover replay/invalid capture, input preservation and snapshot roundtrip, including version72 marker138 pass-target rejection of malformed/truncated/older versions and position mismatch. Full Windows CMake build and all 45 test executables passed.

These are constructed stage0/team3 states with explicitly captured AI/presentation input, not a validated live-match initialization, general opponent AI or full-game parity. The original match capture remains unavailable while its RetroArch session is managed separately. Next follow subsequent opponent control through additional decisions, trace broader branches and original startup, and integrate genuine presentation/frame scheduling before testing a complete match through final whistle. A complete playable match remains unverified; overall progress is unmeasured. Git status still errors "this operation must be run in a work tree". Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-opponent-pass-flight-20261106.


## 2026-11-06 - Sampled pass reaches three-defender contact (newest checkpoint)

Continued the 24 constructed stage0/team3 pass-reception cases with no player input. Original/native represented session bytes11..323 and retained flight flag1 matched through 720 control waits, 72 clock-pending polls, 72 field ticks, 48 field rounds and 24 field-contact boundaries (936 comparisons). Each contact had side11 owner19, ball cell103 and selected defenders3,7,8. Initially the native transition rejected the retained kickoff keeper-position context. A focused regression failed, then validation and snapshot version checks were corrected to allow that existing context at field contact while preserving the pass flag.

Added guarded phase201 / `--ack-sampled-opponent-contact` for the observed contact-presentation handoff: original/native session bytes11..323, saved kickoff keeper positions and retained flag matched all24 cases at bank26:$8003. The original used 96 cooperative host waits; they are acknowledged, not live NMI/PPU/audio or hardware timing. Focused tests cover preservation, snapshot roundtrip, replay and changed defender rejection. Full Windows CMake build and all 45 test executables passed.

An original-only attempt to continue from $8003 did not reach the anticipated $805A or $8127 within 100,000 instructions; its representative run ended in bank30:$CAD1 after 280 cooperative host waits. This is an observer limit, not proof of which input or event is required. The 24-case attempt was stopped after identifying the diagnostic issue, and no native confrontation outcome is claimed. Next trace the confrontation scheduler, presentation and required defender input from phase201 before implementing action/defense resolution. The scenario, team and prior AI choices remain constructed/captured, not a verified live match; actual initialization, remaining routes, live presentation and a complete match through the final whistle are still unverified. Overall progress is unmeasured. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-after-pass-contact-20261106.


## 2026-11-06 - Opponent contact menu observer follow-up (newest checkpoint)

A representative phase201 original-only diagnostic from bank26:$8003 entered $803C and its $C600/$D565 menu before reaching attacker preparation $804C. A constructed host trace with a fixed confirm input on every cooperative wait did not reach $805A/$8127 within 1,000,000 instructions (3,369 acknowledged waits); this does not establish the real user-input sequence, menu outcome or a game bug. The prior neutral-input trace reached its 100,000-instruction bound after 280 waits. Next trace the actual field-defense menu/scheduler and its required held/edge input sequence from the three-defender contact, or capture it from a coordinated live original run. Do not infer confrontation outcomes from either bounded attempt. Phase201 and all 24 previous comparisons remain verified as documented above; no further engine code changed and full Windows build/all45 tests passed at the preceding checkpoint. A complete playable match and live initialization are unverified; overall progress is unmeasured. Private evidence: ../Captain-Majid-analysis/area-action4-keeper-result4-restart-20261106/stage0-after-pass-contact-20261106.
