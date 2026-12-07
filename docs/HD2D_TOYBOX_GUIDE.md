# HD-2D Look-Dev Toybox Guide

The **HD-2D Look-Dev Toybox** (`tools/hd2d_lookdev_toybox.py` + `captain-hd2d-toybox.exe`) is an isolated, zero-ROM sandbox for tuning camera framing, optical depth of field, grounded shadows, lighting moods, custom GLSL 3.30 shaders, and DaVinci Resolve color grades without modifying Classic simulation state.

> **Repo & Privacy Boundary:** Save all look JSON presets, `.cube` LUTs, `.cdl` files, `.frag` shaders, stills, Resolve bundles, contact sheets, and image sequences **outside** the Git repository. Never store ROMs, `.cmjpack`, `.cmjpdist`, or `.cmjball` files inside the portable release or repository.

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
  Headless smoke check:
  ```powershell
  .\build\rebirth-editor-python\Scripts\python.exe -B tools\hd2d_lookdev_toybox.py --build-dir build\task013-msvc-final --headless-smoke
  ```
- **Native CLI (`captain-hd2d-toybox.exe`):**
  Supports `--self-check`, `--print-default-json`, `--print-synth-presets`, `--print-scenes`, `--print-weather-moods`, and `--render-bmp OUT.bmp` with `--look`, `--look-b`, `--lut`, `--synth-lut-preset` / `--synth-lut-size` / `--synth-lut-lift|gamma|gain|contrast|saturation|warmth|rolloff` / `--synth-lut-apply` / `--export-cube`, `--weather-mood afternoon|sunset|night|rain|snow`, `--export-look-pack DIR`, `--import-look-pack DIR`, `--export-camera-sweep DIR` (`--sweep-frames 1..60`, `--sweep-fps`, `--sweep-start-*` / `--sweep-end-*`), `--export-mood-matrix DIR`, `--custom-glsl`, `--compare`, `--scene`, `--split-ratio`, `--backend`, `--pick-focus-uv U V`, `--trigger-burst`, `--pixel-grid`, `--frame`, `--width`, `--height`, and `--sprite-rgba`.

---

## 2. Viewport, Shortcuts & Controls (Phases 0–1.9)

- **View Modes & Shortcuts:**
  - `1`: `slot_a` (Look A)
  - `2`: `slot_b` (Look B)
  - `3`: `classic_original` (unprocessed 2D Classic baseline)
  - `4`: `split_wipe` (interactive split between **CLASSIC** and **HD-2D**)
  - `5`: `depth_map` (Phase 1.3 Optical DoF depth-zone heatmap)
  - `6`: `side_by_side` (Phase 1.5 **Classic | HD-2D** side-by-side comparison viewport with centered half-pitch framing and 2px divider)
  - `Space`: Play / Pause frame animation (`Animate`)
  - `Ctrl+Z` / `Ctrl+Y`: **Undo / Redo** (32-step look history stack)
- **5 Match / Cut-In Showcase Camera Scenes (Phase 1.7):**
  - Use the **`Scene:`** selector in the top toolbar, quick hotkeys **`F1`–`F5`**, or CLI `--scene <name>` (`--print-scenes` lists all metadata as JSON) to inspect how DoF, floodlights, directional shadows, `.cube` LUTs, `side_by_side`, and `depth_map` respond across 5 authentic match situations:
    - `F1` — **`dribble`** (*Midfield Dribble*): Broadcast midfield camera with striker, trailing ball, and closing defender.
    - `F2` — **`duel_clash`** (*Midfield Duel Clash*): Tight low-angle 1v1 confrontation with radial clash energy rays and a deep sweeper silhouette for DoF contrast.
    - `F3` — **`special_shot`** (*Special Shot Wind-Up*): Penalty-arc shot framing with elevated blazing ball + multi-node energy trail toward the right goal.
    - `F4` — **`keeper_save`** (*Keeper Save Dive*): Goal-mouth framing with diving gold-kit goalkeeper, high incoming shot ball + turf shadow separation, and near-foreground striker silhouette.
    - `F5` — **`goal_celebration`** (*Goal Net Celebration*): Rippling goal net, leaping striker celebration, and stadium floodlight confetti sweep.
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
  - Click **`Export Look Pack Outside Repo`** or **`Import Look Pack`** (CLI `--export-look-pack DIR` / `--import-look-pack DIR`) to save/load self-contained `look_preset.json` + `grade.cube` + `grade.cdl` folders strictly outside Git with atomic rollback on malformed files.
