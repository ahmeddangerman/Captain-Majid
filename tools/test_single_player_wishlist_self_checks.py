#!/usr/bin/env python3
"""Unit tests for tools/check_single_player_wishlist_self_checks.py (QA Gate 60+ helper)."""
from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import check_single_player_wishlist_self_checks as gate60  # noqa: E402


class SinglePlayerWishlistSelfChecksTests(unittest.TestCase):
    def test_gate60_runs_cleanly_in_offline_mode(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            empty_build = Path(tmp) / "empty_build"
            empty_build.mkdir()
            report = gate60.run_wishlist_self_checks(REPO_ROOT, empty_build)
            self.assertTrue(report["ok"], report)
            self.assertEqual(report["failed"], 0)
            by_id = {c["id"]: c for c in report["checks"]}
            self.assertEqual(by_id["host_self_check_parity"]["status"], "skip")
            self.assertEqual(by_id["wishlist_cpp_self_checks"]["status"], "skip")
            self.assertEqual(by_id["mod_and_asia_cup_packs"]["status"], "pass")
            self.assertEqual(by_id["android_single_player_contract"]["status"], "pass")
            self.assertEqual(by_id["portable_launcher_and_chiptune"]["status"], "pass")

    def test_gate60_require_flags_fail_closed_when_missing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            empty_build = Path(tmp) / "empty_build"
            empty_build.mkdir()
            report = gate60.run_wishlist_self_checks(
                REPO_ROOT,
                empty_build,
                require_wishlist_binaries=True,
                require_live_hosts=True,
            )
            self.assertFalse(report["ok"])
            self.assertEqual(report["failed"], 2)

    def test_gate60_validates_asia_cup_pack_and_rejects_broken_pack(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "repo"
            shutil.copytree(REPO_ROOT / "examples", root / "examples")
            asia_dir = root / "examples" / "asia-cup-story-pack"
            shutil.rmtree(asia_dir, ignore_errors=True)
            asia_dir.mkdir(parents=True, exist_ok=True)
            (asia_dir / "manifest.json").write_text(
                json.dumps({
                    "schema_version": 1,
                    "pack_id": "test.asia.cup",
                    "version": "1.0.0",
                    "title": {"en": "Asian Cup", "ar": "بطولة آسيا", "ja": "アジア杯"},
                    "description": {"en": "Asian Cup Story", "ar": "قصة بطولة آسيا", "ja": "アジア杯ストーリー"},
                    "author": "QA",
                    "license": "MIT",
                    "target_engine_api": "1.0.0",
                    "layers": {"dialogue": "story_pack.json"},
                }, ensure_ascii=False),
                encoding="utf-8",
            )
            (asia_dir / "story_pack.json").write_text(
                json.dumps({
                    "format_version": 1,
                    "script_id": "asia_cup",
                    "entry_scene_id": "stage17",
                    "scenes": [
                        {
                            "scene_id": "stage17",
                            "default_bgm_cue": "world_youth_match",
                            "lines": [{
                                "speaker": {"en": "Tsubasa", "ar": "تسوباسا", "ja": "翼"},
                                "body": {"en": "Stage 17!", "ar": "المرحلة \u206617\u2069!", "ja": "ステージ17！"},
                                "choices": [{
                                    "choice_id": "next",
                                    "label": {"en": "Advance", "ar": "تقدم", "ja": "進む"},
                                    "next_scene_id": "stage18",
                                }],
                            }],
                        },
                        {
                            "scene_id": "stage18",
                            "default_bgm_cue": "victory_fanfare",
                            "lines": [{
                                "speaker": {"en": "Misaki", "ar": "ميساكي", "ja": "岬"},
                                "body": {"en": "Quarterfinal!", "ar": "ربع النهائي!", "ja": "準々決勝！"},
                            }],
                        },
                    ],
                }, ensure_ascii=False),
                encoding="utf-8",
            )
            ok_chk = gate60.check_mod_and_asia_cup_packs(root, require_asia_cup=True)
            self.assertEqual(ok_chk["status"], "pass", ok_chk)
            self.assertEqual(ok_chk["asia_cup_state"], "verified")

            # Break a story choice target -> must fail closed
            broken_story = json.loads((asia_dir / "story_pack.json").read_text(encoding="utf-8"))
            broken_story["scenes"][0]["lines"][0]["choices"][0]["next_scene_id"] = "nonexistent"
            (asia_dir / "story_pack.json").write_text(json.dumps(broken_story, ensure_ascii=False), encoding="utf-8")
            bad_chk = gate60.check_mod_and_asia_cup_packs(root, require_asia_cup=True)
            self.assertEqual(bad_chk["status"], "fail")

    def test_gate60_host_parity_and_cli_json_when_hosts_present(self) -> None:
        cand_dirs = [
            REPO_ROOT / "build" / "task013-msvc-final",
            Path(r"F:\Captain Tsubasa\build\task013-msvc-final"),
        ]
        build_dir = next(
            (
                d
                for d in cand_dirs
                if (d / "captain-classic-sdl.exe").is_file() and (d / "captain-match-window.exe").is_file()
            ),
            None,
        )
        cmd = [sys.executable, "-B", str(TOOLS_DIR / "check_single_player_wishlist_self_checks.py"), "--json"]
        if build_dir is not None:
            cmd.extend(["--build-dir", str(build_dir), "--require-live-hosts"])
        proc = subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=60,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        payload = json.loads(proc.stdout)
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["failed"], 0)
        if build_dir is not None:
            by_id = {c["id"]: c for c in payload["checks"]}
            self.assertEqual(by_id["host_self_check_parity"]["status"], "pass")


if __name__ == "__main__":
    unittest.main(verbosity=2)
