# Audio, story and look-dev modding guide (Classic engine)

How to replace sound, rewrite the story, record an Arabic dub and prepare 1080p look-development art for Captain Tsubasa II Classic, **without touching the ROM or the executable**. Every option name below was checked against the source (`engine/src/classic_window_sdl.cpp`, `engine/src/match_window_win32.cpp`) and, where noted, run against `build/task013-msvc-final` on the development workstation.

> [!IMPORTANT]
> **Read this status table first.** Several newer modules are tested library code that the two game windows do **not** call yet. Only the "wired" rows change what you hear or read today.

| Feature | Where it lives | Game windows use it today? |
| --- | --- | --- |
| Per-cue WAV overrides + built-in synth fallback (`ClassicAudioMixer`, 26 cues) | `classic_agy_audio_mixer.hpp` | **Yes**: `--audio-pack`, `--mod-pack` (audio layer), `--audio-pack-self-check` |
| Story scripts and trigger rules (`--story-pack`, `--trigger-pack`, mod-pack `dialogue`/`events` layers) | `classic_host_story.hpp` | **Yes** |
| Arabic dub tables (`roster_override.json`, `arabic_dub_template.csv`, `--dub-self-check`) | mod kit + Creator Studio | **Yes** (player names/subtitles) |
| 4-channel NES-style chiptune sequencer + host bridge (12 themes, 16 SFX, 6 stingers, crowd) | `classic_chiptune_sequencer.hpp`, `classic_chiptune_host_bridge.hpp` | **No**: core library, unit-tested, WAV preview export only |
| 34-stage trilingual story catalog + story-flow controller | `classic_campaign_story_catalog.hpp`, `classic_story_flow_bridge.hpp` | **No**: core library, unit-tested and audited; not yet driving the windows |
| DaVinci Resolve look-dev kit | `tools/export_resolve_lookdev_kit.py` | Offline art workflow only; output lives **outside Git** |

Nothing in this guide is evidence of original-ROM audio or timing. The built-in sound is an original synthesizer, not a recording or emulation of the game's sound driver.

---

## 1. Run a mod from the command line

Both hosts take the content pack first, then the launch mode, then options:

```powershell
# Windows host (--language)
.\build\task013-msvc-final\captain-match-window.exe "..\Captain-Majid-analysis\field-ai-pipe-20261204.cmjpack" --first-match `
  --distance "..\Captain-Majid-analysis\pass-distance-20261109.cmjpdist" `
  --velocity "..\Captain-Majid-analysis\shot-velocity-20261111.cmjball" `
  --language ar --mod-pack examples\classic_mod_kit

# SDL host (--lang)
.\build\task013-msvc-final\captain-classic-sdl.exe "..\Captain-Majid-analysis\field-ai-pipe-20261204.cmjpack" --first-match `
  --distance "..\Captain-Majid-analysis\pass-distance-20261109.cmjpdist" `
  --velocity "..\Captain-Majid-analysis\shot-velocity-20261111.cmjball" `
  --lang ar --mod-pack examples\classic_mod_kit
```

> [!WARNING]
> **The language option is spelled differently per host.** `captain-match-window` (Windows) takes `--language en|ar|ja`; `captain-classic-sdl` takes `--lang en|ar|ja`. Each rejects the other's spelling as an unknown option. (The Practice window and `captain-practice-sdl` both use `--language`.) Without the option the default is English; `F2` cycles English → Arabic → Japanese in either host.

Options used in this guide (all accepted by both hosts unless noted):

| Option | Meaning |
| --- | --- |
| `--mod-pack DIR` | Load a mod folder with a `manifest.json` (layers: dialogue, events, roster, shader, audio, rules, sprites) |
| `--audio-pack PATH` | Audio pack **directory** or manifest `.json` (see §2) |
| `--story-pack FILE`, `--trigger-pack FILE` | Story scenes / trigger rules without a full mod pack |
| `--sprite-pack JSON`, `--chr-rom FILE` | Sprite pack and CHR data for replaceable graphics |
| `--shader NAME` | `crisp_pixel`, `crt_scanlines`, `crt_aperture_grille`, `ntsc_warm`, `lcd_handheld` (`F6` cycles at run time) |
| `--mod-shader NAME` | A shader supplied by the mod pack |
| `--difficulty NAME` | `original`, `story` or `hard`. `original` is the faithful setting and locks out mod gameplay modifiers |
| `--save-dir DIR` | Folder for quick-saves, the save browser, `keybinds.json` and `audio_settings.json` |
| `--no-audio` | Deterministic silent mixer (also used for render checks) |
| `--frontend`, `--frontend-stage N` | Title menu; stage 1–34 |
| `--story-preview` | Open the entry scene of the loaded story on start |
| `--record DIR`, `--render-check FILE.bmp` | Record inputs, or write a still image without opening a window |

