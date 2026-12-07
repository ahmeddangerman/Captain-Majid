# HD-2D Look-Dev Toybox Guide

The **HD-2D Look-Dev Toybox** (`tools/hd2d_lookdev_toybox.py` + `captain-hd2d-toybox.exe`) is an isolated, zero-ROM sandbox for tuning camera framing, depth of field, grounded shadows, lighting moods, and DaVinci Resolve color grades without modifying Classic simulation state.

> **Repo & Privacy Boundary:** Save all look JSON presets, `.cube` LUTs, `.cdl` files, Resolve bundles, contact sheets, and image sequences **outside** the Git repository. Never store ROMs, `.cmjpack`, `.cmjpdist`, or `.cmjball` files inside the portable release or repository.

---

## 1. Launching the Toybox

- **Portable Windows Release (One-Click):**
  Double-click **`Open HD-2D Look-Dev Toybox.cmd`** in the portable folder.
  It checks for a local Python environment with `PySide6` (`rebirth-editor-python`, `.venv`, `py -3`, or `python`) and launches the deck with `--build-dir "%~dp0."`.
  If Python + `PySide6` is not installed on the machine, it prints installation instructions and runs `captain-hd2d-toybox.exe --self-check` as an offline native verification fallback.
- **From Creator Studio:**
  Open **`Open Creator Studio.cmd`** and click **`Open HD-2D Look-Dev Toybox...`**.
- **From CLI / Source Checkout:**
  ```powershell
  .\build\rebirth-editor-python\Scripts\python.exe -B tools\hd2d_lookdev_toybox.py --build-dir build\task013-msvc-final
  ```
  Headless smoke check:
  ```powershell
  .\build\rebirth-editor-python\Scripts\python.exe -B tools\hd2d_lookdev_toybox.py --build-dir build\task013-msvc-final --headless-smoke
  ```

---

## 2. Controls Overview

- **Comparison Bar & Shortcuts:**
  - **View Modes:** `split_wipe` (`4`), `slot_a` (`1`), `slot_b` (`2`), `classic_original` (`3`).
  - **Split-Wipe Drag:** Left-drag directly across the preview viewport (or move the `Split Wipe` slider) to wipe between **CLASSIC** and **HD-2D**. Double-click the viewport to reset Zoom (`Fit`) and Split (`50%`).
  - **Camera Mouse Drag & Wheel:** Right-drag (or `Alt + Left-drag`) adjusts camera tilt and height (`Shift` locks height-only); mouse wheel scrubs DoF `Focal Distance` (`Shift` coarse, `Ctrl` fine).
  - **Zoom & Playback:** `Zoom` (`Fit`, `1x`, `2x`), `Animate` (`Space`), `Copy A -> B`, `Scopes` toggle, and **Undo / Redo** (`Ctrl+Z` / `Ctrl+Y`, 32-step look history stack).
- **Scopes (`RGB Parade` & `Luma Hist`):**
  Real-time parade waveform, luminance histogram, average luma (`Avg`), shadow clip (`Shad`), and highlight clip (`Hi`) readouts.
- **Look Snapshot Shelf (4 Slots):**
  Click **`Save Snap 1..4`** to store the active look with a preview thumbnail; choose **`Recall -> Look A / Look B`** and click any thumbnail to recall it immediately.
- **Camera:** `Tilt (deg)` (`0..45`), `FOV (deg)` (`25..75`), `Height` (`0.5..3.0`), `Zoom` (`0.5..2.0`).
- **Optical Depth of Field (DoF):** `Enable Optical DoF`, `Focal Distance` (`0..1`), `Aperture Blur` (`0..1`), `Near Falloff` (`0.02..1.0`), `Far Falloff` (`0.02..1.0`).
- **Grounded Directional Shadows:** `Enable Shadows`, `Sun Azimuth` (`-180..180`), `Sun Elevation` (`10..85`), `Shadow Softness` (`0..1`), `Shadow Opacity` (`0..1`).
- **Lighting, Weather Moods & `.cube` LUT:**
  `Mood Starter` (`clear_day`, `golden_sunset`, `night_floodlight`, `rain_derby`), `Floodlights`, `Rim Highlight`, `Bloom`, `Contrast`, `Saturation`, `Warmth`, `Resolve LUT Blend`, **`Load .cube LUT...`**, **`Clear LUT`**, plus **`Export 4-Mood Sheet...`** (2x2 comparison BMP/PNG).
- **Sprites, Particles & Live Host Push:**
  Switch `Texture Tier` (`classic_1x`, `detailed_2x`, `hybrid`), **`Hot-Reload Sprite Folder...`**, **`Auto Hot-Reload`** (watches PNG sprites and `.cube` LUTs), `Show Duel Cut-In Overlay`, `Pixel-Grid Overlay`, `Rain Density`, **`Kick Turf Dust`**, **`Shot Sparks`**, and **`Push to Live Game`** (sends compatible settings over localhost JSON-RPC port `47820` when a host runs with `--supervisory-port 47820`).

---

