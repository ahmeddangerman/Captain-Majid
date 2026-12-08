# HD-2D Look-Dev Toybox Guide

The **HD-2D Look-Dev Toybox** (`tools/hd2d_lookdev_toybox.py` + `captain-hd2d-toybox.exe`) is an isolated, zero-ROM sandbox for tuning camera framing, optical depth of field, grounded shadows, lighting moods, custom GLSL 3.30 shaders, and DaVinci Resolve color grades without modifying Classic simulation state.

> **Repo & Privacy Boundary:** Save all look JSON presets, `.cube` LUTs, `.cdl` files, `.frag` shaders, stills, Look Packs, Resolve bundles, contact sheets, and image sequences **outside** the Git repository. Never store ROMs, `.cmjpack`, `.cmjpdist`, or `.cmjball` files inside the portable release or repository.

---

## 1. Launching & Creator Studio Bridge

- **Portable Windows Release (One-Click):**
  Double-click **`Open HD-2D Look-Dev Toybox.cmd`** in the portable folder.
  It checks for a local Python environment with `PySide6` (`rebirth-editor-python`, `.venv`, `py -3`, or `python`) and launches the deck with `--build-dir "%~dp0."`.
  If Python + `PySide6` is not installed, it prints installation instructions and runs `captain-hd2d-toybox.exe --self-check` as an offline native verification fallback.
- **Bidirectional Creator Studio Bridge:**
  Open **`Open Creator Studio.cmd`**, click **`Open HD-2D Look-Dev Toybox...`** to open the Toybox seeded from the active Studio HD-2D Look Preset, tune your look, save the preset JSON (`captain.hd2d.toybox_look.v1`) outside the repository, and click **`Import Toybox Look...`** in Creator Studio to bring the tuned look back onto Studio controls (or push live via JSON-RPC).
- **From CLI / Source Checkout:**
  ```powershell
  .\build\rebirth-editor-python\Scripts\python.exe -B tools\hd2d_lookdev_toybox.py --build-dir build\task013-msvc-final
  ```
  Optional Python launcher flags: `--scene dribble|duel_clash|special_shot|ball_flight|keeper_save|goal_celebration|penalty_kick|story_cutscene`, `--stage 1..34`, `--chr-rom FILE.nes`, `--sprite-pack DIR|sprite_pack.json`, `--live-scene-snapshot SNAP.json`, `--headless-smoke`:
  ```powershell
  .\build\rebirth-editor-python\Scripts\python.exe -B tools\hd2d_lookdev_toybox.py --build-dir build\w\rel --scene special_shot --stage 7 --headless-smoke
  ```
- **Native CLI (`captain-hd2d-toybox.exe`):**
  - **Inspection & Self-Check:** `--self-check` (includes `resolve_bundle_ok`), `--print-default-json`, `--print-synth-presets`, `--print-scenes`, `--print-weather-moods`, `--print-synth-lut-json`, `--help`.
  - **Render & Scene Controls:** `--render-bmp OUT.bmp`, `--look A.json`, `--look-b B.json`, `--lut FILE.cube`, `--custom-glsl FILE.frag`, `--compare slot_a|slot_b|classic_original|split_wipe|depth_map|side_by_side`, `--scene dribble|duel_clash|special_shot|ball_flight|keeper_save|goal_celebration|penalty_kick|story_cutscene`, `--stage 1..34`, `--chr-rom FILE.nes`, `--sprite-pack DIR|sprite_pack.json`, `--live-scene-snapshot SNAP.json`, `--no-auto-discover`, `--split-ratio 0.5`, `--backend auto|cpu|gl33`, `--pick-focus-uv U V`, `--trigger-burst dust|spark|rain|snow`, `--pixel-grid`, `--frame N`, `--width W`, `--height H`, `--sprite-rgba SLOT W H RAW_BIN`, `--repo-root DIR`.
  - **Phase 1.6 3D `.cube` LUT Synth:** `--synth-lut-preset classic_neutral|stadium_golden_hour|championship_night|cool_drizzle|retro_crt_warm`, `--synth-lut-size 17|33`, `--synth-lut-title TITLE`, `--synth-lut-lift R G B`, `--synth-lut-gamma R G B`, `--synth-lut-gain R G B`, `--synth-lut-contrast C`, `--synth-lut-saturation S`, `--synth-lut-warmth W`, `--synth-lut-rolloff R`, `--synth-lut-apply`, `--export-cube OUT.cube`.
  - **Phase 1.8 Weather / Time-of-Day & Look Packs:** `--weather-mood afternoon|sunset|night|rain|snow`, `--export-look-pack DIR`, `--import-look-pack DIR`.
  - **Phase 1.9 Camera Sweep & 5-Mood Matrix:** `--export-camera-sweep DIR` (`--sweep-frames 1..60`, `--sweep-fps FPS`, `--sweep-start-tilt` / `--sweep-end-tilt`, `--sweep-start-fov` / `--sweep-end-fov`, `--sweep-start-height` / `--sweep-end-height`, `--sweep-start-zoom` / `--sweep-end-zoom`, `--sweep-start-focal` / `--sweep-end-focal`, `--sweep-start-dof` / `--sweep-end-dof`, `--sweep-start-bloom` / `--sweep-end-bloom`), `--export-mood-matrix DIR`.
  - **Phase 2.0 DaVinci Resolve Reference Bundle:** `--export-resolve-bundle DIR` (exports `classic_ref.bmp`, `hd2d_ref.bmp`, `depth_ref.bmp`, `look.cube`, `look.cdl`, `camera_sweep.json`, `resolve_import_guide.txt`, `resolve_bundle.json` strictly outside Git).