- **Camera-Sweep Turntable & 5-Mood Matrix Batch Export (Phase 1.9):**
  - In **`Camera Sweep Turntable & 5-Mood Matrix (Phase 1.9)`**, configure start/end keyframes (**Sweep Tilt**, **Sweep FOV**, **Sweep Focal Dist**, **Sweep DoF Blur**, **Sweep Bloom**) and **`Sweep Frames`** (`1..60`), or click **`Seed from Look`** to bracket the active look.
  - Click **`Camera Sweep Export`** (or CLI `--export-camera-sweep DIR`) to render deterministic smoothstep-interpolated `sweep_0001.bmp`..`sweep_NNNN.bmp` frames plus `camera_sweep.json` (`captain.hd2d.toybox_camera_sweep.v1`) strictly outside Git.
  - Click **`Export 5-Mood Matrix Outside Repo`** (or CLI `--export-mood-matrix DIR`) to batch-export all 5 weather moods (`afternoon`, `sunset`, `night`, `rain`, `snow`) as BMP stills + importable Look Packs + `matrix_manifest.json` (`captain.hd2d.toybox_mood_matrix.v1`) strictly outside Git.
- **Scopes, Snapshots, Camera, Shadows, Moods & Sprites:**
  - Toggle **`Scopes`** for real-time **`RGB Parade`** and **`Luma Hist`** (`Avg`, `Shad`, `Hi` clipping readouts).
  - Use **`Look Snapshot Shelf`** (`Save Snap 1..4`, **`Recall -> Look A / Look B`**) and **`Copy A -> B`**.
  - Tune **Camera** (`Tilt`, `FOV`, `Height`, `Zoom`), **Optical DoF** (`Enable Optical DoF`, `Focal Distance`, `Aperture Blur`, `Near Falloff`, `Far Falloff`), **Grounded Directional Shadows** (`Enable Shadows`, `Sun Azimuth`, `Sun Elevation`, `Shadow Softness`, `Shadow Opacity`), **Lighting & Moods** (`Mood Starter`: `clear_day`, `golden_sunset`, `night_floodlight`, `rain_derby`, plus `.cube` LUT controls), **Sprites & Particles** (`Texture Tier`: `classic_1x`, `detailed_2x`, `hybrid`; **`Hot-Reload Sprite Folder...`**; `Show Duel Cut-In Overlay`; `Pixel-Grid Overlay`; `Rain Density`; **`Kick Turf Dust`**; **`Shot Sparks`**), and **`Push to Live Game`** (JSON-RPC port `47820` when a host runs `--supervisory-port 47820`).

---

## 3. Exports, DaVinci Resolve Workflow & Benchmark HUD (Phase 1.4)

1. **Select Export Resolution (`Export Res:`):**
   Choose **`640x360`**, **`1280x720 (HD)`**, or **`1920x1080 (Full HD)`**. This resolution applies to **Export Still (BMP/PNG)...**, **Export Sequence...**, **Export Resolve Bundle...** (`toybox_still.bmp`), and **Bench GL33 vs CPU**.
2. **Export Stills & 4-Mood Contact Sheet (Outside Git):**
   - Click **`Export Still (BMP/PNG)...`** to render the active view at the selected resolution. **BMP** works with zero extra Python packages; **PNG** uses `PySide6.QtGui.QImage` or `Pillow` when installed.
   - Click **`Export 4-Mood Sheet...`** to render a 2x2 comparison grid across `clear_day`, `golden_sunset`, `night_floodlight`, and `rain_derby` as BMP (and optional PNG).
3. **DaVinci Resolve Round-Trip (Outside Git):**
   - Click **`Export Resolve Bundle...`** to write `toybox_still.bmp` (at the selected `Export Res`), `grade.cube` (17x17x17 3D LUT), `grade.cdl` (ASC-CDL v1.01 XML), `look_spec.json`, and `README_RESOLVE.txt`.
   - Grade in DaVinci Resolve, export a `.cube` LUT or `.cdl` XML outside the repository, then use **`Load .cube LUT...`** (with **`Auto Hot-Reload`**), **`Import .cdl XML...`**, or **`External LUT / Preset Library (Outside Git)`** (**`Library Folder...`**, **`Reload`**, **`Apply`**).
   - Set **`Seq Frames`** (`1..60`) and click **`Export Sequence...`** to export `seq_0001.bmp`..`seq_NNNN.bmp` + `sequence_manifest.json` at the selected `Export Res` for Sequence import in Resolve.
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
  - للتشغيل المباشر من الطرفية: `tools/hd2d_lookdev_toybox.py --build-dir <مسار البناء>` (مع خيار `--headless-smoke` للفحص بدون واجهة).