Standalone JSON self-checks (verified on both hosts, exit code 0, `all_checks_passed:true`):

```powershell
.\build\task013-msvc-final\captain-match-window.exe --dub-self-check
.\build\task013-msvc-final\captain-match-window.exe --campaign-self-check
.\build\task013-msvc-final\captain-match-window.exe --ui-layout-self-check
.\build\task013-msvc-final\captain-match-window.exe --self-check-all
```

These four take **no other arguments** (they only run when they are the sole option). `--sprite-pack-self-check`, `--audio-pack-self-check`, `--mod-pack-self-check` and `--story-self-check` need a normal launch (`PACK --first-match ... --audio-pack DIR --audio-pack-self-check`) because they inspect the loaded pack.

### 1.1 Scaffold a new zero-ROM mod pack (`tools/create_classic_mod_kit.py`)

Create a deterministic, zero-ROM starter mod folder (validated by both `tools/classic_mod_validator.py` and `tools/audit_mod_kit_readiness.py`):

```powershell
# Classic 2D starter with starter audio cues
.\.venv\Scripts\python.exe -B tools\create_classic_mod_kit.py `
  --output-dir "$env:TEMP\my_classic_mod" `
  --pack-id custom.classic.starter `
  --profile classic --include-starter-audio --verify

# Rebirth starter (includes hd2d_look_bundle.json + grade_template.cdl)
.\.venv\Scripts\python.exe -B tools\create_classic_mod_kit.py `
  --output-dir "$env:TEMP\my_rebirth_mod" `
  --pack-id custom.rebirth.starter `
  --profile rebirth --hd2d-preset tsubasa_hd2d_night_floodlight --include-starter-audio --verify --json
```

Exact CLI flags for `tools/create_classic_mod_kit.py`:

| Flag | Meaning |
| --- | --- |
| `--output-dir PATH` | Required destination directory (refuses symlinks/reparse points, private trees, and protected repo paths) |
| `--pack-id ID` | Pack identifier in `manifest.json` (default `custom.<profile>.starter`) |
| `--title-en`, `--title-ar`, `--title-ja` | Optional trilingual pack title overrides (Arabic stored in logical RTL order) |
| `--profile classic\|rebirth` | `classic` (default; `rules.json` preset `original`) or `rebirth` (`story` preset + multi-preset shader + HD-2D look bundle) |
| `--hd2d-preset NAME` | Optional HD-2D look bundle preset (`classic_flat`, `tsubasa_hd2d_noon`, `tsubasa_hd2d_night_floodlight`, `tsubasa_hd2d_rain_derby`); `rebirth` defaults to `tsubasa_hd2d_night_floodlight` |
| `--include-starter-audio` | Generate `audio_pack/audio_pack.json` and deterministic 16-bit mono PCM starter WAV cues using verified engine cue ids |
| `--force` | Allow writing into an existing non-empty directory (still rejects symlinks/reparse points) |
| `--verify` | Run `classic_mod_validator` and `audit_mod_kit_readiness` on the scaffolded folder and exit non-zero if not `READY` |
| `--json` | Emit deterministic JSON summary on stdout |

Generated files: `manifest.json`, `story_pack.json` (using verified cues such as `home_possession_bgm` and `victory_result_bgm`), `triggers.json`, `roster_override.json`, `localization.json`, `dub_lines.csv`, `rules.json`, `shader_preset.json`, `README.md`, optional `hd2d_look_bundle.json` + `grade_template.cdl`, and optional `audio_pack/`.

---

## 2. Audio packs: per-cue `.wav` overrides

### 2.1 The 26 cue ids

`ClassicAudioCue` has 10 looping BGM cues and 16 one-shot SFX cues. The manifest key is the cue id exactly as written:

| Kind | Ids |
| --- | --- |
| BGM (10) | `title_theme`, `pre_match_briefing`, `home_possession_bgm`, `away_possession_bgm`, `penalty_area_tension_bgm`, `special_duel_bgm`, `halftime_tactics_bgm`, `victory_result_bgm`, `defeat_result_bgm`, `penalty_shootout_bgm` |
| SFX (16) | `menu_cursor`, `menu_confirm`, `menu_cancel`, `referee_whistle_short`, `referee_whistle_long`, `ball_kick_pass`, `ball_kick_shot`, `special_shot_charge`, `special_shot_roar`, `tackle_impact`, `player_blow_away`, `keeper_catch`, `keeper_punch`, `goal_post_clang`, `crowd_goal_cheer`, `text_typewriter_blip` |

Any cue you do not list keeps the built-in synthesizer sound (`ClassicAudioSourceKind::builtin_apu_synth`); a listed cue plays your file (`external_wav`).

### 2.2 The manifest

The starter kit's [`audio_pack/audio_manifest.json`](../examples/classic_mod_kit/audio_pack/audio_manifest.json):

```json
{
  "format_version": 1,
  "pack_name": "Classic Starter Kit Audio",
  "track_overrides": {
    "text_typewriter_blip": { "path": "blip.wav" },
    "referee_whistle_short": { "path": "whistle.wav" }
  }
}
```

Rules enforced by `parse_audio_pack_manifest_json` (a violation rejects the **whole** pack and leaves the previous audio untouched):

- `format_version` must be `1`; `track_overrides` is required. Allowed top-level keys: `format_version`, `pack_name`, `author`, `description`, `track_overrides`. Anything else is an error.
- Each entry needs `path`. Optional: `loop_start_sample`, `loop_end_sample` (must be greater than `loop_start_sample`), `gain_db` (finite). Unknown keys, unknown cue ids and duplicate cues are errors.
- Passing a **directory** to `--audio-pack` looks for `audio_pack.json`, then `audio_manifest.json`, then `manifest.json` in it.
- `path` is relative to the pack folder and cannot contain `..`, drive letters, a leading slash or backslash, control bytes, or a symlink that leaves the pack (`resolve_safe_pack_relative_path`).
- Accepted audio: RIFF WAVE, PCM 8-bit unsigned, PCM 16-bit, or 32-bit IEEE float; mono or stereo; up to 128 MiB per file. The manifest is limited to 4 MiB. BGM files loop (set loop points for an intro + loop); SFX are one-shots.

### 2.3 Workflow

1. Copy `examples/classic_mod_kit/audio_pack` and add your `.wav` files.
2. List each cue in `track_overrides`.
3. Check it: `... PACK --first-match --distance D --velocity V --audio-pack path\to\pack --audio-pack-self-check` (or `--self-check-all`) and fix any error it names.
4. Listen: launch with `--audio-pack path\to\pack`, or put the folder under a mod pack and reference it in `manifest.json` `layers.audio` (the starter kit uses `"audio": "audio_pack/audio_manifest.json"`).
5. Pack-level tests: `python -B -m unittest tools.test_repo_docs_and_audio_integrity -v` checks the starter pack's WAV headers and that both hosts accept it in English and Arabic.

`M` mutes and un-mutes in play. `F1` then `A` opens the audio/game settings card; settings persist to `--save-dir\audio_settings.json`. [`tools/classic_audio_previewer.py`](../tools/classic_audio_previewer.py) and the Creator Studio audio tab preview slots offline.

---

## 3. The 4-channel NES-style chiptune synthesizer (core library)

`ClassicChiptuneSequencer` (`captain` namespace) is a deterministic, allocation-free synthesizer modelled on the four NES APU voices: **Pulse 1, Pulse 2, Triangle and an LFSR Noise** channel (`ChiptuneChannelMask`: 1, 2, 4, 8). Pulse duty is selectable (`ChiptunePulseDuty`: 12.5/25/50/75 %). Output is mono 16-bit PCM at 44100 Hz with every sample clamped to ±32767.

