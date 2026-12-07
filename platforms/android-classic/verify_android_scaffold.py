#!/usr/bin/env python3
"""Offline Task 021 source gate. Optional --host compiles/runs the real adapter."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parent.parent
PACKAGE = "org.captain.classic"
KOTLIN = "src/main/kotlin/org/captain/classic/"
REQUIRED = (
    "AndroidManifest.xml", "settings.gradle.kts", "build.gradle.kts",
    "CMakeLists.txt", KOTLIN + "ClassicActivity.kt",
    KOTLIN + "TouchOverlayView.kt", KOTLIN + "ArabicRtlTextBridge.kt",
    "jni/classic_android_bridge.cpp", "jni/classic_android_state.hpp",
    "tests/host_client_contract.cpp", "README.md", "verify_android_scaffold.py",
)
HEADERS = (
    "classic_agy_touch_controls.hpp", "classic_agy_widescreen_layout.hpp",
    "classic_agy_story_dialogue.hpp",
)
ANDROID = "{http://schemas.android.com/apk/res/android}"
ALLOWED_SUFFIXES = {".xml", ".kts", ".kt", ".cpp", ".hpp", ".md", ".py", ".txt", ".properties"}
FORBIDDEN_SUFFIXES = {
    ".nes", ".fds", ".unf", ".unif", ".rom", ".bin", ".iso", ".chd", ".cue",
    ".gb", ".gbc", ".gba", ".sfc", ".smc", ".ips", ".bps", ".ups", ".sav",
    ".srm", ".ram", ".state", ".pack", ".zip", ".7z", ".gz", ".jar", ".aar",
    ".apk", ".aab", ".so", ".a", ".o", ".obj", ".exe", ".dll", ".class",
    ".pyc", ".ttf", ".otf", ".png", ".jpg", ".wav", ".mp3", ".ogg",
}


class Invalid(ValueError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise Invalid(message)


def source_only(name: str, data: bytes) -> None:
    path = Path(name)
    suffix = path.suffix.lower()
    require(suffix not in FORBIDDEN_SUFFIXES and not re.search(r"\.state\d*$", name, re.I),
            f"forbidden ROM/binary filename: {name}")
    require(path.name == ".gitignore" or suffix in ALLOWED_SUFFIXES,
            f"unrecognised source file: {name}")
    require(not data.startswith((b"NES\x1a", b"UNIF", b"FDS\x1a", b"MZ", b"\x7fELF", b"PK\x03\x04")),
            f"binary/ROM magic in {name}")
    try:
        decoded = data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise Invalid(f"non-UTF-8 binary content: {name}") from exc
    require(all(ord(c) >= 32 or c in "\n\r\t" for c in decoded),
            f"binary control bytes: {name}")


def sources() -> dict[str, str]:
    result = {}
    for base, dirs, files in os.walk(ROOT, followlinks=False):
        for name in dirs + files:
            path = Path(base) / name
            is_junction = getattr(path, "is_junction", lambda: False)
            require(not path.is_symlink() and not is_junction(), f"linked path is forbidden: {path.name}")
        for name in files:
            path = Path(base) / name
            relative = path.relative_to(ROOT).as_posix()
            raw = path.read_bytes()
            source_only(relative, raw)
            result[relative] = raw.decode("utf-8")
    return result


def without_comments(text: str) -> str:
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def has(text: str, *tokens: str) -> None:
    for token in tokens:
        require(token in text, f"missing contract: {token}")


def check_required(s: dict[str, str], _: dict[str, str]) -> None:
    missing = sorted(set(REQUIRED) - set(s))
    require(not missing, "missing files: " + ", ".join(missing))


def check_manifests(s: dict[str, str], _: dict[str, str]) -> None:
    manifests = [name for name in s if name.endswith(".xml") and "manifest" in name.lower()]
    require(manifests == ["AndroidManifest.xml"], "unexpected/missing manifests")
    for name in manifests:
        root = ET.fromstring(s[name])
        require(root.tag == "manifest", "manifest root")
        require(not root.findall("uses-permission") and not root.findall("uses-permission-sdk-23"),
                "this offline scaffold needs no permissions")
        app = root.find("application")
        require(app is not None, "missing application")
        require(app.get(ANDROID + "supportsRtl") == "true", "supportsRtl must be true")
        require(app.get(ANDROID + "allowBackup") == "false", "unexpected backup of client data")
        require(app.get(ANDROID + "extractNativeLibs") == "true", "SDL2 requires extracted native library paths")
        require(app.get(ANDROID + "usesCleartextTraffic") == "false", "cleartext network traffic must be disabled")
        activities = app.findall("activity")
        require(len(activities) == 1, "expected one client activity")
        activity = activities[0]
        require(activity.get(ANDROID + "name") == PACKAGE + ".ClassicActivity", "activity/package mismatch")
        require(activity.get(ANDROID + "exported") == "true", "launcher must be exported")
        require(activity.get(ANDROID + "screenOrientation") == "sensorLandscape", "landscape configuration")
        changes = set(activity.get(ANDROID + "configChanges", "").split("|"))
        require({"orientation", "screenSize", "keyboardHidden", "density", "fontScale"} <= changes,
                "missing SDL/overlay configuration changes")
        filters = activity.findall("intent-filter")
        require(any(f.find(f"action[@{ANDROID}name='android.intent.action.MAIN']") is not None
                    and f.find(f"category[@{ANDROID}name='android.intent.category.LAUNCHER']") is not None
                    for f in filters), "missing MAIN/LAUNCHER intent filter")


def check_gradle(s: dict[str, str], _: dict[str, str]) -> None:
    text = without_comments(s["build.gradle.kts"])
    has(text, 'id("com.android.application") version "8.7.3"',
        'id("org.jetbrains.kotlin.android") version "2.0.21"',
        f'namespace = "{PACKAGE}"', f'applicationId = "{PACKAGE}"',
        'compileSdk = 35', 'minSdk = 24', 'targetSdk = 35',
        'ndkVersion = "28.0.13004108"', 'JavaVersion.VERSION_17',
        'jvmTarget = "17"', '"arm64-v8a"', '"x86_64"',
        'manifest.srcFile("AndroidManifest.xml")', 'src/main/kotlin',
        'android-project/app/src/main/java', 'SDL2_ROOT', 'sdl2Root',
        '-DSDL2_SOURCE_DIR=', 'path = file("CMakeLists.txt")',
        'useLegacyPackaging = true', 'isMinifyEnabled = false',
        'targets += listOf("SDL2", "classic_android")')
    has(s["settings.gradle.kts"], 'pluginManagement', 'google()', 'mavenCentral()', 'gradlePluginPortal()')
    require('platforms/android/' not in text and 'add_subdirectory' not in text, "shared project dependency")


def check_cmake(s: dict[str, str], _: dict[str, str]) -> None:
    text = re.sub(r"#[^\n]*", "", s["CMakeLists.txt"])
    has(text, 'project(captain_android_classic', 'if(NOT ANDROID)', 'SDL2_SOURCE_DIR',
        'add_library(classic_android SHARED', 'jni/classic_android_bridge.cpp',
        'classic_agy_touch_controls.cpp', 'classic_agy_widescreen_layout.cpp',
        'SDL2::SDL2', 'cxx_std_17', 'VERSION_LESS', '2.30.12', '3.0.0')
    for bad in ('FetchContent', 'ExternalProject', 'platforms/android/',
                'add_subdirectory("../..', 'classic_window_sdl.cpp'):
        require(bad not in text, f"forbidden build coupling: {bad}")


def kotlin_jni(s: dict[str, str]) -> dict[str, tuple[str, list[str]]]:
    types = {"Int": "jint", "Boolean": "jboolean", "Unit": "void",
             "ByteArray": "jbyteArray", "IntArray": "jintArray"}
    methods = {}
    for name, source in s.items():
        if not name.endswith(".kt"):
            continue
        text = without_comments(source)
        package = re.search(r"\bpackage\s+([\w.]+)", text)
        owner = re.search(r"\bclass\s+(\w+)", text)
        parsed = re.findall(
            r"\bexternal\s+fun\s+(\w+)\s*\((.*?)\)(?:\s*:\s*(\w+))?", text, re.S)
        require(len(parsed) == len(re.findall(r"\bexternal\s+fun\b", text)),
                f"unparsed native declaration in {name}")
        for method, params, returns in parsed:
            returns = returns or "Unit"
            require(package is not None and owner is not None, f"missing JNI class in {name}")
            require(package[1] == PACKAGE, "Kotlin package mismatch")
            arguments = []
            for param in params.split(","):
                if param.strip():
                    match = re.fullmatch(r"\s*\w+\s*:\s*(\w+)\s*", param)
                    require(match is not None and match[1] in types, f"unsupported native argument: {param}")
                    arguments.append(types[match[1]])
            require(returns in types, f"unsupported native return: {returns}")
            symbol = "Java_" + package[1].replace(".", "_") + "_" + owner[1] + "_" + method
            require(symbol not in methods, "overloaded/duplicate JNI method")
            require(len(re.findall(r"\b" + method + r"\s*\(", text)) >= 2,
                    f"unconnected Kotlin native method: {method}")
            methods[symbol] = (types[returns], ["JNIEnv*", "jobject"] + arguments)
    require(len(methods) == 5, "expected five explicit instance-native JNI methods")
    return methods


def check_jni(s: dict[str, str], _: dict[str, str]) -> None:
    expected = kotlin_jni(s)
    text = without_comments(s["jni/classic_android_bridge.cpp"])
    actual = {}
    for returns, symbol, params in re.findall(
            r'extern\s+"C"\s+JNIEXPORT\s+(\w+)\s+JNICALL\s+(Java_\w+)\s*\((.*?)\)', text, re.S):
        arguments = []
        for param in params.split(","):
            match = re.fullmatch(r"\s*(JNIEnv\s*\*|j\w+)\s*\w*\s*", param)
            require(match is not None, f"unparseable JNI C++ parameter: {param}")
            arguments.append(re.sub(r"\s+", "", match[1]))
        require(symbol not in actual, f"duplicate JNI export: {symbol}")
        actual[symbol] = (returns, arguments)
    require(len(actual) == len(re.findall(r'\bJNIEXPORT\b', text)) ==
            len(re.findall(r'\bJava_\w+\s*\(', text)), "unparsed JNI export")
    require(expected == actual, f"JNI signature mismatch: Kotlin={expected}; C++={actual}")
    has(text, 'extern "C" int SDL_main(', 'std::mutex', 'std::lock_guard',
        'NewByteArray', 'SetByteArrayRegion', 'NewIntArray', 'SetIntArrayRegion')
    require('NewStringUTF' not in text and 'RegisterNatives' not in text, "unexpected JNI string/registration path")


def check_headers(s: dict[str, str], h: dict[str, str]) -> None:
    # These patterns check declarations in the owning headers, not a copied ABI.
    declarations = {
        HEADERS[0]: (
            r'bool\s+compute_touch_layout\s*\(\s*const TouchLayoutRequest&\s+request,\s*TouchLayout&\s+out_layout,',
            r'bool\s+pointer_down\(std::int32_t pointer_id, int x, int y\) noexcept',
            r'bool\s+pointer_move\(std::int32_t pointer_id, int x, int y\) noexcept',
            r'bool\s+pointer_up\(std::int32_t pointer_id\) noexcept',
            r'bool\s+pointer_cancel\(std::int32_t pointer_id\) noexcept',
            r'void\s+set_layout\(const TouchLayout& layout\) noexcept',
            r'TouchControlSnapshot\s+snapshot\(\) const noexcept',
            r'void\s+reset\(\) noexcept',
        ),
        HEADERS[1]: (
            r'WidescreenLayout\s+compute_widescreen_layout\(\s*int window_w, int window_h, const WidescreenLayoutConfig& config, bool is_rtl\)',
        ),
        HEADERS[2]: (r'struct ClassicCutsceneView\s*\{', r'std::string body_logical_revealed\{\}',
                     r'bool right_to_left = false'),
    }
    for name, patterns in declarations.items():
        header = without_comments(h[name])
        for pattern in patterns:
            require(re.search(pattern, header, re.S) is not None, f"engine API drift in {name}: {pattern}")
    core = without_comments(s["jni/classic_android_state.hpp"])
    for name in HEADERS:
        has(core, '#include "captain/' + name + '"')
    has(core, 'captain::agy::TouchLayoutRequest', 'captain::agy::TouchControlState',
        'captain::agy::compute_touch_layout', 'captain::agy::compute_widescreen_layout',
        'captain::ClassicCutsceneView', 'body_logical_revealed', 'right_to_left',
        '.safe_insets', '.preferences.left_handed_flip', '.is_rtl', '.hud.dialogue_banner',
        '.pointer_down(', '.pointer_move(', '.pointer_up(', '.pointer_cancel(', '.reset()')
    for constant, value in {"Right": 1, "Left": 2, "Down": 4, "Up": 8,
                            "Start": 16, "Select": 32, "B": 64, "A": 128}.items():
        match = re.search(r'kTouchButton' + constant + r'\s*=\s*(0x[0-9a-fA-F]+)u', h[HEADERS[0]])
        require(match is not None and int(match[1], 16) == value, "NES bit-order drift")


def check_single_player_boundary(s: dict[str, str], _: dict[str, str]) -> None:
    forbidden_tokens = (
        "classic_online_",
        "DatagramSocket",
        "ServerSocket",
        "java.net.Socket",
        "sys/socket.h",
        "winsock2.h",
        "android.permission.INTERNET",
        "ACCESS_NETWORK_STATE",
    )
    for name, content in s.items():
        if not name.endswith((".kt", ".cpp", ".hpp", ".kts", ".xml")):
            continue
        cleaned = without_comments(content)
        for token in forbidden_tokens:
            require(token not in cleaned, f"online/network coupling forbidden in single-player scaffold ({name}): {token}")


def check_touch(s: dict[str, str], _: dict[str, str]) -> None:
    overlay = without_comments(s[KOTLIN + "TouchOverlayView.kt"])
    has(overlay, 'GEOMETRY_WORDS = 35', 'SCHEMA_VERSION = 1', 'getPointerId(',
        'event.pointerCount', 'event.actionIndex', 'MotionEvent.ACTION_POINTER_DOWN',
        'MotionEvent.ACTION_POINTER_UP', 'MotionEvent.ACTION_CANCEL',
        'MotionEvent.ACTION_MOVE', 'WindowInsets.Type.systemBars()',
        'WindowInsets.Type.displayCutout()', 'setOnApplyWindowInsetsListener',
        'onSizeChanged', 'onDetachedFromWindow', 'releaseAllPointers',
        'nativeReset()', 'nativeConfigure(', 'nativePointer(', 'isFinite()')
    has(overlay, 'rootWindowInsets', 'getLocationInWindow(', 'lastRequest.contentEquals(request)',
        'moveOtherPointers(event)', 'maxPanelHeight', 'textBridge.panelHeightPx',
        'intArrayOf(0x0f, 0x80, 0x40)', 'intArrayOf(0x10, 0x20, 0x100)')
    require(len(re.findall(r'\bmoveOtherPointers\(event\)', overlay)) == 2,
            "both pointer down/up transitions must refresh other fingers")
    require(not re.search(r'geometry\s*=\s*if\s*\(width\s*>\s*0', overlay),
            "zero-size views must invalidate the native layout too")
    core = without_comments(s["jni/classic_android_state.hpp"])
    has(core, 'kGeometryWords = 35', 'kGeometryVersion = 1',
        'if (!active_ || !configured_)', 'configured_ = false', 'controls_.reset()',
        'pitch.x += touch.safe_area.x', 'pitch.y += touch.safe_area.y',
        'view.right_to_left = language == 1', 'ClassicStoryProvenance::provisional_demo')
    activity = without_comments(s[KOTLIN + "ClassicActivity.kt"])
    has(activity, ': SDLActivity()', 'arrayOf("SDL2", "classic_android")',
        'onPause', 'onResume', 'onDestroy', 'onWindowFocusChanged',
        'onConfigurationChanged', 'nativeSetActive(false)', 'releaseAllPointers()',
        'String(nativeLogicalText(', 'Charsets.UTF_8', 'resumed && hasFocus',
        'resumed && hasWindowFocus()', 'resumed = false',
        'else -> "ar"', '"en" -> 0', '"ja" -> 2', 'it in 0..2')
    bridge = without_comments(s["jni/classic_android_bridge.cpp"])
    require('SDL_WINDOWEVENT_FOCUS_LOST' not in bridge and 'SDL_APP_WILLENTERBACKGROUND' not in bridge,
            "queued SDL loss events must not overwrite UI lifecycle state or fresh captures")
    hint = 'SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight")'
    has(bridge, hint)
    require(bridge.index(hint) < bridge.index('SDL_CreateWindow('), "landscape hint must precede window creation")


def check_rtl(s: dict[str, str], _: dict[str, str]) -> None:
    text = without_comments(s[KOTLIN + "ArabicRtlTextBridge.kt"])
    has(text, 'StaticLayout.Builder.obtain(', '.setTextDirection(', 'TextDirectionHeuristics.RTL',
        'TextDirectionHeuristics.LTR', 'Layout.Alignment.ALIGN_NORMAL', '.setIncludePad(true)',
        '.setBreakStrategy(Layout.BREAK_STRATEGY_HIGH_QUALITY)',
        '.setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE)',
        'Locale.forLanguageTag(languageTag)', 'textLocale', 'clipRect(', '.draw(canvas)')
    has(text, 'maxHeightPx', 'panelHeightPx', 'firstLine.height', 'current.height',
        'TextUtils.TruncateAt.END', '.setMaxLines(', 'getLineForVertical(', 'panelHeightPx = 0')
    overlay = without_comments(s[KOTLIN + "TouchOverlayView.kt"])
    has(overlay, 'LAYOUT_DIRECTION_RTL', 'TEXT_DIRECTION_RTL', 'LAYOUT_DIRECTION_LTR', 'TEXT_DIRECTION_LTR')
    combined = text + overlay + without_comments(s["jni/classic_android_bridge.cpp"])
    require(not re.search(r'\b(?:reversed|reverse|shape_arabic_utf8|reorder_bidi_visual_line_utf8)\s*\(', combined),
            "Android must receive logical text without double shaping/reversal")
    require('body_visual_lines' not in without_comments(s["jni/classic_android_state.hpp"]),
            "pre-reordered story lines must not feed StaticLayout")


def check_readme(s: dict[str, str], _: dict[str, str]) -> None:
    has(s["README.md"], 'host-verified scaffold, not on-device hardware qualified',
        'Overall project progress is unmeasured', 'StaticLayout', '2.30.12',
        'not an Android compilation', '2026-12-02')


CHECKS = (
    ("required source files", check_required), ("all Android manifests", check_manifests),
    ("single-player offline boundary", check_single_player_boundary),
    ("standalone Gradle wiring", check_gradle), ("standalone CMake wiring", check_cmake),
    ("all Kotlin/JNI signatures and SDL entry point", check_jni),
    ("actual C++ engine header API alignment", check_headers),
    ("touch protocol, insets and lifecycle", check_touch), ("StaticLayout and RTL flags", check_rtl),
    ("honest qualification documentation", check_readme),
)


def negative_tests(s: dict[str, str], h: dict[str, str]) -> None:
    mutations = (
        (check_manifests, "AndroidManifest.xml", 'supportsRtl="true"', 'supportsRtl="false"'),
        (check_manifests, "AndroidManifest.xml", 'usesCleartextTraffic="false"', 'usesCleartextTraffic="true"'),
        (check_manifests, "AndroidManifest.xml", 'org.captain.classic.ClassicActivity', 'wrong.Client'),
        (check_single_player_boundary, "jni/classic_android_bridge.cpp", '#include <SDL.h>', '#include <SDL.h>\n#include <sys/socket.h>'),
        (check_single_player_boundary, KOTLIN + "ClassicActivity.kt", 'import android.os.Bundle', 'import android.os.Bundle\nimport java.net.Socket'),
        (check_jni, KOTLIN + "ClassicActivity.kt", 'nativeSetActive(active: Boolean)', 'nativeSetActive(active: Int)'),
        (check_jni, "jni/classic_android_bridge.cpp", 'JNIEXPORT jbyteArray', 'JNIEXPORT jintArray'),
        (check_jni, KOTLIN + "ClassicActivity.kt", 'private external fun nativeLogicalText(language: Int): ByteArray',
         'private external fun nativeLogicalText(language: Int): ByteArray\n    private external fun nativeUnbound()'),
        (check_jni, "jni/classic_android_bridge.cpp", '#include <jni.h>',
         '#include <jni.h>\nJNIEXPORT void JNICALL Java_unbound(JNIEnv* env, jobject self) {}'),
        (check_rtl, KOTLIN + "ArabicRtlTextBridge.kt", 'TextDirectionHeuristics.RTL', 'TextDirectionHeuristics.FIRSTSTRONG_LTR'),
        (check_rtl, KOTLIN + "ArabicRtlTextBridge.kt", 'Locale.forLanguageTag(languageTag)', 'Locale.US'),
        (check_touch, KOTLIN + "TouchOverlayView.kt", 'MotionEvent.ACTION_CANCEL', 'MotionEvent.ACTION_OUTSIDE'),
        (check_touch, KOTLIN + "TouchOverlayView.kt", 'intArrayOf(0x0f, 0x80, 0x40)', 'intArrayOf(0x0f, 0x40, 0x80)'),
        (check_touch, KOTLIN + "ClassicActivity.kt", 'else -> "ar"', 'else -> "en"'),
        (check_cmake, "CMakeLists.txt", 'classic_agy_touch_controls.cpp', 'missing_touch.cpp'),
        (check_touch, KOTLIN + "ClassicActivity.kt", 'resumed && hasFocus', 'hasFocus'),
        (check_touch, KOTLIN + "TouchOverlayView.kt", 'moveOtherPointers(event)', 'missingPointerSync(event)'),
        (check_touch, KOTLIN + "TouchOverlayView.kt", 'lastRequest.contentEquals(request)', 'true'),
        (check_rtl, KOTLIN + "ArabicRtlTextBridge.kt", 'firstLine.height', '1'),
    )
    for check, name, before, after in mutations:
        require(before in s[name], f"ineffective verifier self-test: {before}")
        changed = dict(s)
        changed[name] = s[name].replace(before, after)
        try:
            check(changed, h)
        except (Invalid, ET.ParseError):
            continue
        raise Invalid(f"verifier accepted broken contract: {before}")
    changed_headers = dict(h)
    changed_headers[HEADERS[0]] = h[HEADERS[0]].replace('pointer_cancel', 'missing_cancel')
    try:
        check_headers(s, changed_headers)
    except Invalid:
        pass
    else:
        raise Invalid("verifier accepted engine API drift")
    for name, raw in (("private.nes", b"text"), ("save.state108", b"text"),
                      ("hidden.cpp", b"NES\x1a"), ("hidden.md", b"MZ"),
                      ("hidden.kt", b"text\x00data"), ("archive.jar", b"PK\x03\x04")):
        try:
            source_only(name, raw)
        except Invalid:
            continue
        raise Invalid(f"verifier accepted forbidden file: {name}")


def host_contract() -> None:
    configured = os.environ.get("CXX")
    compiler = ([configured] if configured and Path(configured).is_file() else shlex.split(configured or ""))
    if not compiler:
        found = next((shutil.which(c) for c in ("c++", "g++", "clang++", "cl") if shutil.which(c)), None)
        require(found is not None, "--host requires a C++17 compiler; set CXX")
        compiler = [found]
    with tempfile.TemporaryDirectory(prefix=".host-verify-", dir=ROOT) as directory:
        temp = Path(directory)
        require(temp.resolve().parent == ROOT, "host temporary directory escaped owned scaffold")
        executable = temp / ("host_contract.exe" if os.name == "nt" else "host_contract")
        inputs = [ROOT / "tests/host_client_contract.cpp",
                  REPO / "engine/src/classic_agy_touch_controls.cpp",
                  REPO / "engine/src/classic_agy_widescreen_layout.cpp"]
        if Path(compiler[0]).name.lower() in ("cl", "cl.exe"):
            args = ["/nologo", "/std:c++17", "/EHsc", "/utf-8", "/W4", "/WX",
                    "/I" + str(REPO / "engine/include"), "/I" + str(ROOT / "jni"),
                    "/Fe:" + str(executable)]
        else:
            args = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(REPO / "engine/include"),
                    "-I", str(ROOT / "jni"), "-o", str(executable)]
        environment = dict(os.environ, TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
        for command in (compiler + args + [str(p) for p in inputs], [str(executable)]):
            result = subprocess.run(command, cwd=temp, env=environment, capture_output=True,
                                    text=True, encoding="utf-8", errors="replace", timeout=45)
            require(result.returncode == 0, "host contract failed:\n" + result.stdout + result.stderr)
        print("       " + result.stdout.strip())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", action="store_true", help="also compile/run the portable native adapter")
    args = parser.parse_args()
    passed = 0
    failed = 0

    def run(name, action):
        nonlocal passed, failed
        try:
            action()
        except (Invalid, KeyError, OSError, ET.ParseError, subprocess.SubprocessError) as exc:
            failed += 1
            print(f"FAIL {name}: {exc}")
        else:
            passed += 1
            print(f"PASS {name}")

    try:
        owned = sources()
        headers = {name: (REPO / "engine/include/captain" / name).read_text(encoding="utf-8") for name in HEADERS}
    except (Invalid, OSError) as exc:
        print(f"FAIL source/privacy scan: {exc}\n0% PASS")
        return 1
    run("zero forbidden ROM/binary files (entire owned tree)", lambda: sources())
    for name, check in CHECKS:
        run(name, lambda check=check: check(owned, headers))
    run("negative verifier cases (JNI/API/RTL/manifest/touch/binaries)", lambda: negative_tests(owned, headers))
    if args.host:
        run("compiled native adapter contract", host_contract)
        run("zero retained binary/ROM files after host test", lambda: sources())
    total = passed + failed
    print(f"\n{passed}/{total} checks: {100 * passed // total}% PASS")
    print("Scope: host source/contract verification; not on-device hardware qualified.")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