- **المعاينة والاختصارات والمشاهد والواجهة الخلفية GPU:**
  - **أوضاع العرض (`1`–`6`):** `1` (`slot_a`)، `2` (`slot_b`)، `3` (`classic_original`)، `4` (`split_wipe` بالسحب بالزر الأيسر والنقر المزدوج لإعادة الضبط)، `5` (`depth_map`)، و`6` (`side_by_side` المرحلة 1.5 لمقارنة **CLASSIC | HD-2D** جنباً إلى جنب).
  - **مشاهد العرض الخمسة (`F1`–`F5`، المرحلة 1.7):** اختر من قائمة **`Scene:`** أو اضغط `F1` (`dribble`)، `F2` (`duel_clash`)، `F3` (`special_shot`)، `F4` (`keeper_save`)، أو `F5` (`goal_celebration`) (أو عبر سطر الأوامر `--scene <name>` و`--print-scenes`) لمعاينة عمق الميدان والأضواء الكاشفة والظلال وجداول LUT عبر مواقف المباراة المختلفة.
  - **التحكم والاختصارات:** السحب بالزر الأيمن (أو `Alt + Left-drag`) لتعديل الميلان والارتفاع (`Shift` للارتفاع فقط)، وعجلة الفأرة لضبط `Focal Distance` (`Shift` خشن / `Ctrl` دقيق)، و`Space` للتشغيل/الإيقاف، و**`Ctrl+Z` / `Ctrl+Y`** للتراجع والإعادة (32 خطوة).
  - **المرحلة 1.1 (`OpenGL 3.3`):** اختر **`Backend`** (`auto` / `gpu gl33` / `cpu`) أو مرّر `--backend auto|gl33|cpu` لتظهر حالة التشغيل **`GPU: OpenGL 3.3`** أو **`CPU Reference`**.
  - **المرحلة 1.2 (مظلّلات GLSL `.frag`):** استخدم **`Export Starter .frag...`** و**`Load Custom .frag...`** (أو `--custom-glsl`) مع **`Auto Hot-Reload`** لتحديث الصور و`.cube` و`.frag` تلقائياً.
  - **المرحلة 1.3 (خريطة العمق والتحديد بالنقر):** استخدم وضع **`depth_map`** (`5`) مع **`Shift+Click`** أو خيار **`Pick Focus on Click`** (أو `--compare depth_map --pick-focus-uv 0.5 0.6` عبر سطر الأوامر) لضبط `Focal Distance` بدقة.
  - **المرحلة 1.6 (مُولِّد جداول `.cube` ثلاثية الأبعاد):** من قسم **`3D LUT Synth`** اختر أحد الإعدادات الجاهزة الخمسة (`classic_neutral`..`retro_crt_warm`) والحجم (`17x17x17` أو `33x33x33`) وعدّل **Lift / Gamma / Gain / Contrast / Saturation / Warmth / Highlight Rolloff** ثم اضغط **`Apply to Live Toybox`** أو **`Export .cube Outside Repo`** (خارج مستودع Git).
  - **المرحلة 1.8 (أجواء الطقس والوقت وحزم المظهر):** اختر من **`Weather / Time-of-Day`** (`afternoon`, `sunset`, `night`, `rain`, `snow`) مع **`Horizon Haze`** و**`Snow Density`** وزر **`Snow Flakes`**، واستخدم **`Export Look Pack Outside Repo`** و**`Import Look Pack`** لحفظ واستيراد مجلدات `look_preset.json` + `grade.cube` + `grade.cdl` خارج Git.
  - **المرحلة 1.9 (مسح الكاميرا الدوّار ومصفوفة الأجواء الخمسة):** اضبط مفاتيح البداية والنهاية (الميلان وFOV ومسافة التركيز وضبابية DoF والتوهج) وعدد الإطارات (`1..60`) ثم اضغط **`Camera Sweep Export`** (`--export-camera-sweep`) لتصدير تسلسل BMP مع `camera_sweep.json`، أو اضغط **`Export 5-Mood Matrix Outside Repo`** (`--export-mood-matrix`) لتصدير الأجواء الخمسة مع `matrix_manifest.json` خارج مستودع Git.
- **التصدير بدقة 1080p/HD ومؤشر قياس الأداء (المرحلة 1.4):**
  1. اختر الدقة من **`Export Res:`** (`640x360` أو `1280x720 (HD)` أو `1920x1080 (Full HD)`).
  2. اضغط **`Export Still (BMP/PNG)...`** لتصدير لقطة ثابتة (BMP يعمل بدون اعتماديات إضافية، وPNG عبر `QImage` أو `Pillow`)، أو **`Export 4-Mood Sheet...`** لورقة مقارنة 2x2 للأجواء الأربعة.
  3. اضغط **`Export Resolve Bundle...`** لتصدير `toybox_still.bmp` و`grade.cube` و`grade.cdl` و`look_spec.json` و`README_RESOLVE.txt` في مجلد خارجي، أو **`Export Sequence...`** لتصدير تسلسل `seq_0001.bmp`..`seq_NNNN.bmp` مع `sequence_manifest.json`.
  4. اضغط **`Bench GL33 vs CPU`** لمقارنة زمن الرندر بين GPU وCPU عند الدقة المختارة وعرض النتيجة في شريط الحالة.

</div>