| Content | Count | Ids |
| --- | --- | --- |
| BGM themes (`ClassicChiptuneTheme`) | 12 | `title_theme`, `password_menu`, `sao_paulo_match`, `japan_youth_match`, `world_youth_match`, `brazil_final_match`, `rival_duel_tension`, `special_shot_climax`, `halftime_tactics`, `victory_fanfare`, `defeat_reflect`, `penalty_shootout` |
| SFX (`ClassicChiptuneSfxCue`, up to 8 voices) | 16 | `cursor`, `confirm`, `cancel`, `whistle_short`, `whistle_long`, `dribble`, `pass`, `tackle_clash`, `special_charge`, `shot_launch`, `keeper_catch`, `keeper_dive`, `goal_roar`, `post_clang`, `trophy_fanfare`, `menu_error` |
| Stingers (`ClassicChiptuneStinger`) | 6 | `goal_sting`, `whistle_break`, `level_up_jingle`, `stage_clear_chime`, `password_valid_chime`, `rival_intro_sting` |
| Crowd envelopes (`ClassicCrowdEnvelopeKind`) | 5 + off | `idle_murmur`, `kickoff_buzz`, `near_shot_gasp`, `goal_swell`, `penalty_tension` |

Highlights: equal-power `crossfade_to`, timed ducking (`trigger_duck_envelope`), an urgency tempo ramp (`trigger_urgency_ramp`, default target 4710/4096 ≈ 1.15×), pause-with-fade, per-channel mute/solo, and a stage- and phase-aware **music director** (`select_classic_bgm_theme_for_context`, stage 1–34 with `ClassicBgmMatchPhase`).

`ClassicChiptuneHostBridge` sits between match state and the sequencer: `sync_simulation_state(ClassicHostAudioFrameInput)` each frame, `dispatch_event(ClassicHostAudioEventKind)` for the 22 gameplay/UI cues, five independent 0–100 % mixers (master, BGM, SFX, crowd, stinger) and `export_status_json`.

### Custom-pack precedence in this module

If a custom WAV/OGG exists for a theme, the synthesized BGM yields to it (`should_use_custom_pack_bgm`, `resolve_bgm_playback_source`) while SFX, crowd and stingers keep playing. `parse_custom_pack_bgm_cue_name` maps these names to themes: `bgm_title`, `bgm_password`, `bgm_sao_paulo`, `bgm_japan_youth`, `bgm_world_youth`, `bgm_brazil_final`, `bgm_rival_duel`, `bgm_special_shot`, `bgm_halftime`, `bgm_victory`, `bgm_defeat`, `bgm_penalty`.

> [!NOTE]
> Those `bgm_*` names are **not** the manifest cue ids of §2. Today's `audio_manifest.json` uses only the 26 `ClassicAudioCue` ids. The two vocabularies will have to be reconciled when the sequencer is connected to the game windows; until then, write packs with the §2 ids.

### Hear it today

Export preview WAVs outside the repository (uses the prebuilt test binary, or compiles one):

```powershell
.\.venv\Scripts\python.exe -B tools\export_chiptune_preview_wavs.py --out-dir "$env:TEMP\chiptune-preview" `
  --binary build\task013-msvc-final\classic-chiptune-sequencer-tests.exe
```

The script re-reads every WAV header and reports peak, RMS and a 64-bit FNV-1a digest. The last run exported 18 files with 18 distinct digests.

---

## 4. Story: scripts, triggers and the 34-stage catalog

### 4.1 What the windows load today: `story_pack.json` + `triggers.json`

`--story-pack` / `--trigger-pack` (or the mod pack's `dialogue` / `events` layers) use the starter kit's scene schema. The shape of [`story_pack.json`](../examples/classic_mod_kit/story_pack.json):

```text
format_version, script_id, entry_scene_id
scenes[]: scene_id, background_key, default_bgm_cue, provenance, skippable
  lines[]: left_portrait / right_portrait {portrait_id, expression, mirror_horizontal},
           active_slot, speaker {en,ar,ja}, body {en,ar,ja},
           choices[]: choice_id, label {en,ar,ja}, next_scene_id