---

## 2. Viewport, Shortcuts & Controls (Phases 0–2.0)

- **View Modes & Shortcuts:**
  - `1`: `slot_a` (Look A)
  - `2`: `slot_b` (Look B)
  - `3`: `classic_original` (unprocessed 2D Classic baseline)
  - `4`: `split_wipe` (interactive split between **CLASSIC** and **HD-2D**)
  - `5`: `depth_map` (Phase 1.3 Optical DoF depth-zone heatmap)
  - `6`: `side_by_side` (Phase 1.5 **Classic | HD-2D** side-by-side comparison viewport with centered half-pitch framing and 2px divider)
  - `Space`: Play / Pause frame animation (`Animate`)
  - `Ctrl+Z` / `Ctrl+Y`: **Undo / Redo** (32-step look history stack)
- **8 Match & Cutscene Showcase Camera Scenes (`F1`–`F8`):**
  - Use the **`Scene:`** selector in the top toolbar, quick hotkeys **`F1`–`F8`**, or CLI `--scene <name>` (`--print-scenes` lists all metadata as JSON) to inspect how 2D billboarded sprites inside the 3D perspective environment, DoF, floodlights, grounded shadows, `.cube` LUTs, `side_by_side`, and `depth_map` respond across 8 authentic CT2 situations:
    - `F1` — **`dribble`** (*Midfield Dribble*): Broadcast midfield camera with striker, trailing ball, and closing defender.
    - `F2` — **`duel_clash`** (*Midfield Duel Clash*): Tight low-angle 1v1 confrontation with radial clash energy rays and a deep sweeper silhouette for DoF contrast.
    - `F3` — **`special_shot`** (*Special Shot Wind-Up*): Penalty-arc shot framing with elevated blazing ball + special-shot FX + multi-node trail toward the right goal.
    - `F4` — **`ball_flight`** (*Ball Flight Arc*): High-arcing aerial pass / lofted shot across the pitch with airborne elevation and ground shadow separation.
    - `F5` — **`keeper_save`** (*Keeper Save Dive*): Goal-mouth framing with diving goalkeeper, incoming shot ball + turf shadow separation, and near-foreground striker silhouette.
    - `F6` — **`goal_celebration`** (*Goal Net Celebration*): Rippling goal net, leaping striker celebration, stunned opponent, and stadium floodlight confetti sweep.
    - `F7` — **`penalty_kick`** (*Penalty Kick Standoff*): Tense spot standoff facing goalkeeper and 3D goal net.
    - `F8` — **`story_cutscene`** (*Story Cutscene Portraits*): Dramatic face-off framing with dual foreground DoF-exempt hero & rival portraits.
