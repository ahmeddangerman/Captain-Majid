# Goalkeeper story override and stored state

## Evidence and scope

These helpers were derived from the verified Japanese ROM by inspecting its bytes and executing the original CPU instructions locally. The external disassembly supplied function locations only; its source, comments, assets, and tables are not incorporated.

This increment follows the existing goalkeeper comparison. It implements the story classification override and the two stored keeper state updates used by save handlers. It does not yet execute a complete shot outcome. Goals, possession, ball placement, experience, recovery over elapsed time, scenario scheduling, music, rendering, and the transition to the next game phase require further integration.

## Story override

PRG bank 26, entry `$856B`, takes the comparison classification in CPU register Y and these bytes:

| Native field | Original input |
| --- | --- |
| `comparison_result` | Y |
| `possession_side` | `$05FB` |
| `opponent_team` | `$002B` |
| `story_state` | `$0446` |
| `attack_subtype` | `$043C` |
| `random_first` | `$00E2` |

`apply_keeper_story_override` selects an override when all these conditions hold:

- Possession side is zero.
- Opponent team is 5.
- Story state and attack subtype are nonzero.
- Attack subtype is exactly 3, or story state is less than 4.

An eligible override sets the classification to 2 when the random byte is below 128, or 3 otherwise. The subtype comparison uses the entire byte: subtype 131 does not satisfy the test for subtype 3. The `overridden` output reports whether the override branch was selected, including when its result agrees with the incoming classification.

The original code then stores the classification in `$0612` through `$8148` and clears `$0616`. The native result contains `result_code`, `overridden`, and `defender_index`, which is always zero. The CPU oracle stops at `$8599`, before scenario scheduling. This boundary does not establish a final goal or save.

## Stored keeper state

`update_keeper_state` operates on an explicitly supplied keeper record. The original record belongs to the team without possession, selected by `$C551`. For valid possession sides 0 and 11, the Japanese ROM points respectively to records `$0384` and `$0300`.

| Native field | Original input |
| --- | --- |
| `stored_timer` | keeper record +5 |
| `stored_penalty` | keeper record +7 |
| `stored_penalty_duration` | keeper record +6 |
| `timer_selector` | `$0443` |
| `random_first` | `$00E2` |
| `invoke_timer` | caller chooses whether to execute `$86BD` |
| `invoke_penalty` | caller chooses whether to execute `$86D3` |

When `invoke_timer` is true, add 7 to the stored timer if `timer_selector` is below 2, otherwise add 11. Keep only the low byte. The original routine wraps; it does not saturate the timer.

When `invoke_penalty` is true, the penalty update is eligible only if `random_first` is below 64 and the stored penalty is below 80. An eligible update stores `min(stored_penalty + 79, 127)` and sets the penalty duration to 4. An ineligible update preserves both bytes. Disabled helpers preserve their corresponding state. The two updates change independent fields, so combining them does not change the original handler ordering.

Outputs are `timer`, `penalty`, and `penalty_duration`. Helper invocation is the caller's responsibility until the shot outcome flow is integrated. This API does not infer invocation from a comparison classification.

## Original handler context

The classification dispatch begins after `$8599` and its scenario call. Relevant branches are:

| Handler entry | Consequences relevant to these helpers | Further work outside this module |
| --- | --- | --- |
| `$85AC` | Neither state helper runs. | Experience, goal increment, scenarios, possession change, kickoff setup, and clearing the conceding keeper's +5/+7/+10 fields. |
| `$8605` | Neither state helper runs. | Mask attack subtype with 63; values below 3 enter `$85AC`, otherwise possession changes and play restarts. |
| `$861C` | Calls `$86D3`, then `$86BD`. | Experience, defender count reset, optional ball placement when defender index is nonzero, and field recovery. |
| `$8646` | Calls `$86BD`. If defense action `$043D` equals 1, later calls `$86D3` as well. | Experience, possession transfer for other defense actions, or randomized deflection placement for action 1. |

The penalty duration's later countdown and penalty reduction occur in a separate fixed-bank routine beginning at `$D263`. The later [keeper recovery increment](KEEPER_RECOVERY.md) implements that caller as a pure elapsed-state update; this original update helper continues to preserve duration unless the penalty helper sets it.

## Oracle checkpoints and validation

Map PRG banks 26/27 at `$8000/$A000` and fixed banks 30/31 at `$C000/$E000`. The isolated checks need no PPU, audio device, interrupt, frame loop, or rendering execution.

- Story: enter `$856B` with Y set, stop before `$8599`, and observe `$0612/$0616`. Research checked 526,332 cases, including every story-state/subtype byte pair for each initial classification and both random sign bits under the eligible side/team, plus the side/team gates.
- Timer: enter `$86BD` with a normal subroutine return sentinel at `$0200`; observe keeper +5 after return. Research checked every timer/selector byte pair for both valid sides: 131,072 cases.
- Penalty: enter `$86D3` with the same sentinel; observe keeper +6/+7 after return. Research checked every random/penalty byte pair for both valid sides, varying the previous duration: 131,072 cases.

These research runs compared the stated contracts with original CPU writes. Native unit checks cover the branch boundaries, unchanged fields, raw subtype handling, and byte wrapping; the private differential verifier compares native outputs against these original routines. CPU flags and scratch pointers are outside the public result contract.

`tools/verify_shot_state.py` matched 6,812 story cases and 5,632 keeper-state cases against the native implementation. These isolated comparisons do not establish a complete save or goal sequence.

## Research interfaces

- `--keeper-story-batch`: six bytes per line in `StoryOverrideInput` field order; returns classification, override flag, defender index.
- `--keeper-state-batch`: stored timer, stored penalty, stored penalty duration, timer selector, random byte, invoke timer (0/1), invoke penalty (0/1); returns timer, penalty, duration.