```

and [`triggers.json`](../examples/classic_mod_kit/triggers.json): `rules[]` of `{rule_id, priority, fire_policy, when:{kind:"match_event", event:"kickoff"|"halftime"|...}, then:[{kind:"play_cutscene", scene_id, pause_clock}]}`.

In play: `Z`/`Enter` advance or confirm, `X`/`Backspace` skip the scene, `Tab` cycles dialogue speed (1x / 2x / MAX), `F4` toggles auto-advance, **`F7` skips the whole story while one is on screen**, `Shift+F7` previews the entry scene, and arrows pick choices. (Outside a story, plain `F7` toggles the CT2 cinematic overlay.) Launch with `--story-preview` to open the entry scene at start.

Keep every text field trilingual (`en`, `ar`, `ja`). Arabic is stored logically (typed in reading order); the engine shapes it and mirrors the layout. Do not insert visual-order or presentation-form text by hand.

### 4.2 The 34-stage trilingual catalog (core library)

`classic_campaign_story_catalog()` holds the complete vanilla story in **English, Arabic (RTL) and Japanese**:

- **34 stages** (`kMinCampaignStoryStage`..`kMaxCampaignStoryStage`), opponent team id = stage + 2, in three arcs (`CampaignStoryArc`): `sao_paulo` stages 1–6, `japan_youth` 7–15, `world_youth` 16–34.
- **8 beats per stage** (`kBeatsPerCampaignStage`): `pre_match`, `halftime` ×3 (`leading`/`tied`/`trailing`), `rival_showdown`, `post_match` ×3 (`victory`/`narrow_win`/`defeat_retry`) via `resolve_story_score_condition`. 34 × 8 = 272 beats.
- A rival special-move caption per stage (`CampaignRivalSpecialCue`), a halftime tactical hint and a next-stage teaser.
- **8 milestone scenes** (stages 1, 6, 7, 15, 16, 25, 33, 34; `kTotalMilestoneScenes`); arc-ending epilogues at stages 6, 15 and 34.
- Six portrait expressions: `neutral`, `determined`, `shocked`, `shouting`, `smiling`, `exhausted`.
- Text budgets in display columns (CJK counts 2, bidi controls count 0): beat 132, special cue 72, title 64; dwell 90–360 frames at 60 Hz.

Overrides (`parse_campaign_story_override_json`) accept `{"overrides":[{beat_id, stage, kind, score_condition, speaker_name, bgm_theme, sfx_cue, dwell_frames, text:{en,ar,ja}, ...}]}` or the `{"scenes":[{"scene_id", "lines":[...]}]}` form. **Any field you omit or leave empty falls back to the built-in text**, so a pack can change one line. `export_mod_kit_story_template_json(first, last)` writes a starter file for a stage range, and `ClassicStoryFlowController` (`attach_custom_story_pack_json`, `begin_stage`, `trigger_halftime`, `trigger_rival_showdown`, `trigger_post_match`, `select_choice`) plays it with Next Stage / Review Tactics / View Campaign Password / Retry Match choices and a POD save snapshot.

Audit the catalog (verified: `PASS: 34/34 stages, 272 conditional beats (8/stage), 34 rival special cues, 8 milestone scenes ... 0 errors`):

```powershell
.\.venv\Scripts\python.exe -B tools\audit_campaign_story_34_stages.py --exe build\task013-msvc-final\classic-campaign-story-catalog-tests.exe
```

The audit checks UTF-8 validity, Arabic/Japanese script presence, balanced Arabic directional isolates, expression values, audio ids, dwell ranges and the column budgets above.

> [!NOTE]
> The catalog and flow controller are not yet connected to `captain-match-window` / `captain-classic-sdl`; a `--story-pack` file in the §4.2 override form is parsed and tested by the core module, but the windows still read the §4.1 scene format. Treat §4.2 as the authoring format the windows are heading toward.

---

## 5. Arabic dub workflow

Files in `examples/classic_mod_kit/`:

| File | Columns / content |
| --- | --- |
| `arabic_dub_template.csv` | 63 player/actor rows: `type_id, role_hint, english, japanese, current_arabic_default, human_arabic_dub, notes` (UTF-8 with BOM) |
| `arabic_moves_and_ui_review.csv` | Special moves and UI strings: `id, category, english, japanese, current_arabic_draft, human_approved_arabic_dub, notes` |
| `roster_override.json` | `players[]` of `{actor_id, display_name:{en,ar,ja}, base_guts}` |
| `story_pack.json` | Dialogue with an `ar` field per line |

Steps:

1. Review the transliterated defaults in `current_arabic_default` / `current_arabic_draft` with a native speaker.
2. Write approved text in `human_arabic_dub` (actors) or `human_approved_arabic_dub` (moves/UI). **A blank cell means "keep the default"**: only non-empty cells are applied.
3. In Creator Studio (`Open Creator Studio.cmd`) export the approved rows. `export_approved_arabic_dub_overrides` rewrites the pack's `story_pack.json` and `roster_override.json`, makes a backup first (`create_backup=True`), and adds the `roster` layer to `manifest.json` if it is missing. `analyze_arabic_dub_readiness` reports approved / default / pending counts and flags duplicates or corruption.
4. Verify with the game's own check: `captain-match-window.exe --dub-self-check`. The vanilla run reports `actor_dub_slot_count` 63, `subtitle_line_count` 76 with 76 English, 76 Arabic and 76 Japanese subtitles, `ar_rtl_shaped_subtitles` 76, `missing_actor_dub_count` 0 and `all_checks_passed` true. With a mod, `--mod-pack DIR --dub-self-check` needs a full launch (§1) so the pack is loaded; look for `overridden_ar_dub_names` and `missing_wav_file_count`.
5. Play with `--language ar` (Windows) or `--lang ar` (SDL) and check right-to-left layout on the dialogue box, scoreboard and menus. `F2` switches language live.

Voice recordings (a spoken dub) are ordinary §2 WAV overrides on the cues you choose. This build has no per-line voice-over system; spoken lines would need new engine work.

---

## 6. 1080p DaVinci Resolve look-dev workflow

This is an **offline art workflow** for exploring a "HD-2D" look from the original sprites. It does not run inside the game.

> [!IMPORTANT]
> **The kit is stored outside Git.** It is generated from the original NES CHR-ROM and local CT2 sprite sheets, so it must stay out of the repository (like ROMs and packs). By convention the output goes to `..\Captain-Majid-analysis\resolve_lookdev_kit`; WORK_LOG records a private backup. I did not find a generated copy in the `..\Captain-Majid-analysis` folder next to this checkout when writing this guide. Regenerate it with the command below. The exporter itself refuses an output folder inside the Git checkout (`ensure_output_outside_repo`), but **never commit the result or move it into the repository**, and do not redistribute the generated plates.

Generate it from the repository root:

```powershell
.\.venv\Scripts\python.exe tools\export_resolve_lookdev_kit.py --output ..\Captain-Majid-analysis\resolve_lookdev_kit
# optional: --rom <iNES file> --sprites-dir <folder of CT2 sheet PNGs> --scales 1,4,8 --plate-width 1920 --plate-height 1080
```

`--output` is required. The exporter reads only local files and produces no synthetic art. The folders it writes (from its generated `README_RESOLVE_LOOKDEV.txt`):

| Folder | Contents |
| --- | --- |
| `01_chr_raw_banks/` | Raw 8×8 tile banks from the CHR-ROM |
| `02_alpha_sheets/` | CT2 sprite sheets chroma-keyed to transparent PNG at 1×, 4× and 8× |
| `03_sliced_cutouts/` | Individual sprites sorted by category (credit and note regions on the sheets are excluded) |
| `04_resolve_1080p_plates/` | 1920×1080 transparent plates for Resolve tracks: **V1** backgrounds/stadium/net, **V2** player and keeper frames, **V3** ball and special-shot close-ups, **V4** character portraits |
| `05_game_data_json/` | `hd2d_camera_ranges.json`, `classic_kit_keys.json` and the README |

### Taking a look back into the engine

`05_game_data_json/hd2d_camera_ranges.json` lists the real engine limits (`presentation_ecs.hpp`) so a Resolve experiment can be reproduced in the game:

| Parameter | Range | Default |
| --- | --- | --- |
| `pitch_tilt_deg` | 0–45 | 0 (strict 2D identity) |
| `fov_deg` | 20–75 | 45 |
| `camera_height` | 60–400 | 180 |
| `dof_focal_distance` | 50–500 | 180 |
| `dof_strength`, `horizon_fog_density`, `ground_shadow_strength` | 0–1 | 0 |
| `morph_frames` | 0–300 at 60 fps | 0 |

It also lists the 10 animation slots (`idle`, `run`, `dribble`, `shoot`, `pass`, `tackle`, `block`, `intercept`, `stunned`, `celebrate`) and the six portrait expressions shared with the story catalog. `classic_kit_keys.json` holds the Classic jersey, shorts, sock and keeper colour keys and points to `tools/classic_asset_pack_builder.py`, which packages sprite/audio/character manifests (`sprite_pack.json`, `audio_pack.json`, `character_assets.json`, `mod_manifest.json`, `SHA256SUMS`).

Typical loop:

1. Import `04_resolve_1080p_plates` into Resolve, one folder per track V1–V4 (or Fusion 3D layers).
2. Grade, add depth of field, fog and ground shadow, and decide the camera tilt and FOV.
3. Write the chosen values in the ranges above; set them in Creator Studio's HD-2D camera controls (recorded in WORK_LOG, Gates 42–45) and use `--render-check FILE.bmp` to capture a comparable still.
4. Ship your final art as a sprite pack (`--sprite-pack`, with `--chr-rom` if needed), built outside Git with `tools/classic_asset_pack_builder.py`.

Classic Mode at Original difficulty keeps the faithful 2D presentation; look-dev results belong to the optional enhancement layer.

### Exporting HD-2D CDL/CC grade packs (`tools/export_resolve_hd2d_grade_pack.py`)

To export DaVinci Resolve ASC CDL (`.cdl`), ColorCorrection (`.cc`), and optional Look-Dev JSON files for the engine's built-in HD-2D look presets outside the Git checkout:

```powershell
.\.venv\Scripts\python.exe -B tools\export_resolve_hd2d_grade_pack.py `
  --output-dir "..\Captain-Majid-analysis\resolve_hd2d_grades" `
  --include-lookdev --verify-roundtrip