- **Authentic CT2 Graphics, Stage 1..34 Kits & Live Scene Capture:**
  - The Toybox integrates `ClassicSpritePackRenderer`, `classic_chr_catalog`, and `discover_local_classic_graphics_sources(...)` to bake authentic CT2 sprites, tiles, crowd/cutscene backdrops, and special-shot FX while preserving a zero-ROM deterministic fallback for offline CI and strict zero-heap-allocation rendering.
  - Pick **Stage Kit (`1..34`)** (or pass `--stage 1..34`) to apply authentic team & rival palette kits and rival story portraits.
  - Load explicit `.nes` CHR ROMs (`Load CHR ROM (.nes)...` / `--chr-rom`) or `sprite_pack.json` packs (`Load Sprite Pack...` / `--sprite-pack`), or click **`Auto-Discover Local`** to inspect local `Captain-Majid-analysis` assets automatically.
  - Click **`Capture Live Frame from Game / Recording`** (or pass `--live-scene-snapshot <json>`) to pull live telemetry from a running host (`127.0.0.1:47820` `get_telemetry`) or open a snapshot/recording JSON (`captain.hd2d.toybox_live_snapshot.v1`), applying its scene, stage, camera, and actor coordinates into the Toybox preview.
- **Viewport Mouse Controls:**
  - **Split-Wipe Drag:** Left-drag directly across the preview viewport (or move `Split Wipe`) when in `split_wipe` mode. Double-click the viewport to reset `Zoom` (`Fit`) and `Split Wipe` (`50%`).
  - **Camera Drag:** Right-drag (or `Alt + Left-drag`) adjusts camera `Tilt (deg)` and `Height` (`Shift` locks height-only).
  - **DoF Wheel Scrub:** Mouse wheel scrubs DoF `Focal Distance` (`Shift` coarse `0.08`, default `0.04`, `Ctrl` fine `0.02`).
  - **Click-to-Focus:** `Shift + Left-click` anywhere on the preview (or enable **`Pick Focus on Click`** for plain Left-Click) to snap `Focal Distance` to the exact sampled scene depth.
- **OpenGL 3.3 GPU Backend (Phase 1.1):**
  - Choose `Backend` in the top bar (**`auto`**, **`gpu gl33`**, or **`cpu`**) or pass `--backend auto|gl33|cpu` on `captain-hd2d-toybox.exe`.
  - The status badge displays **`GPU: OpenGL 3.3`** when hardware GL3.3 post-processing is active, or **`CPU Reference`** (or **`GL33 Unavailable`** if `gl33` was requested without a GL3.3 context).
- **Custom GLSL 3.30 `.frag` Loader & Hot-Reload (Phase 1.2):**
  - Click **`Export Starter .frag...`** to save a template GLSL 3.30 fragment shader outside the Git repository, edit it, and load it with **`Load Custom .frag...`** (or pass `--custom-glsl FILE.frag` on CLI; click **`Clear .frag`** to revert to the built-in shader).
  - Enable **`Auto Hot-Reload`** to watch external PNG sprites, `.cube` LUTs, and `.frag` shaders for changes automatically. Custom `.frag` shaders are bypassed in `classic_original` and `depth_map` views.
- **Optical DoF Depth-Map Heatmap & Focus Picker (Phase 1.3):**
  - Switch to **`depth_map`** (`5`) to inspect focus bands (`NEAR: AMBER`, `FOCUS: EMERALD`, `FAR: BLUE`, plus active `F=...` readout and picked-UV crosshair).
  - Use **`Shift + Left-click`** or **`Pick Focus on Click`** in the UI, or query exact normalized depth on CLI with `--compare depth_map --pick-focus-uv 0.5 0.6`.
- **Procedural 3D `.cube` LUT Studio (Phase 1.6):**
  - In the **`3D LUT Synth`** deck panel, pick a starter preset (**`classic_neutral`**, **`stadium_golden_hour`**, **`championship_night`**, **`cool_drizzle`**, **`retro_crt_warm`**) and cube resolution (**`17x17x17`** or **`33x33x33`**), then sculpt **Lift R/G/B**, **Gamma R/G/B**, **Gain R/G/B**, **LUT Contrast**, **LUT Saturation**, **LUT Warmth**, and **Highlight Rolloff**.
  - Click **`Apply to Live Toybox`** to synthesize and apply the 3D LUT immediately to the active look slot, or **`Export .cube Outside Repo`** to write a standard DaVinci Resolve `.cube` file strictly outside Git (or via CLI `--synth-lut-preset ... --export-cube OUT.cube`).
