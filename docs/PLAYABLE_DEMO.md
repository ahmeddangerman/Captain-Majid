# Provisional match development window

> **Where to look.** The Classic launchers, command-line options and hotkeys are in [Classic Mode: launchers, command-line options and hotkeys](#classic-mode-launchers-command-line-options-and-hotkeys-windows-and-sdl) at the end of this page. Audio, story, dub and look-dev modding: [AUDIO_AND_STORY_MODDING_GUIDE.md](AUDIO_AND_STORY_MODDING_GUIDE.md). Online play (library code only, not yet playable): [ONLINE_MULTIPLAYER_GUIDE.md](ONLINE_MULTIPLAYER_GUIDE.md).

## Try the Cedar Cup game folder

For an offline Windows build, extract `build/Cedar Cup Editor - Windows 20261127 Arabic Scene.zip` and open **Cedar Cup Editor.exe**. This opens the two-scene introduction. Keep the extracted folder together.

On Windows, double-click [Open Cedar Cup.cmd](../Open%20Cedar%20Cup.cmd). Choose **Preview scene and match** and press **Enter** to open Cedar versus Flint. Press **Z** to kick off, **X** for the action menu, **Z** to select Pass and **Z** to confirm the suggested teammate. The first completed pass earns one point.

Press **Esc** to close the match. Change the Arabic dialogue, set **Passes to complete** to five and set **Pass objective reward** to 37. Preview the current edits and play five passes to earn the reward. When the pass count differs from the match scenario, the match preview supplies instructions with the new count and the existing deadline in Arabic, English and Japanese. You can edit the opening dialogue separately. **Save** updates the opening scene and **Save as** keeps a separate copy. To start a different game folder, copy the complete sample folder, change its files and choose **Open game folder** in the editor. The editor finds `opening.json` and loads the match and team lineup relative to it. The sample uses the existing Practice rules and presentation.

Choose **Record playtest** to play the current draft and save its match recording under a new name. When you close the match, **Review last playtest** opens the recording from the same scene editor. Press **End** to jump to the last recorded moment. To reopen an older recording after closing the scene editor, use **Recordings → Review recording from file** in the Rebirth editor.

The [Classic launcher](../Play%20Classic%20Match.cmd) opens the same Windows executable with its existing Classic content and rules.

## Edit and preview a scene

On Windows, double-click [Open Scene Editor.cmd](../Open%20Scene%20Editor.cmd). The starter scene opens with placeholder artwork. Choose images for the background and character, adjust the character position and pause, and edit the Arabic, English and Japanese dialogue. Select the preview language and view, then choose **Preview**. After the pause, press **Enter** to open the selected Rebirth match at kickoff. Press **Z** in the match to kick off.

Open [Cedar Cup's linked opening](../examples/games/cedar-cup/linked-opening.json) to try two scenes in a row. **Continue to** chooses whether the current scene opens another scene or starts a match. Select the next scene with **Browse** and set its own text and pause. The last scene supplies the match, lineup and challenge. From the linked opening, press **Enter** once to see the second scene and once again to reach kickoff.

In the scene that starts the match, set **After the match** to a closing scene. Set that scene's **Continue to** option to **End preview**. At full time, press **Z** to continue to the closing scene, then **Enter** to finish. Closing the match early returns to the editor. The separate match recording still opens at the final whistle when you press **End** during review.

Choose **Result endings** to assign different scenes after a win, draw, or loss for the home team. A blank result uses the default **After the match** scene if one is set. Cedar Cup has a separate ending when Flint wins. **Match settings** changes seconds per half, difficulty, dribbling speed and goalkeeper rules for the current scene. Choose **Use match scenario** to inherit a setting from the match file.

Choose **Game scenes** to open the match scene, then **Edit team lineup** to change team names and player positions. Drag a player on the pitch or enter coordinates. Save to a new lineup file and preview the game.

Use **Export game folder** to save the current draft with its linked scenes, art, match settings and team lineup in a new folder. You can move that folder, then choose **Open game folder** to keep editing it. **Save as** keeps a separate copy of the current scene file. The preview uses your unsaved edits.

## Edit and play a Rebirth match

For an offline Windows build, extract `build/Rebirth Editor - Windows 20261127 Recovery Isolated.zip` and open **Rebirth Editor.exe**. Keep the extracted folder together.

On Windows, double-click [Open Rebirth Editor.cmd](../Open%20Rebirth%20Editor.cmd) in the project folder. In the editor, choose **Open** and open [First half passes](../examples/rebirth/first-half-passes.rebirth). Change the target from three to five, set the reward, and enter the objective in Arabic. Choose a fixture, set **Game language** to Arabic and press **Play this match**.

Press **Z** to kick off. To pass, press **X** to open the action menu and **Z** to choose Pass. Aim with the arrows or keep the suggested teammate, then press **Z** to confirm the target. Wait until the receiver has the ball before opening the next action menu. At five completed passes the points appear once.

**Stop preview** keeps your place in the match and brings you back to the current draft. **Resume playtest** reopens the saved match paused, even after you close the editor. Press **Space** to continue. **Play this match** starts fresh using your current draft. Use **Save as** to keep a new scenario or **Save** to update the open file.

If the previous playtest cannot be replaced, the editor keeps the new recording separately and shows its path. Use Resume, Review or Export to work with the recovered recording. The previous playtest is kept intact. The editor normally remembers the recovered recording when reopened. If it cannot save that preference, keep the displayed path and use **Recordings → Review recording from file** to find the recording later.

Choose **Objective deadline → Full time** to give the team both halves to earn the reward. Choose **Halftime** for a first-half objective. Set each language’s objective text to the instructions you want players to see. For example, a two-goal objective with one goal in each half pays at the second goal with a full-time deadline.

Choose **Review playtest** to watch the saved match while keeping your current draft open. **Space** plays or pauses, **Page Down** jumps to the next match event, **Home** goes to kickoff, and **End** jumps to the last recorded moment. Press **Esc** to return to the editor.

The Objective Replay builds also stop at the exact pass, recovery or goal that completes your authored objective. At that point, press **Down** to go back one tick and compare the progress before the reward. Press **Up** to step forward again. **Page Up** finds the preceding event.

Use **Recordings → Export last playtest** to keep a named copy. **Recordings → Review recording from file** opens a chosen recording for playback. You can review an older example while keeping the latest playtest available to resume.

In the current Windows project build, replay shows who received or intercepted a pass. Use **Down** and **Up** to step across the moment of possession. The banner lasts two seconds of match time and stays visible while paused on that moment.

Use the same objective in Harbor–Summit, Slate–River or Quarry–Vale. Existing scenarios use Harbor–Summit. The first usable match rules are half length, home dribble speed and opponent pressing. **Original** uses the standard Practice pressing rate, **Story** gives the home player more time on the ball, and **Hard** closes it down sooner. The points are earned within the current match. The editor also sets the preview framing to **4:3** or **16:9**.

Choose **Home-team goals** to reward scoring. The [one-goal starter](../examples/rebirth/first-half-goal.rebirth) awards 80 points for Quarry's first goal before halftime. From kickoff, press **Z**, **X**, **Z**, **Right**, then **Z** to pass to teammate 3. After the receiver takes control, press **X**, **Right**, then **Z** to shoot.

The Windows launcher uses the existing local Python environment. On a fresh development machine it can install Qt once. The Linux editor takes the path of a Unicode-enabled SDL build. See [Linux setup](#linux-practice-window) for build dependencies.

```sh
python3 -m venv build/rebirth-editor-python
build/rebirth-editor-python/bin/python -m pip install -r tools/editor-requirements.txt
build/rebirth-editor-python/bin/python tools/rebirth_editor.py --game build/linux-practice/captain-practice-sdl examples/rebirth/first-half-passes.rebirth
```

The offline editor and game can also be packaged from the project root with the editor environment and PyInstaller installed. Supply a built Windows game and a new archive path.

```powershell
.\tools\package_rebirth_editor.ps1 -Game .\build\rebirth-20261124\captain-match-window.exe -Archive '.\build\Rebirth Editor - Windows.zip'
```

## 2026-11-18 original practice match

Harbor versus Summit, Slate versus River, and Quarry versus Vale have been played live in the Windows window through both halves. The Slate playtests ended in a 1–0 win with five-second halves and a 2–2 draw with 20-second halves.

Double-click `build\practice-replay\captain-match-window.exe` to open setup. Use **Mode** to choose a single match or a series. Use **Up** and **Down** to select a setting, **Left** and **Right** to change it, and **Z** to start. Launching the SDL client by itself opens the same setup. To go directly to a match, run this from the repository root in PowerShell.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --half-seconds 20
```

Double-click `build\practice-portable-20261122\captain-match-window.exe` to open the portable Windows build. It accepts the same options and uses the libraries included with Windows. The matching `captain-match-lab.exe` is in the same folder. A shared match still needs Python on the computer running the host.

The practice mode needs no content pack. Choose Harbor versus Summit with `--lineup 1`, Slate versus River with `--lineup 2`, or Quarry versus Vale with `--lineup 3`. The default is 30 seconds per half. Use `--language ar` for the Arabic layout, `--language ja` for Japanese, or `--language en` for English.

Press **Z** to kick off. The **arrow keys** move the player inside the control square. With the ball, **X** opens the pass or shot menu and **Z** confirms the choice. When defending, **Z** switches players. The square turns gold when **X** can tackle. Press **Z** at halftime, then again to kick off. The full-time report stays visible until **Z** starts a rematch. It adds saves for goalkeeper rules and fouls for Team play. **Space** pauses and **Esc** closes the window.

When choosing a teammate in a new match, **Left** or **Up** selects the previous teammate and **Right** or **Down** selects the next. The same directions apply to the away player's keys and to gamepads. Earlier saves keep the pass controls they started with.

The updated development mode also buffers short movement taps until the next eligible movement tick and marks the controlled player independently of the ball carrier. Use `build\20261118\captain-match-window.exe` in the existing development launch command below to try it.

### Practice with goalkeepers

Start [Granite–Cedar](../examples/practice-fixtures/granite-cedar.txt) with the goalkeeper rules.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --keepers --fixture .\examples\practice-fixtures\granite-cedar.txt --half-seconds 20
```

The last lineup slot on each team plays in goal. Choose **Shoot** in the action menu, then aim with **Up** or **Down** and press **Z** to shoot. When the opponent shoots, follow the shot line and use **Up** or **Down** to move your keeper. The keeper gets possession on a save. If a shot goes out, press **Z** to take the defending team's goal kick.

The SDL window accepts the same `--keepers` option. The rules also work with Practice Series. The recording supplies the rules on watch or resume.

### Practice with throw-ins and corners

Start [Cliff–Cove](../examples/practice-fixtures/cliff-cove.txt) with the goalkeeper and restart rules.

From the setup screen, choose **Rules**, then **Goalkeepers + restarts**. The same menu also offers **Basic** and **Goalkeepers**. To open the sample fixture directly, run the following command.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --restarts --fixture .\examples\practice-fixtures\cliff-cove.txt --half-seconds 20
```

Dribbling over the touchline gives the opponent a throw-in. A keeper who gets a hand to a shot can concede a corner. At your corner, use the arrows to choose a teammate and press **Z** to take it. Press **Z** to let the opponent take its restart. The clock waits for the restart. Outlets can still be intercepted once the ball is in play. The opponent currently keeps its dribbles and passes inside the touchlines.

On Linux use `captain-practice-sdl --restarts` with the same fixture and duration arguments. Practice Series also accepts `--restarts`. Saved recordings retain the rules used to start the match.

### Practice with team movement

Choose **Team play** under **Rules** to have off-ball players shift with the attack. Tackles near the touchline can send the ball out for a throw-in to either team. [Dune–Willow](../examples/practice-fixtures/dune-willow.txt) starts with an opponent near the upper touchline where you can try this.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --team-play --fixture .\examples\practice-fixtures\dune-willow.txt --half-seconds 20
```

Use the same `--team-play` flag on SDL or with Practice Series. The formations shift during open play and stay in place while you choose an action or a target.

When a defender closes in, the opponent looks for a clear forward pass. Try [Bluff–Spruce](../examples/practice-fixtures/bluff-spruce.txt) with Team play and leave the defender near the center at the second-half kickoff to see the opponent pick a receiver.

A tackle from directly behind can give the other team a free kick. The window advises you to move alongside the ball carrier when you approach from that angle. At your free kick, choose a teammate with the arrows and confirm with **Z**. Try [Reef–Pines](../examples/practice-fixtures/reef-pines.txt) with Team play and hold at the opening kickoff to draw a free kick.

In the marked area, the same foul gives a penalty. Use **Up** or **Down** to aim and **Z** to shoot. For an opponent penalty, press **Z** to begin the shot and move your keeper with **Up** or **Down**. In [Vale–Aspen](../examples/practice-fixtures/vale-aspen.txt), pass to your second player from kickoff and wait for the defender to challenge from behind.

Keepers can take possession when a dribble comes within reach in the marked area. Try [Glen–Fir](../examples/practice-fixtures/glen-fir.txt) by passing to your second player and dribbling toward the keeper.

### Ball-recovery challenge

Use the **Challenge** row to pick a pass target or a ball-recovery target. A recovery counts when your tackle or interception wins possession. Complete the target before halftime. Each new match in a series starts the challenge again.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --team-play --fixture .\examples\practice-fixtures\bay-grove.txt --recovery-challenge 1
```

For a quick test, let Grove intercept the first pass, then press **X** to tackle while the defender is close. The SDL client accepts the same challenge option. A recording keeps the choice and progress.

### Local Versus on one keyboard

Play [Lumen–Shore](../examples/practice-fixtures/lumen-shore.txt) against another person on the same computer.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --versus --fixture .\examples\practice-fixtures\lumen-shore.txt --half-seconds 20
```

Home uses the **arrows**, **X**, and **Z**. Away uses **WASD**, **F**, and **G**. Each team's action button opens its attack menu or tackles on defense. Its confirm button starts its kickoff, confirms menu choices, or switches defenders during open play. **Space** pauses both players.

From the main setup screen, choose **Local Versus Match** or **Local Versus Series** in the **Mode** row. The SDL client also accepts `--versus`. Recordings store both players' inputs. Add `--save-directory` when launching to keep a separate collection of Local Versus saves in setup.

The Windows practice window also accepts Xbox-compatible XInput gamepads. Use the D-pad or left stick to move, **A** to confirm, **B** for actions or back, and **Start** to pause. The first available gamepad controls Home and can operate setup. The second controls Away in Local Versus. The window checks were performed with simulated controllers.

### Shared development match on one computer

Two app windows can play the same Local Versus match through a host on this computer. To create the starting recording, open a fresh Local Versus match and close the window at kickoff.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --versus --half-seconds 10 --input-log .\build\shared-kickoff.txt
```

Leave this host running in a terminal. Its optional input log records confirmed turns from both players.

```powershell
python .\tools\practice_loopback_host.py .\build\shared-kickoff.txt --lab .\build\practice-replay\captain-match-lab.exe --port 17777 --input-log .\build\shared-host.txt
```

Open one window per player. The window title shows the selected seat. Home uses the arrows, X and Z. Away uses WASD, F and G. With two windows on one desktop, focus the window you want to control. Press **Esc** to close a window and **Ctrl+C** to stop the host.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --resume .\build\shared-kickoff.txt --loopback-home 17777
.\build\practice-replay\captain-match-window.exe --practice --resume .\build\shared-kickoff.txt --loopback-away 17777
```

On Linux, use `captain-practice-sdl` with the same window options and omit `--practice`. A shared match advances once both windows have sent the next input.

A shared match can keep sampling controls while it waits for earlier inputs to be confirmed. To enable this option, use the host and both windows from the same engine revision. Add `--buffered` to the host command and `--buffered-match` to each window command. Use the same flags when restarting the host or reopening a window. This option also works with private network addresses.

A controller in a shared match follows that window's seat. If a connection drops, press **Space** to reconnect the same window. If the host stopped, restart it on the same port using its saved recording and `--at-tick latest`, then reconnect each window. A reopened window can catch up using the host's most recent 256 confirmed ticks. For an older save, use a newer client or host recording. Long series recordings may take several seconds to verify when reopened. Use `--at-tick TICK` to choose an earlier point in the saved recording.

To restart the buffered host from `shared-host.txt` on this computer, choose a new output filename for the continued recording.

```powershell
python .\tools\practice_loopback_host.py .\build\shared-host.txt --lab .\build\practice-replay\captain-match-lab.exe --port 17777 --at-tick latest --buffered --input-log .\build\shared-host-continued.txt
```

### Shared development match over a private network

The local Windows kit is `build/practice-lan-20261123.zip`. Extract it on each computer and open `Start here.txt`. Only the host computer needs Python 3. The kit includes the portable window, the match host and two Granite vs Cedar kickoff files.

Use `kickoff-smoke.txt` in all three PowerShell windows for the two-minute starter, or use `kickoff.txt` for the 20-minute match. For a quick check on one PC, keep the address at `127.0.0.1`. The kit guide includes a command to reopen Away at halftime from its last recording with a fresh output filename.

If a window says "Use this match's kickoff or save," close it. At kickoff, reopen with the same kickoff file as the host. During an ongoing match, reopen with the latest recording from that match and a fresh output filename.

Start with the same Local Versus kickoff recording on both computers. Run the host on one computer with `--bind-address` set to its private IPv4 address. The host requires both players to use the same recording. Use a network you trust since the development host accepts the first client to request each seat.

```powershell
python .\tools\practice_loopback_host.py .\build\shared-kickoff.txt --lab .\build\practice-replay\captain-match-lab.exe --bind-address 192.168.1.20 --port 17777 --input-log .\build\shared-host.txt
```

On each computer, add `--match-host` to the corresponding home or away launch command. Replace `192.168.1.20` with the host computer's address.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --resume .\build\shared-kickoff.txt --loopback-away 17777 --match-host 192.168.1.20
```

The SDL client uses the same options and omits `--practice`. A window that stayed open can reconnect with **Space**. To reopen a closed client, use the latest client or host recording with `--resume FILE --at-tick latest`. A client can keep its own recording with `--input-log NEW_FILE`. The host can supply up to 256 confirmed ticks after the tick in that recording. Launches without address options continue to use localhost.

### Practice Series

Play Harbor–Summit, Slate–River, and Quarry–Vale in order. The screen shows your running record of wins, draws, and losses. At full time, press **Z** to advance to the next fixture. Press **Z** again to kick off. After the third result, **Z** starts a new series.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --series --half-seconds 20
```

On Linux, launch `captain-practice-sdl --series --half-seconds 20`. An optional `--pass-challenge N` starts a fresh challenge in each fixture.

Add `--save-directory` to save the series as you play.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --series --save-directory .\build\practice-saves --half-seconds 20
```

Use `--setup --save-directory` without a fixed series to choose any of the four modes and continue its latest save. Switching modes changes which save appears.

Run the same command again, press **Up** to select **Saved series**, then **Z** to reopen it paused. Press **Space** to continue. The save restores the match position, running record, challenge, and final summary. Press **Z** on a regular setting to start a fresh series. SDL accepts the same save and series options.

Series saves live in the `series` subfolder of the chosen save directory. An explicit `--input-log NEW_FILE` records a series. Pass a series recording to **--watch** or **--resume** and the window opens it in series mode.

### Choose a series schedule

Open the series setup with a folder of prepared schedules.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --schedules .\examples\practice-fixtures --half-seconds 20
```

In the **Schedule** row, use **Left** and **Right** to choose the built-in series or a `.series` file. The picker lists files in filename order. Press **Z** to start. SDL accepts the same `--schedules` option.

Add `--save-directory` to keep your progress. If the entire schedule folder moves, you can still reopen the saved series with `--series --save-directory DIRECTORY`.

Launch [Weekend Series](../examples/practice-fixtures/weekend.series) to play Lighthouse–Orchard followed by the eleven-a-side Breakwater–Pinecrest.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --schedule .\examples\practice-fixtures\weekend.series --half-seconds 20
```

Copy the sample to choose your own order. Start with `CAPTAIN_SERIES1` and list 2 to 12 entries. Use `builtin 1`, `builtin 2`, or `builtin 3` for the built-in fixtures. Use `fixture filename.txt` for a fixture file, with the path relative to the schedule. Blank lines and lines beginning with `#` are allowed. The SDL window accepts the same `--schedule` option.

Add `--save-directory` to use **Saved series**. The save includes its lineup data and fixture order, so you can continue it after the source files move. Starting a fresh scheduled series from setup reads the schedule you supplied.

### Reuse a team in several fixtures

The [Home and Away series](../examples/practice-fixtures/home-and-away.series) uses Dune as the home team against Willow and the away team against Grove. Store each team once, then pair two team files with a line such as `teams teams/dune.team | teams/willow.team`. Paths are relative to the schedule.

A team file starts with `CAPTAIN_TEAM1 N`, then the team name and the position pairs for its 3 to 11 players. Enter the positions as if the team were playing at home. The engine mirrors the formation horizontally when the team plays away. Pair teams with the same roster size. The saved series contains the resolved lineups.

### Recording practice input

Use a new filename for each recording. The log contains the button samples delivered to the practice simulation and the resulting game state after each tick. It starts when the match window opens and captures only practice controls. Pause or close the window before checking the recording.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --lineup 2 --half-seconds 20 --input-log .\build\slate-run.txt
.\build\practice-replay\captain-match-lab.exe --practice-replay .\build\slate-run.txt
```

The replay command prints the last recorded clock and score. Add `--timeline` to find the tick for a goal, turnover, halftime or full time. If the simulation produces a different state, it reports the first tick that differs.

Use `--resume` to open a recording paused. Press **Space** to continue. By default the window opens at the end of the recording. Use `--at-tick` to open an earlier state, or add `--input-log NEW_FILE` to record a continuation. During pass selection, a red line and an on-screen warning indicate a defender in the selected passing lane. The shot menu warns when the ball carrier is outside scoring range.

```powershell
.\build\practice-replay\captain-match-lab.exe --practice-replay .\build\practice-replay\slate-full-match-121105.txt --at-tick 778 --timeline
.\build\practice-replay\captain-match-window.exe --practice --resume .\build\practice-replay\slate-full-match-121105.txt --at-tick 778 --language ar
```

Use `--watch` to play or seek through a recording. **Space** plays and pauses. **Left** and **Right** jump one second. **Up** and **Down** step one tick. **Page Up** and **Page Down** jump between goals, halftime, the second-half kickoff, full time and rematches. **Home** and **End** jump to the beginning and end. Add `--at-tick` to open at a specific moment.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --watch .\build\practice-replay\slate-20sec-122504.txt --at-tick 2761
```

### Custom matchups

Open an original custom matchup with `--fixture`. Try [Lighthouse versus Orchard](../examples/practice-fixtures/lighthouse-orchard.txt), [Foundry versus Meadow](../examples/practice-fixtures/foundry-meadow.txt), or the eleven-a-side [Breakwater versus Pinecrest](../examples/practice-fixtures/breakwater-pinecrest.txt).

```powershell
.\build\practice-replay\captain-match-window.exe --practice --fixture .\examples\practice-fixtures\lighthouse-orchard.txt --half-seconds 20
```

Copy a sample to create another matchup. Use `CAPTAIN_FIXTURE1` for three players on each side or `CAPTAIN_FIXTURE2 N` to set a team size from 3 through 11. Put each team name on its own line, then list a pair of pitch coordinates for each home player followed by each away player. Each name can use up to 24 printable UTF-8 characters. Try the [Arabic and Japanese team-name example](../examples/practice-fixtures/star-harbor-blue-cloud.txt) with native Windows or the SDL Unicode build. X runs from 2 through 158 and Y from 2 through 94. The kickoff places the first player on the kicking side at the center. The same controls and rules apply to every fixture.

Add `--input-log NEW_FILE` to record the match. A custom recording includes the matchup, so it can be watched or resumed after the fixture file moves. The existing built-in lineup recordings still open.

Use `--fixtures DIRECTORY` to add all fixture files in that folder to the setup screen. The built-in matchups appear first, followed by the imported `.txt` fixtures in filename order.

### Pass challenge

Choose a target under **Pass challenge** in setup, or add `--pass-challenge 2` when opening a match. Complete the target number of passes before halftime. The challenge only counts passes received by your team and keeps the result visible through full time. A rematch resets it.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --fixtures .\examples\practice-fixtures
```

The challenge and its progress are included in recordings. Use the same watch and resume controls to check or continue it.

### Continue a saved match

Start with `--save-directory DIRECTORY` to save Practice Matches as you play. On the next launch, press **Up** from the first setting to select **Saved match**, then **Z** to open the latest match paused. Press **Space** to continue. Confirm any of the other settings to start a new match.

```powershell
.\build\practice-replay\captain-match-window.exe --practice --save-directory .\build\practice-saves
```

Use the same directory each time. Continuing creates a new save from the last complete recorded tick and retains the previous file. The fixture, current position, challenge and statistics are restored from the recorded play. The save files also work with `--watch`.

### Linux practice window

The optional SDL2 client uses the same practice rules. With the SDL2 development package available, build and start it from the repository root.

```bash
cmake -S . -B build/linux-practice -DCAPTAIN_BUILD_SDL_PRACTICE=ON
cmake --build build/linux-practice --target captain-practice-sdl
./build/linux-practice/captain-practice-sdl --setup
./build/linux-practice/captain-practice-sdl --lineup 3 --half-seconds 20
./build/linux-practice/captain-practice-sdl --fixture examples/practice-fixtures/foundry-meadow.txt --half-seconds 20
```

The default SDL build has English placeholder text. To enable Arabic and Japanese, install the PangoCairo development package, `pkg-config`, and fonts that cover Arabic and Japanese. Configure with `-DCAPTAIN_BUILD_SDL_UNICODE=ON` in addition to the SDL practice option. Choose the language in setup or use `--language ar` or `--language ja`. Arabic mirrors the scoreboard and instruction layout.

The SDL window also accepts a gamepad recognized by SDL. Use the D-pad or left stick for movement and menus, the bottom face button (A on an Xbox-style pad) to confirm, the right face button (B) for actions or back, and Start to pause. In the replay viewer, A or Start plays and pauses. The D-pad seeks, and the shoulders jump between match events.

In Local Versus the SDL window assigns the first connected gamepad to Home and the second to Away. Either player can also use their keyboard controls. If one gamepad disconnects, the other keeps its side.

Add `--touch-controls` for on-screen arrows, X, Z and pause. Use a mouse or touch input. In the replay viewer, the double arrows jump between match events. Linux window tests exercised the on-screen buttons with a mouse and tested gamepad input with a virtual controller. Touch-event handling has automated coverage. Phone hardware and physical gamepads remain unverified.

Use `--resume LOG` and optionally `--at-tick TICK` to open a saved recording paused. Add `--input-log NEW_FILE` to a fresh match or a resumed one to record it. Use `--watch LOG` to play or inspect the recording with the same playback keys. `--render-check NEW_FILE.bmp` saves the selected state without opening a window. Keyboard input on an isolated Linux X11 display verified both Quarry passes, full time, rematch and playback navigation.

### Framing for playtests

Add `--aspect 4:3` or `--aspect 16:9` to the Windows or SDL match launch. The Rebirth editor also offers this choice under **View**. These development layouts center the current placeholder pitch and panels inside the requested frame. The input, saves and gameplay operate on the same pitch dimensions in either layout.

### Classic SDL development window

Configure with `-DCAPTAIN_BUILD_SDL_CLASSIC=ON` and build `captain-classic-sdl`. Use the same content files as the Windows launch below. The portable client uses English placeholder labels. Press **Space** to begin or continue, **X** to open a move menu, the arrows to move or aim, and **Z** to confirm.

```sh
./build/linux-practice/captain-classic-sdl "$PACK" --first-match --distance "$DISTANCE" --velocity "$VELOCITY" --aspect 16:9
./build/linux-practice/captain-classic-sdl "$PACK" --resume "$SAVE" --distance "$DISTANCE" --velocity "$VELOCITY"
```

Add `--record NEW_DIRECTORY` to keep the accepted input sequence, unsupported-input diagnostic and matching saves. **F5** saves a checkpoint while recording. The client opens a resumed match paused. Three scripted runs in an actual Ubuntu SDL window used the real timer from kickoff and independently reproduced the matching Windows checkpoints. The space pass and the player 8 route reached clock 96. The direct teammate pass reached the reception stop at clock 148.

### macOS Practice development bundle

On a Mac with Xcode command-line tools, CMake, SDL2, Pango and pkg-config available, configure and build the same SDL client. Provide installed fonts that cover Arabic and Japanese. A Finder launch uses the app's local match-save directory.

```sh
cmake -S . -B build/mac-practice -DCMAKE_BUILD_TYPE=Release -DCAPTAIN_BUILD_SDL_PRACTICE=ON -DCAPTAIN_BUILD_SDL_UNICODE=ON
cmake --build build/mac-practice --target captain-practice-sdl
open build/mac-practice/captain-practice-sdl.app
```

This is a local development bundle. A build and playtest on macOS are pending. [SDL2 macOS build notes](https://wiki.libsdl.org/SDL2/README-macos)

### Android Practice development build

The Android entry point starts the shared SDL Practice match with touch input and saves in the app's private files directory. It selects Arabic when a suitable system font is available. The project needs Java 17, Gradle 8.1.1, SDL2 2.30.11 source and the Android SDK 34, NDK 26.3.11579264 and SDK CMake 3.22.1.

```sh
export SDL2_SOURCE=/path/to/SDL2-2.30.11
gradle -p platforms/android assembleDebug
adb install platforms/android/app/build/outputs/apk/debug/app-debug.apk
```

Java and native text-bridge compilation checks passed on the development machine. APK linking, installation and touch play on Android still need the SDK and a device or emulator. [SDL2 Android build notes](https://wiki.libsdl.org/SDL2/README-android)

## 2026-11-23 verification status

Scripted keyboard controls in the native Windows window moved the ball carrier, made two passes and confirmed Skip for two defenders on a continuous run from kickoff to clock 103. Play stops when the opponent tries its next one-two pass. A separate run from a prepared save displayed Halftime and continued into the second half. Classic full time and its result screen remain unverified. See [the current native checkpoint handoff](CLI_HANDOFF.md#2026-11-23---native-checkpoint-resume-and-the-next-pass).

## 2026-11-18 verification status

Two different opening passes reached another player decision in the Windows window. On the alternate opening, a scripted keyboard run reached two goalkeeper catches and two passes out to player 9. The next stop was player 9 passing at clock 148. The earlier hands-on run stopped during player 4's pass at clock 165. A separate automated route reached halftime at 0-0 and an opponent decision at clock 176 of the second half. Classic full time and its result screen remain unverified. The PowerShell launch command is below.

## 2026-11-17 automated goal-kick boundary

The original-compared automated route reaches a goal kick at clock43 and stops because the goalkeeper's current position was discarded earlier. The latest actual window run stopped at player4's pass, phase339/clock165; subsequent fixes still need a live retry. A complete match remains unverified.

## 2026-11-17 automated continuation to clock48

The original-compared automated route reaches player3's home-area action menu after additional passes and recoveries. The latest actual window run stopped earlier at player4's pass; later fixes still need a live retry. A complete match remains unverified.

## 2026-11-17 automated continuation to clock61

The original-compared automated route returns to player5's home-area action menu after a blocked pass, opponent shot, goalkeeper catch and outlet. The latest actual window run stopped earlier at player4's pass; later fixes still need a live retry. A complete match remains unverified.

## 2026-11-17 automated player5 decision

The original-compared automated route now reaches player5's home-area action menu at clock66. The last actual window run stopped earlier on player4's pass; later fixes need a live retry. A complete match remains unverified.

## 2026-11-17 automated goalkeeper entry

The original-compared automated route reaches an opponent shot and goalkeeper entry at clock85. The latest actual window run stopped earlier at player4's pass; these later fixes still need a live retry. A complete match remains unverified.

## 2026-11-17 automated continuation to opponent21

The original-compared automated route now reaches opponent21 control at clock92 after additional defended passes and opponent decisions. The latest actual window run stopped earlier at player4's pass; these later fixes still need a live retry. A complete match remains unverified.

## 2026-11-17 automated continuation

The latest tested window still stops at player4's pass. Subsequent fixes reach player2 at clock118 in original-compared automated replay, not live window play. The current private `CMJSHOTk` pack includes a byte required by one observed edge-position shot; older packs remain readable.

The captured player4 defender encounter now also covers all 256 values of the second random byte with the first byte and other state held fixed: continued passes, blocks and special interceptions match reconstructed original contact and control checkpoints, with flight coordinates checked on continued passes. This is a controlled scenario, not proof of general match coverage. The reproducible checker is `tools/check_live_player4_followup_random_20261117.py`.

## 2026-11-17 latest live retry

The diagnostic window completed the alternate opening pass, gave player4 possession and opened another action menu. Player4's pass then stopped at phase339, clock165. A bounded fix replays the captured inputs to player3's next menu in automated checks against a constructed original trace, but has not yet been retried in the window. The video is `C:\Users\Wonderment Creatives\Videos\Captain-Majid-live-20261117-alternate-retry.mp4`. A complete match remains unavailable.

## 2026-11-17 latest captured routes

The window has reached a second action menu from kickoff. A later run with a different opening pass target stopped at a player4 possession handoff. Captured versions of both routes now continue in automated original-compared replay; those latest fixes still need a window retry. The recording of the alternate target is `C:\Users\Wonderment Creatives\Videos\Captain-Majid-live-20261117-interception-fix.mp4`.

## 2026-11-17 second-pass retry

A Windows diagnostic run from kickoff completed one pass and reached another player action menu at clock165. Its second pass stopped at a defender comparison. The captured route now reaches another action menu in automated replay after a bounded defender fix; that final fix still needs a live window retry. The recording is `C:\Users\Wonderment Creatives\Videos\Captain-Majid-live-20261117-defender-fix.mp4`. The match is not yet complete.

## 2026-11-17 first-match diagnostic

Normal window input reached phase347/clock170 after a player9 pass; the stopped save, input log and screenshot are under `../Captain-Majid-analysis/window-diagnostic-20261115/live-20261117-phase347-clock170/`. The window was closed and computer control released. The current build repairs that bounded timeout in headless replay and reaches player2's next action menu for two recorded random samples. Two later player2 pass targets then reach opponent12 control in automated, original-compared continuations. The repaired build has **not** been replayed in the window, and a complete match remains unavailable. The launch command below remains the way to try it yourself; unimplemented situations still stop visibly.

## 2026-11-16 recorded first-match route

Earlier Windows playtests reached another decision from kickoff for two pass targets. Automated controlled original/native comparisons now cover the later player10 result-4 target menu and sampled receptions, and the same-cell continuation through a player2 pass at clock9. A native-only continuation stops at clock1; its later behavior needs original comparison. The extended route has not been verified interactively. See `CLI_HANDOFF.md` for scope and evidence.

### Starting the first match

On the development PC, double-click [Play Classic Match.cmd](../Play%20Classic%20Match.cmd) and press **Space**. The launcher opens the first match at 4:3. Use **X** to open a move menu, the arrows to aim and **Z** to confirm. **F5** pauses and saves a checkpoint. **Esc** closes the window and saves your final position.

Double-click [Review Classic Recording.cmd](../Review%20Classic%20Recording.cmd) to open the replay viewer. Choose `inputs.tsv` from a recording folder. **Space** plays and pauses, **Up / Down** step through inputs, **Page Down / Page Up** jump between recorded pass outcomes and interval events, and **Home / End** go to the start or end. The replay follows accepted inputs through the last validated checkpoint. In SDL, use the same content arguments with `captain-classic-sdl PACK --watch RECORDING_DIRECTORY` and the same keys.

Each launch creates a dated folder under `../Captain-Majid-analysis/classic-playtests`. If a move stops the engine, open `stop.bmp` for the game screen and `stop.txt` for the reason. The same folder includes `stop.cmjmatch` and the accepted inputs in `inputs.tsv`. You can also add `--record NEW_DIRECTORY` to a custom Windows Classic launch, including a resumed match or a 16:9 launch.

From PowerShell in the repository root, launch the current Windows build with the private content files. Press **Space** to start. **X** opens the action menu. Use the arrows to choose Pass and aim, then **Z** to confirm.

```powershell
.\build\classic-native-20261128-opponent12return\captain-match-window.exe "F:\Captain-Majid-analysis\field-ai-l-20261121.cmjpack" --first-match --distance "F:\Captain-Majid-analysis\pass-distance-20261109.cmjpdist" --velocity "F:\Captain-Majid-analysis\shot-velocity-20261111.cmjball"
```


This Windows-only window is an early way to inspect and control supported parts of the native runtime. It can start from an explicitly supplied development snapshot or construct the first fixture described below. It is **not a complete playable match or verified original timing**. It uses placeholder graphics, simplified timing/random values and automatic acknowledgements of presentation requests. Unimplemented paths stop visibly with the last valid state intact.

For the bounded first-fixture startup, export a private Y pack using the verified Japanese reference and the traced opponent team ID 3, then provide the private distance and velocity tables:

```powershell
python tools/export_shot_content.py PRIVATE_ROM PRIVATE_Y_PACK --team-id 3 --include-first-match
build/captain-match-window.exe PRIVATE_Y_PACK --first-match --distance PRIVATE_DISTANCE_TABLE --velocity PRIVATE_VELOCITY_TABLE
```

This constructs the original first lineup, level-zero stamina, 0–0 score and opening kickoff without a RAM snapshot. Controlled emulator comparisons cover all five possible kickoff receivers; display and random timing are provisional. Normal play still contains unsupported encounters and is not a full match. Press Space to begin. The default seed is 3, and `--seed N` selects a different provisional sequence.

The W content format adds the original-sourced comparison data for a guarded ordinary pass against one defender. A preconfirmed developer snapshot has shown player7 receiving the pass and opening the next menu; controlled headless tests also cover defender17 interception. Other choices and flight contacts can still stop, and the final full menu-to-interception window run has not been visually verified.

The optional `--include-goal-area-ai` export produces CMJSHOTb and includes the preceding extensions. It supports a bounded opponent goal-area pass through a four-defender flight and a result3 interception by player1; other contact results and most goal-area choices remain unsupported.

The optional `--include-pass-action2` export produces CMJSHOTa for the first fixture. It supports verified nonterminal action-2 choices across multiple selected defenders and a bounded free-target winner route; other action results and multiple flight defenders can still stop.

The newer X format also supplies the original action0 option and comparison data, enabling its guarded nonterminal and interception routes in controlled tests. It does not establish live random or presentation timing.

Ordinary pass flight can now retain an intervening opponent, with selected single-defender result0 and result3 routes compared against controlled original CPU traces. Other arrival outcomes and multiple-defender arrivals can still stop.

Build from the repository root with the already configured Windows CMake environment:

```powershell
cmake --build build --target captain-match-window -j 2
```

If you have a known compatible original control-ready RAM capture, the launcher derives its score, ball fractions and retained action from that capture, writes its temporary session outside the checkout, and opens the window:

```powershell
python tools/launch_development_match.py --ram PRIVATE_READY_RAM --pack PRIVATE_PACK `
  --distance PRIVATE_DISTANCE_TABLE --velocity PRIVATE_VELOCITY_TABLE `
  --private-temp PRIVATE_DIRECTORY
```

The launcher cannot prove that arbitrary RAM was captured at the control-ready boundary: use a checkpoint whose provenance is known. It waits until the window closes before removing its temporary session. All inputs and the temporary directory must be outside the checkout.

Supply private files from outside the checkout. The content pack must contain the appropriate opponent team and optional tables needed by the desired routes. The S format adds conservative gates for supported opponent ordinary shots; R and Q packs remain readable but stop on those decisions. Do not treat the following example values as defaults: `X`, `Y`, `ACTION`, `LEFT`, `RIGHT` and `KICKOFF` are the corresponding known bytes from the same original snapshot, and the seed is an explicitly provisional random seed.

```powershell
.\build\captain-match-window.exe PRIVATE_PACK PRIVATE_SESSION `
  --distance PRIVATE_DISTANCE_TABLE --velocity PRIVATE_VELOCITY_TABLE `
  --seed 1 --ball-fractions X Y --retained-defense-action ACTION `
  --score LEFT RIGHT KICKOFF
```

The optional `--ball-fractions`, `--retained-defense-action` and `--score` arguments must only be provided when their values are actually known. Omit them when unknown: the window shows `?` for an unknown score and the runtime reports missing metadata when a route needs it. Explicit retained action is accepted only at a supported control-ready or unopposed shot boundary. A snapshot already containing a score rejects `--score`. The displayed clock is the runtime's raw clock value, not a promise of regulation minutes.

For a separately prepared **opponent-shot keeper-entry** snapshot, `--home-keeper-y N` may supply the original home keeper's Y high byte from that same RAM capture. This optional value is accepted only in provisional mode at that entry boundary and saved in match checkpoints. Do not infer it from the ball position. In supported constructed cases, an uncontested automatic outlet after a catch reaches teammate control; a selected flight defender stops the runtime. The normal control-ready launcher does not infer the keeper position.

The window begins paused. Press **Space** to run or pause, the **arrow keys** to move or choose, **X** to open the action menu or go back, and **Z** to confirm. Losing window focus pauses play and clears held keys. The current supported attack choices are ordinary shot and pass; the development view identifies other options as unsupported. It renders outfield-player positions, the runtime ball, the pass cursor and available selections; original sprites, animation, sound and live PPU/NMI scheduling are not implemented.

Some opponent cell decisions now continue through an ordinary pass or shot, including one or two nonterminal field-defender attempts on a shot. With a T pack, the home goalkeeper menu accepts ordinary catch and punch choices, and supported goals continue through home kickoff to control. Other decisions, special moves, terminal blocks and redirects, and unsupported goalkeeper save continuations may still stop; this remains a development snapshot rather than a complete match.

`tools/export_shot_content.py ROM PRIVATE_PACK --team-id N --include-cell-shots` creates the optional S pack for explicitly selected opposing team 3..6. `tools/export_pass_distance.py`, `tools/export_ball_velocity.py` and `tools/export_phase_session.py` can create the other private development files from verified local inputs. Preserve original RAM, ROM and derived output outside the Git checkout. The RAM used for a phase-9 export must be an actual compatible control-ready checkpoint, not an arbitrary snapshot.

The window and its input adapter build and automated runtime checks pass on the current Windows machine. Off-screen GDI renders of control and action-menu snapshots were visually inspected, and a launched window appeared as a responding process. A subsequent live Windows playtest verified the window, pause on focus loss, menu and pass targeting controls. A short-tap input defect was fixed and retested; confirming a nearby pass target then stopped at an unsupported session phase. The broader M1 possession milestone, M2 interactive acceptance, fresh startup, many action/outcome routes and a complete match remain unfinished.

### Reopen a native development checkpoint

Use `--resume SAVE` in place of the startup snapshot or `--first-match`. Supply the same content pack, distance table and velocity table as when the match-lab save was written. If an optional table was absent in that save, omit the same option here. The window checks the contents of the files and opens paused. Press **Space** to continue from the saved position.

This example opens player 2 in open play after the space pass. Press Space, then use the arrows to move.

```powershell
$analysis = 'F:\Captain-Majid-analysis'
.\build\rebirth-20261124\captain-match-window.exe "$analysis\field-ai-l-20261121.cmjpack" --resume "$analysis\native-pass-qa-20261123\open-play-before-menu.cmjmatch" --distance "$analysis\pass-distance-20261109.cmjpdist" --velocity "$analysis\shot-velocity-20261111.cmjball"
```

To try the two-defender menu from the November 23 recording, use the same command with `--resume "$analysis\native-pass-qa-20261123\real-timer-clock103-recording\defense-menu.cmjmatch"`. Press Space, then Down and Z for each defender. Press Z again when the window says the defenders are set. Skip is the supported choice in this menu.

## Classic Mode: launchers, command-line options and hotkeys (Windows and SDL)

Every option, key and launcher below was checked against `engine/src/match_window_win32.cpp` (`captain-match-window`), `engine/src/classic_window_sdl.cpp` (`captain-classic-sdl`) and the root `.cmd` files. This is still a development window, not a complete match: see the verification status sections above for what has actually been played.

### One-click launchers (project root)

| Launcher | What it runs |
| --- | --- |
| [Play Classic Match.cmd](../Play%20Classic%20Match.cmd) | `build\task013-msvc-final\captain-match-window.exe` with `field-ai-pipe-20261204.cmjpack`, `--first-match`, the private distance and velocity tables, `--aspect 4:3`, `--save-dir ..\Captain-Majid-analysis\classic-saves` and `--record ..\Captain-Majid-analysis\classic-playtests\match-<timestamp>`. It prints "Missing file" and stops if the executable or a private file is absent. It passes no language option, so the game starts in English; press **F2** to switch. |
| [Review Classic Recording.cmd](../Review%20Classic%20Recording.cmd) | Runs `tools\review_classic_recording.ps1` against the same executable (restart provider `field-ai-n-20261201.cmjpack`). An optional first argument preselects a recording. |
| [Open Creator Studio.cmd](../Open%20Creator%20Studio.cmd) | Creates `build\rebirth-editor-python` if needed, installs `tools\editor-requirements.txt` when PySide6 is missing, then opens `tools\classic_creator_studio.py`. Extra arguments are passed through. |
| [Open Scene Editor.cmd](../Open%20Scene%20Editor.cmd) | Same setup, opens `tools\scene_editor.py` (Rebirth/Cedar Cup scenes). |

### Command line

Both Classic programs take the content pack first and the launch mode second:

```powershell
.\build\task013-msvc-final\captain-match-window.exe PACK --first-match --distance FILE --velocity FILE [options]
.\build\task013-msvc-final\captain-match-window.exe PACK --resume SAVE.cmjmatch [--distance FILE] [--velocity FILE] [options]
.\build\task013-msvc-final\captain-match-window.exe PACK --watch RECORDING_DIRECTORY [--at-sequence N] [options]
.\build\task013-msvc-final\captain-classic-sdl.exe   PACK --first-match --distance FILE --velocity FILE [options]
```

Unknown or repeated options are rejected ("Invalid or repeated option"). Common options:

| Option | Meaning |
| --- | --- |
| `--language en\|ar\|ja` (Windows) / `--lang en\|ar\|ja` (SDL) | Display language. **The two programs spell it differently** and each rejects the other's spelling. The Practice window and `captain-practice-sdl` use `--language`. |
| `--aspect 4:3\|16:9`, `--camera fit\|follow`, `--socd` | Frame shape; whole-pitch or ball-following camera; SOCD handling for opposing directions |
| `--seed N` | Provisional random seed (first match only; 1 to 4294967295; default 3) |
| `--record NEW_DIRECTORY` | Record accepted inputs, checkpoints and any stop diagnostic |
| `--render-check FILE.bmp` | Write one frame to a bitmap without opening a window |
| `--no-audio` | Silent, deterministic audio mixer |
| `--save-dir DIR` | Quick-save slots, the save browser, `keybinds.json` and `audio_settings.json` (needed by **F5**/**F9**/**F10** below) |
| `--mod-pack DIR` | Mod folder (dialogue, triggers, roster, shader, audio, rules, sprites layers) |
| `--restart-provider PACK` | Explicit old-content restart compatibility pack |
| `--audio-pack PATH`, `--story-pack FILE`, `--trigger-pack FILE`, `--sprite-pack JSON`, `--chr-rom FILE` | Individual replacement layers. See [AUDIO_AND_STORY_MODDING_GUIDE.md](AUDIO_AND_STORY_MODDING_GUIDE.md) |
| `--shader NAME`, `--mod-shader NAME` | `crisp_pixel`, `crt_scanlines`, `crt_aperture_grille`, `ntsc_warm`, `lcd_handheld`; a pack-supplied shader |
| `--difficulty NAME` | `original` (the faithful reference setting), `story` or `hard` |
| `--frontend`, `--frontend-stage N` | Title menu (Stage 1 to 34 selector); start on stage N |
| `--help-card`, `--stats-drawer`, `--replay-theater`, `--save-browser`, `--mod-browser`, `--settings-card`, `--tactics-preview`, `--story-preview`, `--campaign-intro` | Open that overlay at launch |
| `--preview-*` (for example `--preview-kickoff`, `--preview-pk-shootout`, `--preview-weather NAME`) | Draw one presentation state for screenshot checks |
| `--renderer`, `--supervisory-port` | Foundation-host options for the rendering back end and the supervisory bridge |
| Windows only | `--original-password TEXT`, `--password-provider PACK`, `--manual-ticks` (externally scheduled QA), `--ball-fractions`, `--retained-defense-action`, `--home-keeper-y`, `--score` (development snapshots) |
| SDL only | `--password-content FILE` |

Self-checks print a JSON report. These four work with no other arguments (verified on both programs, exit 0, `all_checks_passed:true`):

```powershell
.\build\task013-msvc-final\captain-match-window.exe --dub-self-check
.\build\task013-msvc-final\captain-match-window.exe --campaign-self-check
.\build\task013-msvc-final\captain-match-window.exe --ui-layout-self-check
.\build\task013-msvc-final\captain-match-window.exe --self-check-all
```

`--sprite-pack-self-check`, `--audio-pack-self-check`, `--mod-pack-self-check` and `--story-self-check` inspect loaded content, so add them to a normal launch.

**Not available yet:** there are no `--online-host`, `--online-join` or `--online-relay` options and no `captain-online-relay` program. The online library code is described in [ONLINE_MULTIPLAYER_GUIDE.md](ONLINE_MULTIPLAYER_GUIDE.md).

### In-match controls

Movement, menus and confirmation: **Arrows** move or choose, **Z** or **Enter** confirms, **X** or **Backspace** opens the action menu or goes back, **Space** pauses, **Esc** closes. **T** opens tactics and **P** the Classic continue password (both rebindable).

| Key | Action |
| --- | --- |
| **F1** | Keybind and quick-help card. Inside it: Up/Down choose, **Enter** or **R** rebinds (saved to `--save-dir\keybinds.json`), **Del** or **Backspace** resets to defaults, **A** opens the settings card |
| **F2** | Cycle language: English, Arabic (right-to-left), Japanese |
| **F3** | Debug overlay |
| **F4** | Story auto-advance on/off |
| **F5** | With `--save-dir`: quick-save slot 1. While recording (`--record`, as the launcher does): pause and write `checkpoint-N.cmjmatch` instead |
| **F6** | Cycle shader preset. **Shift+F6** cycles the mod pack's custom shader (not under Original rules) |
| **F7** | While a story scene is showing: skip the whole story. Otherwise: toggle the CT2 cinematic overlay. **Shift+F7** previews the story entry scene |
| **F8** | Start or stop the instant-replay rewind of the last moments |
| **F9** | With `--save-dir`: quick-load slot 1. **Shift+F9** (or without a save directory, with a sprite pack loaded) reloads the sprite pack |
| **F10** | Save browser. Up/Down choose, Left/Right switch action, **S** save, **L** load, **Z**/**Enter** confirm, **Del** or **Backspace** delete the selected save (asks again; **Esc** cancels). **Shift+F10** toggles the performance HUD |
| **F11** | Replay Theater (below) |
| **F12** | Live match statistics and campaign progress drawer |
| **M** | Mute or unmute (ignored if you rebound that letter to another action). The state is saved with `--save-dir` |
| **Tab** | During a story scene: dialogue speed 1x, 2x, MAX |
| **Ctrl+V** | Toggle the CT2 cinematic overlay (Windows) |

**Replay Theater (F11):** **Space**, **Z** or **Enter** plays and pauses. **Left/Right** (also `[` `]` or `,` `.`) step one frame. **Up/Page Up** and **Down/Page Down** jump between bookmarks. **J** and **K** jump to the previous and next goal. **Tab** or **R** cycles playback speed. **G** toggles automatic replay after a goal (saved with the audio settings). **E** or **S** exports the highlight clip. **Esc** or **F11** returns to the live match.

Gamepad navigation works in the overlays, and focus loss pauses play. The Windows and SDL hosts share these keys; the Practice window keeps the separate controls described earlier in this document.

### Mods, languages and creators

- **Starter mod kit:** add `--mod-pack examples\classic_mod_kit` (a folder, or an exported archive with checksums, from Creator Studio). It carries trilingual dialogue with choices, trigger rules, player-name and Arabic dub overrides, a retro shader and two sample WAV cues. Scripts cannot change gameplay at `--difficulty original`.
- **Guides:** [AUDIO_AND_STORY_MODDING_GUIDE.md](AUDIO_AND_STORY_MODDING_GUIDE.md) covers per-cue audio overrides, the chiptune synthesizer, the 34-stage story and the Arabic dub workflow. [ONLINE_MULTIPLAYER_GUIDE.md](ONLINE_MULTIPLAYER_GUIDE.md) covers the `CMJNET01` protocol and what is wired.
- **Overlays you may see:** rival introduction with stage badge, starting-lineup scouting, halftime substitutions with freshness tiers, penalty-shootout indicators, live goal log, shot accuracy and milestone badges, post-match XP with the champion ribbon, save-slot status and a mute indicator. These are development presentations with placeholder art.

### Portable release and offline checks

- `python -m tools.package_windows_release --build-dir build/task013-msvc-final --output-dir <NEW_DIR>` assembles a portable Windows folder with SHA-256 verification and excludes private files. The latest staged snapshot lives outside Git in `..\Captain-Majid-analysis\portable-release-20261205-daytime`.
- `python tools/verify_all_offline.py --build-dir build/task013-msvc-final` runs the offline quality gates (build tests, Creator Studio tests, packaging, hygiene audits and the optional 6502 differential suites). `--quick` skips the slow CTest and editor suites.
- `.\.venv\Scripts\python.exe -B -m unittest tools.test_repo_docs_and_audio_integrity -v` checks the starter audio pack, both hosts' acceptance of it, and repository hygiene.
- `.\.venv\Scripts\python.exe tools\audit_cross_platform_safety.py` must report `violations=0`.
