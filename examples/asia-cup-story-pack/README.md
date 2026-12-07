# Asian Cup Expansion Story Pack

Zero-ROM single-player tournament expansion pack for Classic & Rebirth modes.

## Contents

- `manifest.json`: Pack metadata (`expansion.asia-cup.story-pack`, trilingual EN/AR(RTL)/JA).
- `story_pack.json`: Multi-stage Asian Cup story flow covering opening briefing, group fixtures (Saudi Arabia / Thailand), semifinal vs China (Xiao Junguang's Recoil Cannon), final vs South Korea (Cha In-cheon), and champion epilogue.
- `triggers.json`: Event trigger graph binding kickoff, halftime, shot, keeper duel, and fulltime beats to Asian Cup cutscenes.
- `scripts.json`: Halftime tactical hooks (`on_kickoff`, `on_halftime`, `on_goal`) respecting Original mode lockout (`difficulty_id != 0`).
- `boss_events.json`: Optional Rebirth Boss-Moment triggers, lighting keyframes, pitch zones, and particle emitters.
- `roster_override.json`: Trilingual player & rival names (`Tsubasa`, `Misaki`, `Hyuga`, `Misugi`, `Wakabayashi`, `Owairan`, `Xiao`, `Cha`).
- `rules.json` / `shader_preset.json`: Story difficulty preset and warm CRT/HD-2D look preset.

## Validation

```powershell
.\.venv\Scripts\python.exe tools\classic_mod_validator.py examples\asia-cup-story-pack
.\.venv\Scripts\python.exe tools\audit_mod_kit_readiness.py --mod-dir examples\asia-cup-story-pack --json
.\.venv\Scripts\python.exe tools\test_asia_cup_story_pack.py
```