- **Weather / Time-of-Day Presets & Look Packs (Phase 1.8):**
  - Pick **`Weather / Time-of-Day`** (**`afternoon`**, **`sunset`**, **`night`**, **`rain`**, **`snow`**) or pass `--weather-mood <name>` (`--print-weather-moods` outputs JSON metadata) to switch lighting, **`Horizon Haze`**, **`Rain Density`**, **`Snow Density`** (+ **`Snow Flakes`** burst), and the matched synthesized `.cube` LUT while preserving your camera/DoF framing.
  - Click **`Export Look Pack Outside Repo`** or **`Import Look Pack`** (CLI `--export-look-pack DIR` / `--import-look-pack DIR`) to save/load self-contained `look_preset.json` + `grade.cube` + `grade.cdl` folders strictly outside Git with atomic validation and rollback on malformed files.
- **Camera-Sweep Turntable & 5-Mood Matrix Batch Export (Phase 1.9):**
  - In **`Camera Sweep Turntable & 5-Mood Matrix (Phase 1.9)`**, configure start/end keyframes (**Sweep Tilt**, **Sweep FOV**, **Sweep Focal Dist**, **Sweep DoF Blur**, **Sweep Bloom**) and **`Sweep Frames`** (`1..60`), or click **`Seed from Look`** to bracket the active look.
  - Click **`Camera Sweep Export`** (or CLI `--export-camera-sweep DIR`) to render deterministic smoothstep-interpolated `sweep_0001.bmp`..`sweep_NNNN.bmp` frames plus `camera_sweep.json` (`captain.hd2d.toybox_camera_sweep.v1`) strictly outside Git.
  - Click **`Export 5-Mood Matrix Outside Repo`** (or CLI `--export-mood-matrix DIR`) to batch-export all 5 weather moods (`afternoon`, `sunset`, `night`, `rain`, `snow`) as BMP stills + importable Look Packs + `matrix_manifest.json` (`captain.hd2d.toybox_mood_matrix.v1`) strictly outside Git.
- **Preset Search/Filter & Favorites (`★`) (Phase 2.0):**
  - In **`Preset Search & Favorites (★)`**, type into **`Search external / synth presets...`** to live-filter both the **`Synth Preset`** list (`3D LUT Synth`) and the **`External LUT / Preset Library (Outside Git)`** dropdown by name, title, path, or file type (typing digits/space inside the search box preserves text input without triggering viewport hotkeys).
  - Click the **`☆` / `★`** star button next to **`Synth Preset`** or the external library dropdown to mark/unmark Favorites (`★ <name>`), and toggle **`★`** (`Favorites Only`) next to the search field to show only starred presets.
  - When a `favorites_path` JSON (`captain.hd2d.toybox_favorites.v1`) is provided outside Git, favorites persist safely across sessions.
- **Scopes, Snapshots, Camera, Shadows, Moods & Sprites:**
  - Toggle **`Scopes`** for real-time **`RGB Parade`** and **`Luma Hist`** (`Avg`, `Shad`, `Hi` clipping readouts).
  - Use **`Look Snapshot Shelf`** (`Save Snap 1..4`, **`Recall -> Look A / Look B`**) and **`Copy A -> B`**.
  - Tune **Camera** (`Tilt`, `FOV`, `Height`, `Zoom`), **Optical DoF** (`Enable Optical DoF`, `Focal Distance`, `Aperture Blur`, `Near Falloff`, `Far Falloff`), **Grounded Directional Shadows** (`Enable Shadows`, `Sun Azimuth`, `Sun Elevation`, `Shadow Softness`, `Shadow Opacity`), **Lighting & Moods** (`Mood Starter`: `clear_day`, `golden_sunset`, `night_floodlight`, `rain_derby`, plus `.cube` LUT controls), **Sprites & Particles** (`Texture Tier`: `classic_1x`, `detailed_2x`, `hybrid`; **`Hot-Reload Sprite Folder...`**; `Show Duel Cut-In Overlay`; `Pixel-Grid Overlay`; `Rain Density`; **`Kick Turf Dust`**; **`Shot Sparks`**), and **`Push to Live Game`** (JSON-RPC port `47820` when a host runs `--supervisory-port 47820`).