## 3. Step-by-Step DaVinci Resolve Workflow

1. **Export Resolve Bundle:**
   Click **`Export Resolve Bundle...`** and select a folder **outside** the Git repository. The Toybox writes:
   - `toybox_still.bmp` (1280x720 reference still)
   - `grade.cube` (17x17x17 3D LUT)
   - `grade.cdl` (ASC-CDL v1.01 XML)
   - `look_spec.json` (camera, DoF, shadow, and mood preset)
   - `README_RESOLVE.txt`
2. **Grade in DaVinci Resolve:**
   Import `toybox_still.bmp` into the Media Pool and place it on a timeline. On the Color page, load `grade.cube` as a 3D LUT or import `grade.cdl` as your starting grade, then adjust your color grade.
3. **Export Grade from Resolve:**
   Export a **3D `.cube` LUT** (e.g., 17x17 or 33x33) or an **ASC-CDL `.cdl` XML** file into an external folder outside the repository.
4. **Import / Hot-Reload Back into Toybox:**
   - For `.cube` LUTs: click **`Load .cube LUT...`** and enable **`Auto Hot-Reload`** so re-exporting the same `.cube` from Resolve updates the preview automatically.
   - For `.cdl` XML: click **`Import .cdl XML...`** to map Slope, Offset, Power, and Saturation directly onto Toybox sliders.
   - To A/B test a folder of exported `.cube`, `.cdl`, and Toybox `.json` files: use **`External LUT / Preset Library (Outside Git)`** (**`Library Folder...`**, **`Reload`**, **`Apply`**).
5. **Export Image Sequence:**
   Set **`Seq Frames`** (`1..60`) and click **`Export Sequence...`** (choose a folder outside the repository) to render `seq_0001.bmp`..`seq_NNNN.bmp` alongside `sequence_manifest.json` for Sequence import in DaVinci Resolve.

---

## 4. دليل موجز بالعربية (HD-2D Look-Dev Toybox)

أداة **HD-2D Look-Dev Toybox** هي بيئة معاينة مستقلة لضبط الكاميرا وعمق الميدان والظلال والأجواء وتدريج الألوان عبر **DaVinci Resolve** دون التأثير على محاكاة اللعب الكلاسيكية.

- **طرق التشغيل:**
  - افتح **`Open HD-2D Look-Dev Toybox.cmd`** في الحزمة المحمولة (يبحث تلقائياً عن بيئة Python تحتوي على `PySide6`، وإذا لم تتوفر يطبع رسالة إرشادية ويشغّل الفحص الذاتي `captain-hd2d-toybox.exe --self-check`).
  - أو من داخل استوديو المبدعين (**`Open Creator Studio.cmd`**) عبر زر **`Open HD-2D Look-Dev Toybox...`**.
  - أو مباشرة من الطرفية عبر `tools/hd2d_lookdev_toybox.py --build-dir <مسار البناء>`.
- **أبرز أدوات التحكم:**
  - **المقارنة والسحب (`Split-Wipe`):** اسحب بزر الفأرة الأيسر فوق نافذة المعاينة للمقارنة بين **CLASSIC** و**HD-2D**، واضغط `1`..`4` للتبديل بين `slot_a` و`slot_b` و`classic_original` و`split_wipe`.
  - **الكاميرا وعمق الميدان والظلال:** السحب بالزر الأيمن (أو `Alt + Left-drag`) لتعديل الميلان والارتفاع، وعجلة الفأرة لضبط `Focal Distance` لعمق الميدان (**Optical DoF**)، مع التحكم الكامل في اتجاه ونعومة وشفافية الظلال الأرضية (**Grounded Shadows**).
  - **الأجواء والنطاقات واللقطات السريعة:** اختر من `Mood Starter` (`clear_day` / `golden_sunset` / `night_floodlight` / `rain_derby`)، وراقب **`RGB Parade` و`Luma Hist`**، واحفظ حتى 4 لقطات في **`Look Snapshot Shelf`**، واستخدم **`Ctrl+Z` / `Ctrl+Y`** للتراجع والإعادة و**`Space`** لتشغيل/إيقاف الحركة.
- **مسار العمل مع DaVinci Resolve (خارج مستودع Git دائماً):**
  1. اضغط **`Export Resolve Bundle...`** لحفظ `toybox_still.bmp` و`grade.cube` و`grade.cdl` و`look_spec.json` في مجلد خارجي.
  2. لوّن اللقطة داخل DaVinci Resolve ثم صدّر ملف **`.cube`** أو **`.cdl`**.
  3. ارجع إلى Toybox واضغط **`Load .cube LUT...`** (مع تفعيل **`Auto Hot-Reload`**) أو **`Import .cdl XML...`** أو استعرض مجلد الدرجات عبر **`Library Folder...`**.
  4. حدّد عدد الإطارات (`Seq Frames`) واضغط **`Export Sequence...`** لتصدير `seq_0001.bmp`..`seq_NNNN.bmp` مع `sequence_manifest.json` لإدخالها في Resolve.