The loopback replica adapter exposes the same calculations as `story` and `keeperstate` queries. These interfaces supply explicit data and do not schedule random generation or apply game transitions.

## Field position provenance

The two original keeper records use the same 12-byte stride as the outfield
records. Keeper 0 starts at `$0300`. The range `$0300..$0317` spans keeper 0
and outfield player 1. Keeper 11 starts at `$0384`.

| Byte in a field position | Home keeper 0 | Away keeper 11 | Keeper-state use of the same byte |
| --- | --- | --- | --- |
| X fraction, record +5 | `$0305` | `$0389` | Timer |
| X integer, record +6 | `$0306` | `$038A` | Penalty duration |
| Y fraction, record +7 | `$0307` | `$038B` | Penalty |
| Y integer, record +8 | `$0308` | `$038C` | No timer or penalty alias observed |

Original `$E6EC` looks up the ball owner's record via `$CD7C`, copies +6
to ball X `$0635` and +8 to ball Y `$0637`, then computes `$05FE` from
those coordinates. The ball's fractional bytes are `$0634/$0636`.
`$0441` is the owner, `$05FB` the possession side, `$05FC` the chosen
recipient and `$05FD` the controlled player. The selected defender count
`$0600`, defender IDs `$0601...`, choices `$060B...`, area menu cursor
`$061E` and route `$0621` describe the interaction. The keeper's Y coordinate
comes from the player record, so neither a menu tile nor the pre-outlet ball
position supplies it.

| Original transition | Keeper coordinate writes observed |
| --- | --- |
| Kickoff or restart reset, bank 30 `$CF4F` | `$CF67` clears both +7 bytes and preserves both Y integers. |
| Kickoff formation, bank 30 `$DC07` | `$DC61` writes both +8 bytes, `$DC66` writes both +6 bytes and `$DC74` clears both +7 bytes. The +5 bytes are preserved. Previously tracked Y cannot carry across kickoff placement. |
| Outfield control setup, poll and field round, bank 31 `$E0DF/$E14A/$E407` | No writes to these keeper bytes. The field round skips IDs 0 and 11 before movement at `$E417/$E419`. |
| Field clock and elapsed keeper recovery | Bank 30 `$D292/$D297` writes +7/+6 through the penalty and duration aliases. Both Y integer bytes are preserved. |
| Area setup and menu, banks 26/30 `$8B4A/$848F/$D36E/$D3AB/$D3D4` | No coordinate writes in the checked setup, polls, confirmation and preparation. Keeper actions 3 and 4 preserve Y through choice preparation. |
| Opponent normal area shot through arrival, ordinary keeper entry and comparison | The shot prefix can invoke elapsed recovery. Keeper selection and comparison at `$DD1C` and `$852F` preserve the coordinate bytes in the checked cases. |
| Catch, punch, rebound, bank 26 `$8646/$861C` | `$86D0` writes +5. An eligible punch or rebound penalty writes +7 at `$86ED` and sets +6 to 4 at `$86F3`. +8 is preserved. Catch outlet setup reads +6/+8 as coordinates after possession changes. |
| Goal-kick placement, bank 26 `$9582..$958F` | Preserves both keeper records while the ball receives the restart side keeper's +6/+8. This path is distinct from kickoff formation. |

`keepers[0].penalty_duration` stores the original raw +6 byte. The outlet
code reads that same byte as integer X at the original boundary. It is
therefore sensitive to prior duration writes. `home_keeper_y` stores the
integer +8 byte supplied by existing observed checkpoints. The provenance
predicate preserves this value through known phases and never supplies a
missing value. The save reader retains the legacy observed entry cases and
validates a placed goal kick with the same ball-to-keeper coordinate relation.

### Controlled CPU checks

`tools/check_keeper_position_original.py` ran 704 bounded traces against the
verified Japanese ROM. It recorded original write addresses, values and PCs
for both keepers, including same-value writes.

| Cases | Coverage |
| --- | --- |
| 32 reset, 32 kickoff formation, 8 goal-kick placement | Both possession sides, all 16 left/right kickoff formation pairs on each side, two varied keeper Y inputs for goal kicks. |
| 32 each control setup, poll, clock and field round | Both sides, two carriers per side, two field positions, two clocks and two keeper Y inputs. |
| 32 area setup, 16 keeper selection, 32 prompt setup, 32 polls, 80 confirms, 80 preparations | Both goal areas, two opponent carriers, two clocks and two keeper Y inputs. The confirm and preparation groups each have 16 cases apiece for keeper actions 3 and 4 and field actions 3, 5 and 6. |
| 16 normal area shot-to-entry, 16 ordinary keeper entry, 32 keeper comparison | The area-shot prefix varies the attacking player, location, clock and keeper Y. Entry and comparison include both keeper sides. |
| 32 catches, 32 punches, 64 rebounds, 32 automatic outlet setups | Both keeper sides and explicit handler inputs. Low and high random samples cover the penalty write and preserve branches. |
| 8 ordinary home-pass dispatch through control or area handoff | Two original carriers with two clocks and two keeper Y values. The passes include a change to a new home outfield owner. |

Only kickoff formation wrote either +8 byte. The first legacy runtime group
fell from 25 clock/owner alternatives to 10, and from 114 phase alternatives
to 34. Separate ordinary pass, normal shot and keeper menu clauses now use
phase, side and action context. The remaining recorded exceptions cover
paths without general provenance, including the guarded live announcement
wait. Original checks use supplied snapshots, explicit handler inputs and
cooperative presentation acknowledgements. Live frame timing, rendering,
audio and untraced keeper actions are outside this evidence.
