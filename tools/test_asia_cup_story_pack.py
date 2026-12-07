#!/usr/bin/env python3
"""Offline validation and integration suite for examples/asia-cup-story-pack."""

from __future__ import annotations

import json
from pathlib import Path
import re
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools import audit_mod_kit_readiness as readiness_audit
from tools import classic_creator_studio as studio
from tools import classic_mod_validator as validator

PACK_DIR = REPO_ROOT / "examples" / "asia-cup-story-pack"
ARABIC_RE = re.compile(r"[\u0600-\u06FF\u0750-\u077F\u08A0-\u08FF]")
JAPANESE_RE = re.compile(r"[\u3040-\u309F\u30A0-\u30FF\u4E00-\u9FFF]")


class AsiaCupStoryPackTests(unittest.TestCase):
    def test_zero_rom_validator_and_readiness_audit_pass_cleanly(self) -> None:
        self.assertTrue(PACK_DIR.is_dir(), f"Missing pack directory: {PACK_DIR}")

        scan_report = studio.scan_pack_tree(PACK_DIR)
        self.assertTrue(scan_report.passed, f"Safety violations: {scan_report.violations}")

        val_report = validator.validate_pack(PACK_DIR)
        self.assertTrue(val_report["valid"], f"classic_mod_validator failed: {val_report['errors']}")
        self.assertEqual(val_report["errors"], [])

        ready_report = readiness_audit.audit_mod_kit(PACK_DIR, run_release_gate=True)
        self.assertTrue(ready_report["ready"], f"Readiness audit failed: {ready_report}")
        self.assertEqual(ready_report["summary"]["fail"], 0, ready_report["checks"])
        self.assertEqual(ready_report["summary"]["warn"], 0, ready_report["checks"])
        self.assertEqual(ready_report["pack_id"], "expansion.asia-cup.story-pack")

    def test_story_pack_scenes_overrides_and_triggers_consistency(self) -> None:
        story_doc = json.loads((PACK_DIR / "story_pack.json").read_text(encoding="utf-8"))
        triggers_doc = json.loads((PACK_DIR / "triggers.json").read_text(encoding="utf-8"))

        scenes = story_doc.get("scenes", [])
        self.assertGreaterEqual(len(scenes), 8)
        scene_ids = {sc["scene_id"] for sc in scenes}
        self.assertIn(story_doc.get("entry_scene_id"), scene_ids)

        graph = studio.analyze_story_branch_graph(PACK_DIR / "story_pack.json", strict_orphans=True)
        self.assertTrue(graph["ok"], graph)
        self.assertEqual(graph["orphan_scenes"], [])
        self.assertEqual(graph["broken_targets"], [])

        # Every trigger cutscene target must resolve to a valid scene in story_pack.json.
        rules = triggers_doc.get("rules", [])
        self.assertGreaterEqual(len(rules), 4)
        for rule in rules:
            for action in rule.get("then", []):
                if action.get("kind") == "play_cutscene":
                    self.assertIn(action.get("scene_id"), scene_ids)

        # Verify campaign beat overrides for Stages 17..21 (Asian Cup Qualifiers / Final).
        overrides = story_doc.get("overrides", [])
        self.assertGreaterEqual(len(overrides), 5)
        stages = {ov["stage"] for ov in overrides}
        self.assertTrue({17, 18, 19, 20, 21}.issubset(stages))
        for ov in overrides:
            self.assertIn(ov["kind"], {"pre_match", "halftime", "rival_showdown", "post_match"})
            for lang, pat in (("en", None), ("ar", ARABIC_RE), ("ja", JAPANESE_RE)):
                txt = ov["text"][lang]
                self.assertTrue(isinstance(txt, str) and txt.strip())
                if pat is not None:
                    self.assertIsNotNone(pat.search(txt), f"{ov['beat_id']} [{lang}] missing script: {txt!r}")

    def test_tactical_scripts_roster_and_optional_boss_events(self) -> None:
        scripts_bytes = (PACK_DIR / "scripts.json").read_bytes()
        diag = studio.validate_script_pack_json(scripts_bytes)
        self.assertTrue(diag["valid"], f"scripts.json invalid: {diag['errors']}")
        self.assertEqual(diag["enabled_count"], 3)
        self.assertGreaterEqual(diag["variable_count"], 8)

        scripts_doc = json.loads(scripts_bytes.decode("utf-8"))
        halftime_scripts = [s for s in scripts_doc["scripts"] if s["hook"] == "on_halftime"]
        self.assertEqual(len(halftime_scripts), 1)
        self.assertIn("difficulty_id != 0", halftime_scripts[0]["source"])

        roster_doc = json.loads((PACK_DIR / "roster_override.json").read_text(encoding="utf-8"))
        self.assertEqual(roster_doc["target_mode"], "classic_override")
        actor_ids = {p["actor_id"] for p in roster_doc["players"]}
        self.assertTrue({1, 2, 3, 32, 33, 35, 36, 37}.issubset(actor_ids))

        boss_doc = json.loads((PACK_DIR / "boss_events.json").read_text(encoding="utf-8"))
        self.assertEqual(boss_doc["schema_version"], 1)
        emitters = {e["id"] for e in boss_doc.get("particle_emitters", [])}
        zones = {z["id"] for z in boss_doc.get("pitch_zones", [])}
        self.assertTrue(emitters and zones)
        for rule in boss_doc.get("rules", []):
            self.assertTrue(rule.get("enabled", False))
            if "emitter_id" in rule:
                self.assertIn(rule["emitter_id"], emitters)
            if "required_zone" in rule:
                self.assertIn(rule["required_zone"], zones)
        pcts = [k["progress_pct"] for k in boss_doc.get("lighting_schedule", [])]
        self.assertEqual(pcts, sorted(pcts))
        self.assertEqual(pcts[0], 0)
        self.assertEqual(pcts[-1], 100)

    def test_creator_studio_import_and_reexport_roundtrip(self) -> None:
        bundle = studio.import_classic_mod_bundle(PACK_DIR)
        project = bundle["project"]
        self.assertEqual(project.manifest.to_dict()["pack_id"], "expansion.asia-cup.story-pack")
        self.assertEqual(len(project.scenes), 9)
        self.assertEqual(bundle["rules_config"]["preset"], "story")
        self.assertEqual(bundle["shader_preset"]["id"], "crt_scanlines")

        audit = studio.run_studio_self_audit(project)
        self.assertTrue(audit["ok"], audit["formatted_report"])
        self.assertTrue(audit["validator_ready"])

        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "asia_cup_reexport"
            studio.export_classic_mod_pack(project, dest)
            rep = validator.validate_pack(dest)
            self.assertTrue(rep["valid"], rep["errors"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
