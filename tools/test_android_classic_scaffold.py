#!/usr/bin/env python3
"""Unit tests for the single-player Android Classic scaffold and verifier."""
from __future__ import annotations

import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import sys
import unittest
import xml.etree.ElementTree as ET

sys.dont_write_bytecode = True

REPO_ROOT = Path(__file__).resolve().parent.parent
ANDROID_DIR = REPO_ROOT / "platforms" / "android-classic"
VERIFIER_PATH = ANDROID_DIR / "verify_android_scaffold.py"


def _load_verifier():
    spec = importlib.util.spec_from_file_location("verify_android_scaffold", VERIFIER_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Unable to load {VERIFIER_PATH}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


verifier = _load_verifier()


class AndroidClassicScaffoldTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.sources = verifier.sources()
        cls.headers = {
            name: (REPO_ROOT / "engine" / "include" / "captain" / name).read_text(encoding="utf-8")
            for name in verifier.HEADERS
        }

    def test_all_source_checks_and_negative_contracts_pass(self) -> None:
        self.assertGreaterEqual(len(self.sources), len(verifier.REQUIRED))
        for name, check in verifier.CHECKS:
            with self.subTest(check=name):
                check(self.sources, self.headers)
        verifier.negative_tests(self.sources, self.headers)

    def test_single_player_offline_contract_rejects_permissions_and_sockets(self) -> None:
        bad_manifest = dict(self.sources)
        bad_manifest["AndroidManifest.xml"] = bad_manifest["AndroidManifest.xml"].replace(
            "<application",
            '<uses-permission android:name="android.permission.INTERNET" />\n    <application',
        )
        with self.assertRaises(verifier.Invalid):
            verifier.check_manifests(bad_manifest, self.headers)

        bad_online = dict(self.sources)
        bad_online["jni/classic_android_bridge.cpp"] += "\n// test\nvoid fake() { int classic_online_room = 1; }\n"
        with self.assertRaises(verifier.Invalid):
            verifier.check_single_player_boundary(bad_online, self.headers)

        bad_kotlin_net = dict(self.sources)
        kt_key = verifier.KOTLIN + "ClassicActivity.kt"
        bad_kotlin_net[kt_key] += "\nfun bad() { val s = DatagramSocket() }\n"
        with self.assertRaises(verifier.Invalid):
            verifier.check_single_player_boundary(bad_kotlin_net, self.headers)

    def test_jni_and_rtl_contracts_reject_mismatches(self) -> None:
        methods = verifier.kotlin_jni(self.sources)
        self.assertEqual(len(methods), 5)
        self.assertIn("Java_org_captain_classic_ClassicActivity_nativeLogicalText", methods)
        self.assertIn("Java_org_captain_classic_TouchOverlayView_nativeConfigure", methods)

        bad_rtl = dict(self.sources)
        rtl_key = verifier.KOTLIN + "ArabicRtlTextBridge.kt"
        bad_rtl[rtl_key] = bad_rtl[rtl_key].replace("TextDirectionHeuristics.RTL", "TextDirectionHeuristics.LTR")
        with self.assertRaises(verifier.Invalid):
            verifier.check_rtl(bad_rtl, self.headers)

        bad_pre_reversed = dict(self.sources)
        bad_pre_reversed["jni/classic_android_state.hpp"] += "\n// marker\nstruct Dummy { int body_visual_lines; };\n"
        with self.assertRaises(verifier.Invalid):
            verifier.check_rtl(bad_pre_reversed, self.headers)

        bad_mask = dict(self.sources)
        touch_key = verifier.KOTLIN + "TouchOverlayView.kt"
        bad_mask[touch_key] = bad_mask[touch_key].replace("0x10, 0x20, 0x100", "0x10, 0x20, 0x80")
        with self.assertRaises(verifier.Invalid):
            verifier.check_touch(bad_mask, self.headers)

        bad_xml = dict(self.sources)
        bad_xml["AndroidManifest.xml"] = "<manifest>"
        with self.assertRaises(ET.ParseError):
            verifier.check_manifests(bad_xml, self.headers)

    def test_cli_verifier_runs_cleanly_and_host_contract_when_compiler_available(self) -> None:
        proc = subprocess.run(
            [sys.executable, "-B", str(VERIFIER_PATH)],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=30,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("100% PASS", proc.stdout)

        has_cxx = bool(os.environ.get("CXX")) or any(
            shutil.which(c) for c in ("c++", "g++", "clang++", "cl")
        )
        if has_cxx:
            host_proc = subprocess.run(
                [sys.executable, "-B", str(VERIFIER_PATH), "--host"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=60,
            )
            self.assertEqual(host_proc.returncode, 0, host_proc.stdout + host_proc.stderr)
            self.assertIn("native adapter contracts PASS", host_proc.stdout)
            self.assertIn("14/14 checks: 100% PASS", host_proc.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