```

Exact CLI flags for `tools/export_resolve_hd2d_grade_pack.py`:

| Flag | Meaning |
| --- | --- |
| `--output-dir PATH` | Destination outside the Git checkout (default `..\Captain-Majid-analysis\resolve_hd2d_grades`) |
| `--preset NAME` | Export a specific preset (`classic_flat`, `tsubasa_hd2d_noon`, `tsubasa_hd2d_night_floodlight`, `tsubasa_hd2d_rain_derby`); repeatable; defaults to all named presets |
| `--include-lookdev` | Also write `<preset>.lookdev.json` alongside `<preset>.cdl`, `<preset>.cc`, and `README_RESOLVE_IMPORT.txt` |
| `--verify-roundtrip` | Re-import every generated `.cdl`/`.cc` through `tools/resolve_hd2d_look_bridge.py` and verify lossless colour-grade round-trip |
| `--force` | Overwrite existing files in `--output-dir` |

Re-importing a graded CDL back into an engine `hd2d_look_bundle`:

```powershell
.\.venv\Scripts\python.exe -m tools.resolve_hd2d_look_bridge from-resolve "..\Captain-Majid-analysis\resolve_hd2d_grades\tsubasa_hd2d_noon.cdl" --name my_look --output "$env:TEMP\my_look.json"
```

---

## 7. Checks to run before sharing a mod

| Check | Command |
| --- | --- |
| Whole-pack validator and privacy gate | `.\.venv\Scripts\python.exe -B tools\classic_mod_validator.py examples\classic_mod_kit` (exit 0 valid, 1 invalid, 2 usage error; optional `--report FILE` outside the pack) |
| Full mod-kit readiness audit | `.\.venv\Scripts\python.exe -B tools\audit_mod_kit_readiness.py --mod-dir examples\classic_mod_kit` (flags: `--json`, `--verbose`, `--skip-release-gate`) |
| Audio pack + docs integrity | `.\.venv\Scripts\python.exe -B -m unittest tools.test_repo_docs_and_audio_integrity -v` |
| Built-in checks | `captain-match-window.exe --self-check-all` |
| Story catalog audit | `tools\audit_campaign_story_34_stages.py` (§4.2) |
| Repo hygiene | `.\.venv\Scripts\python.exe tools\audit_cross_platform_safety.py` (expects `violations=0`) |

Never commit ROMs, patches, derived packs, recordings or Resolve output. Keep them in `..\Captain-Majid-analysis` (see `AGENTS.md`).
