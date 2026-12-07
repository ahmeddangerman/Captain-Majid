# Task 021: Android Classic client scaffold

Qualification: **host-verified scaffold, not on-device hardware qualified**.
The host checks below pass. The intended client display is a
procedural SDL2 pitch, native touch targets, and original demonstration text. It
does not run a complete Classic match or claim original-game presentation parity.

## Design and implementation plan

The Activity subclasses upstream SDL2's `SDLActivity`; Kotlin owns the transparent
touch/text overlay. A mutex protects the native adapter shared by Android's UI
thread and SDL's render thread. The adapter calls the existing touch and widescreen
APIs without changing their rules. Android receives the story view's **logical**
UTF-8 text and performs shaping and bidi layout once, using `StaticLayout`.

- [x] Define the verifier and observe failures before the client exists.
- [x] Add the standalone Gradle/CMake project and Android lifecycle integration.
- [x] Connect multitouch, safe insets, exact native target geometry and RTL text.
- [x] Pass source verification and the portable native adapter contract test.
- [x] Record the verified scope, remaining device checks and handoff below.

All owned files are new files under `platforms/android-classic/`. Engine headers
and the two geometry implementations are consumed read-only. This project does
not add the repository root to CMake, change the existing Android client, or use
ROMs, patches, derived graphics, binary dependencies, credentials or game saves.

## Build prerequisites

Use JDK 17, Gradle 8.9, Android SDK 35, NDK `28.0.13004108`, CMake 3.22.1, and an
external SDL2 **2.30.12** source checkout. Both native and Java SDL2 sources must
come from that same checkout. SDL3 is incompatible. Dependencies are not vendored
or downloaded by CMake. AGP 8.7.3 and Kotlin 2.0.21 are pinned in the build file.
No Gradle wrapper JAR or other binaries are shipped here.

From the repository root, with Gradle installed:

```text
gradle -p platforms/android-classic -Psdl2Root=/absolute/path/to/SDL2 assembleDebug
```

Set `ANDROID_HOME` to the installed SDK, or create an untracked `local.properties`
inside this directory with `sdk.dir=...`. `sdl2Root` is required and may also be
provided as `SDL2_ROOT`. Use forward slashes for Windows Gradle paths. SDK, NDK,
Gradle caches and SDL2 are external prerequisites. Generated app outputs remain in
this project's own `.cxx/`, `.gradle/` and `build/` directories; they must not be
included when distributing this source scaffold.

## Host verification

```text
python platforms/android-classic/verify_android_scaffold.py
python platforms/android-classic/verify_android_scaffold.py --host
```

The default command uses only Python's standard library. It parses every owned
manifest, compares every Kotlin native declaration against its exported JNI
signature, checks the actual engine header declarations, build wiring, lifecycle,
touch coordinate protocol and RTL flags, and checks every delivered file for
forbidden names and binary content, including generated outputs and ignored files.
Run it on the source scaffold without retained build artifacts. In-memory negative cases prove the verifier
rejects broken contracts. This is source verification, not an Android compilation.

`--host` additionally requires `CXX` (or a discoverable C++17 compiler), compiles
the portable adapter against the actual two engine implementations and executes
its contract test. For MSVC, run from an x64 developer environment with `cl` on
PATH. Its temporary output is confined to this directory and removed before the
final binary scan. The checker fails closed when `--host` cannot compile or run.

## Integration contract

The default launch language is Arabic. Intent extras `language` (`ar`, `en`, `ja`),
`layout_mode` (0 Classic 4:3, 1 expanded 16:9, 2 side HUD 16:9) and `left_handed`
(boolean) select the demo settings. RTL mirrors engine HUD anchors; handedness
independently mirrors controls. Neither changes logical pitch coordinates.

The 35-word geometry protocol is version 1: version, opacity in permille, safe
rectangle (x/y/width/height), D-pad/A/B circles (cx/cy/radius), Start/Select/Tactics
rectangles, pitch rectangle and dialogue rectangle. Android draws the returned
geometry in measured View pixels; native hit testing uses those same pixels.
Pointer actions 0/1/2/3 mean down/move/up/cancel. Stable Android pointer IDs are
used; pointer transitions refresh every other finger's sampled position too.
Cancellation, focus loss, pause, detach and changed geometry release captures.
Identical inset/layout dispatches retain held fingers. The UI thread alone owns
the resume-and-focus active flag; queued SDL loss events cannot overwrite it.
Unconsumed root window insets are intersected with the overlay's measured bounds.
The returned mask uses the engine's NES bit order;
bit 8 is the separate tactics flag, never a NES button.

The adapter builds a `ClassicCutsceneView` containing labelled demo dialogue. A
future match/story driver should supply `body_logical_revealed` and
`right_to_left` from its actual current view. It must not pass `body_visual_lines`
or pre-shaped/reversed Arabic into Android. UTF-8 crosses JNI as a byte array,
avoiding JNI modified-UTF-8 string conversion. Android text is width wrapped;
the panel retains the native banner's anchor/width and grows to measured text
height in the free space above the controls. It ellipsizes whole visible lines
when necessary and reduces text size only if one complete line cannot fit. This
avoids treating the engine's 58-pixel banner cap as a cap on density-scaled text.
Full story paging, choices, typewriter scheduling,
gameplay, save handling, audio, network play and hardware controllers are future
integration work. Touch masks currently drive only diagnostic SDL shapes.

## Qualification and work log

2026-12-02: Created the 13 source/configuration files in this directory. The initial
missing-client gate failed as expected (2/11). An independent read-only review
identified lifecycle ordering, pointer transitions, inset coordinates, native
zero-size invalidation, landscape hints, high-density text and unparsed JNI
declarations. New source-contract regressions reproduced the gaps (7/11);
the fixes and added negative cases now pass **11/11 (100% PASS)**.

The `--host` run passes **13/13 (100% PASS)** using Python 3.13.13 and MSVC
14.44.35207, C++17, `/W4 /WX`. It compiles the actual portable adapter and the
two read-only engine geometry implementations and runs three layout modes,
simultaneous A/B, stable IDs, D-pad moves on pointer transitions, cancellation,
pause/re-layout releases, zero/invalid sizes, safe insets, handedness, separate
tactics and logical Arabic/English/Japanese including supplementary Unicode.
Temporary binaries are removed and the final full source-tree privacy scan passes.

The Android app has not been compiled: Kotlin, JNI/SDL linkage and APK contents
remain unverified. No Android screen render, emulator run or physical device test is claimed.
Only files inside this new directory were changed. Overall project progress is unmeasured.

Next after host checks: build the APK, install it on physical Android hardware,
then check launch/library loading, simultaneous D-pad+A/B, all pointer releases,
background/resume, cutouts/system bars, font scaling, handedness, three layouts,
Arabic joining/diacritics, mixed `2-1`/`113`/Latin runs and supplementary Unicode.
An emulator pass does not qualify real touch hardware. Suggested model: Sol high
for implementation, Astra high for independent integration review.

Build/API references: [SDL2 Android](https://wiki.libsdl.org/SDL2/README-android),
[StaticLayout.Builder](https://developer.android.com/reference/android/text/StaticLayout.Builder),
[AGP 8.7 compatibility](https://developer.android.com/build/releases/agp-8-7-0-release-notes),
[Android native page sizes](https://developer.android.com/guide/practices/page-sizes).
