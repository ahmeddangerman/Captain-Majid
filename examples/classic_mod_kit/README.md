# Classic Starter Mod Kit (`--mod-pack`)

Zero-ROM template showing how to customize dialogue (English, Arabic RTL, Japanese), match event triggers, player names / Arabic dub override tables, retro shaders, and WAV audio cues without modifying executables or private ROMs.

## Quick Launch (Windows)

```bat
build\task013-msvc-final\captain-match-window.exe ^
  ..\Captain-Majid-analysis\field-ai-pipe-20261204.cmjpack ^
  --first-match ^
  --distance ..\Captain-Majid-analysis\pass-distance-20261109.cmjpdist ^
  --velocity ..\Captain-Majid-analysis\shot-velocity-20261111.cmjball ^
  --language ar ^
  --mod-pack examples\classic_mod_kit
```

- Swap Arabic player names cleanly by editing `roster_override.json` (`actor_id` -> `display_name.ar`).
- Swap dialogue / story choices in `story_pack.json` and trigger timing in `triggers.json`.
- Author bundles visually using **Open Creator Studio.cmd**.