---

## 3. Exports, DaVinci Resolve Workflow & Benchmark HUD (Phases 1.4 & 2.0)

1. **Select Export Resolution (`Export Res:`):**
   Choose **`640x360`**, **`1280x720 (HD)`**, or **`1920x1080 (Full HD)`**. This resolution applies to **Export Still (BMP/PNG)...**, **Export Sequence...**, **Export Resolve Bundle...**, **Export Resolve Bundle Outside Repo**, and **Bench GL33 vs CPU**.
2. **Export Stills & 4-Mood Contact Sheet (Outside Git):**
   - Click **`Export Still (BMP/PNG)...`** to render the active view at the selected resolution. **BMP** works with zero extra Python packages; **PNG** uses `PySide6.QtGui.QImage` (zero Pillow/PIL dependencies).
   - Click **`Export 4-Mood Sheet...`** to render a 2x2 comparison grid across `clear_day`, `golden_sunset`, `night_floodlight`, and `rain_derby` as BMP (and optional PNG).
3. **DaVinci Resolve Round-Trip & Reference Bundle (Outside Git):**
   - **Phase 2.0 Full Reference Bundle (`Export Resolve Bundle Outside Repo` / CLI `--export-resolve-bundle DIR`):**
     Writes an atomic 8-file Resolve kit at the selected `Export Res` and active scene/mood strictly outside Git:
     - `classic_ref.bmp` — ungraded Classic reference still
     - `hd2d_ref.bmp` — active HD-2D graded target still
     - `depth_ref.bmp` — optical DoF depth heatmap matte guide
     - `look.cube` — 3D LUT (`.cube`)
     - `look.cdl` — ASC-CDL v1.01 XML grade
     - `camera_sweep.json` — smoothstep camera turntable schedule (`captain.hd2d.toybox_camera_sweep.v1`)
     - `resolve_import_guide.txt` — step-by-step Resolve Media Pool & Color page checklist
     - `resolve_bundle.json` — bundle manifest (`captain.hd2d.toybox_resolve_bundle.v1`) with FNV-1a frame hashes & look parameters
   - **Quick Single-Still Resolve Bundle (`Export Resolve Bundle...`):**
     Writes `toybox_still.bmp`, `grade.cube`, `grade.cdl`, `look_spec.json`, and `README_RESOLVE.txt`.
   - **Round-Trip Back into Toybox:**
     Grade in DaVinci Resolve, export a `.cube` LUT or `.cdl` XML outside the repository, then use **`Load .cube LUT...`** (with **`Auto Hot-Reload`**), **`Import .cdl XML...`**, or **`External LUT / Preset Library (Outside Git)`** (**`Library Folder...`**, **`Reload`**, **`Apply`**).
   - **Image Sequence:**
     Set **`Seq Frames`** (`1..60`) and click **`Export Sequence...`** to export `seq_0001.bmp`..`seq_NNNN.bmp` + `sequence_manifest.json` at the selected `Export Res` for Sequence import in Resolve.
4. **Live Timing & `Bench GL33 vs CPU` HUD:**
   - The status bar displays live frame render latency (`Frame (GL33|CPU): ...ms`).
   - Click **`Bench GL33 vs CPU`** to run deterministic `cpu` vs `gl33` comparisons at the active look and selected `Export Res`, reporting average latency and speedup (`GL33 ...ms vs CPU ...ms (...x) @ WxH`).

---

## 4. دليل موجز بالعربية (HD-2D Look-Dev Toybox)

<div dir="rtl" lang="ar">

أداة **HD-2D Look-Dev Toybox** هي بيئة معاينة مستقلة لضبط الكاميرا وعمق الميدان والظلال والأجواء وتدريج الألوان عبر **DaVinci Resolve** دون تعديل حالة محاكاة اللعب الكلاسيكية. يجب حفظ جميع الإعدادات والملفات المُصدَّرة **خارج** مستودع Git دائماً.

