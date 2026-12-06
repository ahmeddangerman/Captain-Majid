#!/usr/bin/env python3
"""Unit tests for tools/audit_campaign_story_34_stages.py."""

from __future__ import annotations

import copy
import json
import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools import audit_campaign_story_34_stages as audit


class AuditCampaignStory34StagesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        prebuilt = audit.find_prebuilt_executable()
        if prebuilt is not None:
            cls.raw_json, cls.second_json, cls.templates = audit.run_export_from_exe(prebuilt)
        else:
            cls.raw_json, cls.second_json, cls.templates = audit.compile_and_export_in_temp()
        cls.parsed_catalog = json.loads(cls.raw_json)

    def test_full_catalog_and_templates_pass(self) -> None:
        stages_ok, total_beats, total_cues, total_milestones, errors = audit.audit_catalog_json(
            self.raw_json, self.second_json
        )
        self.assertEqual(errors, [])
        self.assertEqual(stages_ok, 34)
        self.assertEqual(total_beats, 272)
        self.assertEqual(total_cues, 34)
        self.assertEqual(total_milestones, 8)

        tpl_errors: list[str] = []
        tpl_entries = audit.audit_template_exports(self.templates, tpl_errors)
        self.assertEqual(tpl_errors, [])
        self.assertEqual(tpl_entries, 272)

    def test_rejects_corrupt_and_non_deterministic_json(self) -> None:
        _, _, _, _, errs_bad = audit.audit_catalog_json("{not valid json")
        self.assertTrue(any("Invalid JSON" in e for e in errs_bad))

        _, _, _, _, errs_nondet = audit.audit_catalog_json(self.raw_json, self.raw_json + " ")
        self.assertTrue(any("Non-deterministic" in e for e in errs_nondet))

    def test_rejects_missing_stage_and_arc_mismatch(self) -> None:
        bad = copy.deepcopy(self.parsed_catalog)
        bad["stages"].pop()
        _, _, _, _, errs = audit.audit_catalog_json(json.dumps(bad, ensure_ascii=False))
        self.assertTrue(any("Expected 34 stages" in e for e in errs))
        self.assertTrue(any("Missing stages" in e for e in errs))

        bad_arc = copy.deepcopy(self.parsed_catalog)
        bad_arc["stages"][6]["arc"] = "sao_paulo"
        _, _, _, _, errs_arc = audit.audit_catalog_json(json.dumps(bad_arc, ensure_ascii=False))
        self.assertTrue(any("expected arc 'japan_youth'" in e for e in errs_arc))

    def test_rejects_arabic_rtl_and_japanese_script_violations(self) -> None:
        # Un-isolated ASCII digit in Arabic text
        bad_digit = copy.deepcopy(self.parsed_catalog)
        bad_digit["stages"][0]["beats"][0]["text"]["ar"] = "المرحلة 1 بدون عزل"
        _, _, _, _, errs_digit = audit.audit_catalog_json(
            json.dumps(bad_digit, ensure_ascii=False)
        )
        self.assertTrue(any("un-isolated ASCII/digit" in e for e in errs_digit))

        # Unbalanced U+2066..U+2069 isolate
        bad_iso = copy.deepcopy(self.parsed_catalog)
        bad_iso["stages"][0]["beats"][0]["text"]["ar"] = "المرحلة \u20661 بدون إغلاق"
        _, _, _, _, errs_iso = audit.audit_catalog_json(json.dumps(bad_iso, ensure_ascii=False))
        self.assertTrue(any("unclosed directional isolate" in e for e in errs_iso))

        # Missing Arabic script
        bad_ar = copy.deepcopy(self.parsed_catalog)
        bad_ar["stages"][0]["beats"][0]["text"]["ar"] = "\u2066No Arabic here\u2069"
        _, _, _, _, errs_ar = audit.audit_catalog_json(json.dumps(bad_ar, ensure_ascii=False))
        self.assertTrue(any("missing genuine Arabic Unicode script" in e for e in errs_ar))

        # Missing Japanese script
        bad_ja = copy.deepcopy(self.parsed_catalog)
        bad_ja["stages"][0]["beats"][0]["text"]["ja"] = "English only"
        _, _, _, _, errs_ja = audit.audit_catalog_json(json.dumps(bad_ja, ensure_ascii=False))
        self.assertTrue(any("missing genuine Japanese Kana/Kanji script" in e for e in errs_ja))

        # U+FFFD replacement character
        bad_fffd = copy.deepcopy(self.parsed_catalog)
        bad_fffd["stages"][0]["beats"][0]["text"]["en"] = "Broken\ufffdtext"
        _, _, _, _, errs_fffd = audit.audit_catalog_json(
            json.dumps(bad_fffd, ensure_ascii=False)
        )
        self.assertTrue(any("U+FFFD" in e for e in errs_fffd))

    def test_rejects_audio_dwell_expression_and_ui_budget_violations(self) -> None:
        bad = copy.deepcopy(self.parsed_catalog)
        bad["stages"][0]["beats"][0]["bgm_theme"] = "unknown_track"
        bad["stages"][0]["beats"][1]["sfx_cue"] = "unknown_sfx"
        bad["stages"][0]["beats"][2]["dwell_frames"] = 999
        bad["stages"][0]["beats"][3]["portrait_expression"] = "angry"
        bad["stages"][0]["beats"][4]["text"]["en"] = "X" * (audit.MAX_BEAT_DISPLAY_COLUMNS + 1)
        bad["stages"][0]["rival_special_cue"]["caption"]["en"] = "Y" * (
            audit.MAX_SPECIAL_CUE_DISPLAY_COLUMNS + 1
        )
        _, _, _, _, errs = audit.audit_catalog_json(json.dumps(bad, ensure_ascii=False))
        self.assertTrue(any("invalid bgm_theme" in e for e in errs))
        self.assertTrue(any("invalid sfx_cue" in e for e in errs))
        self.assertTrue(any("dwell_frames" in e for e in errs))
        self.assertTrue(any("invalid portrait_expression" in e for e in errs))
        self.assertTrue(any("exceed UI box budget" in e for e in errs))

    def test_rejects_duplicate_milestone_page_and_bad_template_slice(self) -> None:
        bad_ms = copy.deepcopy(self.parsed_catalog)
        bad_ms["milestone_scenes"][0]["pages"][1]["text"] = copy.deepcopy(
            bad_ms["milestone_scenes"][0]["pages"][0]["text"]
        )
        _, _, _, _, errs_ms = audit.audit_catalog_json(json.dumps(bad_ms, ensure_ascii=False))
        self.assertTrue(any("duplicate consecutive page dialogue text" in e for e in errs_ms))

        tpl_errs: list[str] = []
        audit.audit_template_exports([(1, 6, '{"stage_start":1,"stage_end":6,"overrides":[]}')], tpl_errs)
        self.assertTrue(any("expected 48 override entries" in e for e in tpl_errs))

    def test_audits_story_flow_state_json_and_rejects_bad_choices(self) -> None:
        valid_state = {
            "stage": 6,
            "opponent_team_id": 8,
            "arc": "sao_paulo",
            "arc_title": "ساو باولو",
            "stage_title": "النهائي",
            "opponent_name": "فلامنغو",
            "phase": "post_match",
            "score_condition": "defeat_retry",
            "language": "ar",
            "right_to_left": True,
            "active": True,
            "skippable": True,
            "skipped": False,
            "auto_advance_enabled": True,
            "page_index": 0,
            "page_count": 1,
            "scene_or_beat_id": "stage_06_post_match_defeat_retry",
            "speaker_id": "tsubasa",
            "speaker_name": "تسوباسا",
            "portrait_expression": "exhausted",
            "bgm_theme": "defeat_reflect",
            "sfx_cue": "whistle_long",
            "dwell_frames": 180,
            "dwell_frames_remaining": 180,
            "text": "سننهض مجدداً في المرة القادمة!",
            "password_prompt_open": True,
            "last_choice_action": "view_campaign_password",
            "choices": [
                {
                    "action": "retry_match",
                    "enabled": True,
                    "right_to_left": True,
                    "label": "إعادة المباراة",
                    "label_en": "Retry Match",
                    "label_ar": "إعادة المباراة",
                    "label_ja": "試合をやり直す",
                }
            ],
        }
        self.assertEqual(
            audit.audit_story_flow_state_json(json.dumps(valid_state, ensure_ascii=False)),
            [],
        )

        bad_state = copy.deepcopy(valid_state)
        bad_state["arc"] = "world_youth"
        bad_state["choices"][0]["action"] = "invalid_action"
        bad_state["choices"][0]["label_ar"] = "No Arabic 123"
        errs = audit.audit_story_flow_state_json(json.dumps(bad_state, ensure_ascii=False))
        self.assertTrue(any("mismatch" in e for e in errs))
        self.assertTrue(any("invalid choice action" in e for e in errs))
        self.assertTrue(any("missing genuine Arabic Unicode script" in e for e in errs))


if __name__ == "__main__":
    unittest.main()