- **التشغيل والربط مع Creator Studio:**
  - افتح **`Open HD-2D Look-Dev Toybox.cmd`** من الحزمة المحمولة (يبحث تلقائياً عن بيئة Python تحتوي على `PySide6`، وإذا لم تتوفر يطبع رسالة إرشادية ويشغّل الفحص الذاتي `captain-hd2d-toybox.exe --self-check`).
  - من داخل **`Open Creator Studio.cmd`**، اضغط **`Open HD-2D Look-Dev Toybox...`** لفتح الأداة بالإعداد الحالي، ثم استخدم **`Import Toybox Look...`** لاستعادة ملف `.json` المعدّل إلى Creator Studio.
  - للتشغيل من الطرفية: `tools/hd2d_lookdev_toybox.py --build-dir <مسار البناء>` (مع دعم `--scene` و`--stage 1..34` و`--chr-rom` و`--sprite-pack` و`--live-scene-snapshot` و`--headless-smoke`).
- **المعاينة والاختصارات والمشاهد والواجهة الخلفية GPU:**
  - **أوضاع العرض (`1`–`6`):** `1` (`slot_a`)، `2` (`slot_b`)، `3` (`classic_original`)، `4` (`split_wipe` بالسحب بالزر الأيسر والنقر المزدوج لإعادة الضبط)، `5` (`depth_map`)، و`6` (`side_by_side` المرحلة 1.5 لمقارنة **CLASSIC | HD-2D** جنباً إلى جنب).
  - **مشاهد العرض الثمانية (`F1`–`F8`):** اختر من قائمة **`Scene:`** أو اضغط `F1` (`dribble`)، `F2` (`duel_clash`)، `F3` (`special_shot`)، `F4` (`ball_flight`)، `F5` (`keeper_save`)، `F6` (`goal_celebration`)، `F7` (`penalty_kick`)، أو `F8` (`story_cutscene`) (أو عبر سطر الأوامر `--scene <name>` و`--print-scenes`) لمعاينة الشخصيات المسطحة داخل البيئة ثلاثية الأبعاد وعمق الميدان والظلال والأضواء الكاشفة.
  - **الرسوميات الكلاسيكية وأطقم المراحل (`1..34`) والتقاط اللقطات الحية:** يدعم المحرك تحميل حزم الرسوميات (`--sprite-pack`) وملفات `.nes` (`--chr-rom`) والاكتشاف التلقائي المحلي مع اختيار طقم المرحلة **`Stage Kit (1..34)`** وزر **`Capture Live Frame from Game / Recording`** لاستيراد مشهد حي من اللعبة أو من ملف تسجيل JSON.
  - **التحكم والاختصارات:** السحب بالزر الأيمن (أو `Alt + Left-drag`) لتعديل الميلان والارتفاع (`Shift` للارتفاع فقط)، وعجلة الفأرة لضبط `Focal Distance` (`Shift` خشن / `Ctrl` دقيق)، و`Space` للتشغيل/الإيقاف، و**`Ctrl+Z` / `Ctrl+Y`** للتراجع والإعادة (32 خطوة).
  - **المرحلة 1.1 (`OpenGL 3.3`):** اختر **`Backend`** (`auto` / `gpu gl33` / `cpu`) أو مرّر `--backend auto|gl33|cpu` لتظهر حالة التشغيل **`GPU: OpenGL 3.3`** أو **`CPU Reference`**.
  - **المرحلة 1.2 (مظلّلات GLSL `.frag`):** استخدم **`Export Starter .frag...`** و**`Load Custom .frag...`** (أو `--custom-glsl`) مع **`Auto Hot-Reload`** لتحديث الصور و`.cube` و`.frag` تلقائياً.
  - **المرحلة 1.3 (خريطة العمق والتحديد بالنقر):** استخدم وضع **`depth_map`** (`5`) مع **`Shift+Click`** أو خيار **`Pick Focus on Click`** (أو `--compare depth_map --pick-focus-uv 0.5 0.6` عبر سطر الأوامر) لضبط `Focal Distance` بدقة.
  - **المرحلة 1.6 (مُولِّد جداول `.cube` ثلاثية الأبعاد):** من قسم **`3D LUT Synth`** اختر أحد الإعدادات الجاهزة الخمسة (`classic_neutral`..`retro_crt_warm`) والحجم (`17x17x17` أو `33x33x33`) وعدّل **Lift / Gamma / Gain / Contrast / Saturation / Warmth / Highlight Rolloff** ثم اضغط **`Apply to Live Toybox`** أو **`Export .cube Outside Repo`** (خارج مستودع Git، أو عبر `--synth-lut-preset` و`--export-cube`).
  - **المرحلة 1.8 (أجواء الطقس والوقت وحزم المظهر):** اختر من **`Weather / Time-of-Day`** (`afternoon`, `sunset`, `night`, `rain`, `snow`) مع **`Horizon Haze`** و**`Snow Density`** وزر **`Snow Flakes`** (أو `--weather-mood` و`--print-weather-moods`)، واستخدم **`Export Look Pack Outside Repo`** و**`Import Look Pack`** (`--export-look-pack` / `--import-look-pack`) لحفظ واستيراد مجلدات `look_preset.json` + `grade.cube` + `grade.cdl` خارج Git مع تراجع ذري عند الملفات التالفة.
  - **المرحلة 1.9 (مسح الكاميرا الدوّار ومصفوفة الأجواء الخمسة):** اضبط مفاتيح البداية والنهاية (الميلان وFOV ومسافة التركيز وضبابية DoF والتوهج) وعدد الإطارات (`1..60`) أو اضغط **`Seed from Look`**، ثم اضغط **`Camera Sweep Export`** (`--export-camera-sweep` مع خيارات `--sweep-frames` و`--sweep-fps` و`--sweep-start-*` / `--sweep-end-*`) لتصدير تسلسل `sweep_0001.bmp`..`sweep_NNNN.bmp` مع `camera_sweep.json`، أو اضغط **`Export 5-Mood Matrix Outside Repo`** (`--export-mood-matrix`) لتصدير الأجواء الخمسة مع حزمها و`matrix_manifest.json` خارج مستودع Git.
  - **المرحلة 2.0 (البحث والتصفية والمفضلة `★`):** في قسم **`Preset Search & Favorites (★)`** اكتب في حقل البحث **`Search external / synth presets...`** لتصفية قوائم **`Synth Preset`** ومكتبة **`External LUT / Preset Library`** مباشرة، واضغط زر النجمة **`☆` / `★`** بجانب أي قائمة لتمييز الإعدادات المفضلة، وفعّل زر **`★`** (`Favorites Only`) لعرض المفضلة فقط.
- **التصدير وحزمة DaVinci Resolve ومؤشر الأداء (المرحلتان 1.4 و2.0):**
  1. اختر الدقة من **`Export Res:`** (`640x360` أو `1280x720 (HD)` أو `1920x1080 (Full HD)`).
  2. اضغط **`Export Still (BMP/PNG)...`** لتصدير لقطة ثابتة (BMP يعمل بدون اعتماديات إضافية، وPNG عبر `PySide6.QtGui.QImage` بدون أي اعتماد على Pillow)، أو **`Export 4-Mood Sheet...`** لورقة مقارنة 2x2 للأجواء الأربعة.
  3. **حزمة DaVinci Resolve المرجعية الكاملة (المرحلة 2.0):** اضغط **`Export Resolve Bundle Outside Repo`** (أو عبر سطر الأوامر `captain-hd2d-toybox.exe --export-resolve-bundle DIR`) لتصدير 8 ملفات متكاملة خارج Git: `classic_ref.bmp`، `hd2d_ref.bmp`، `depth_ref.bmp`، `look.cube`، `look.cdl`، `camera_sweep.json`، `resolve_import_guide.txt`، و`resolve_bundle.json` (كما يتوفر زر **`Export Resolve Bundle...`** السريع لتصدير `toybox_still.bmp` وملفات الدليل والدرجة، وزر **`Export Sequence...`** لتصدير تسلسل `seq_0001.bmp`..`seq_NNNN.bmp` مع `sequence_manifest.json`).
  4. اضغط **`Bench GL33 vs CPU`** لمقارنة زمن الرندر بين GPU وCPU عند الدقة المختارة وعرض النتيجة في شريط الحالة.

</div>
