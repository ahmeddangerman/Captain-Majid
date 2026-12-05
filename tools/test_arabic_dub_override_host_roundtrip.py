#!/usr/bin/env python3
"""End-to-end approved Arabic dub CSV override -> Mod Validator -> SDL & Win32 host roundtrip test."""

from __future__ import annotations

import argparse
import csv
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_creator_studio as studio  # noqa: E402
from tools import classic_mod_validator as validator  # noqa: E402
from tools import verify_all_offline as offline  # noqa: E402

BUILD_DIR = Path(
    os.environ.get("CAPTAIN_BUILD_DIR", str(REPO_ROOT / "build" / "task013-msvc-final"))
).resolve()


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0  # SW_HIDE
    return si


class ArabicDubOverrideHostRoundtripTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp = tempfile.TemporaryDirectory(prefix="captain_ar_dub_roundtrip_")
        cls.work = Path(cls.tmp.name)
        cls.pack = cls.work / "syn.cmjpack"
        cls.pack.write_bytes(offline.synthetic_pack())
        cls.sess = cls.work / "syn.cmjsession"
        cls.save = cls.work / "syn.cmjmatch"

        suffix = ".exe" if os.name == "nt" else ""
        cls.sdl_exe = BUILD_DIR / f"captain-classic-sdl{suffix}"
        cls.win_exe = BUILD_DIR / f"captain-match-window{suffix}"
        rt_exe = BUILD_DIR / f"match-runtime-tests{suffix}"
        lab_exe = BUILD_DIR / f"captain-match-lab{suffix}"

        if rt_exe.is_file() and lab_exe.is_file():
            subprocess.run(
                [str(rt_exe), "--write-synthetic-pass-target", str(cls.sess)],
                check=True,
                capture_output=True,
                timeout=20,
            )
            subprocess.run(
                [str(lab_exe), str(cls.pack), str(cls.sess), "--demo", "1", "6", "--save", str(cls.save)],
                check=True,
                capture_output=True,
                timeout=20,
            )

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmp.cleanup()

    def _hosts(self) -> list[tuple[str, Path, str, dict[str, str] | None]]:
        hosts: list[tuple[str, Path, str, dict[str, str] | None]] = []
        if self.sdl_exe.is_file() and self.save.is_file():
            hosts.append(("sdl", self.sdl_exe, "--lang", dict(os.environ, SDL_VIDEODRIVER="dummy")))
        if self.win_exe.is_file() and self.save.is_file():
            hosts.append(("win32", self.win_exe, "--language", None))
        if not hosts:
            self.skipTest(f"No compiled host binaries / fixtures in {BUILD_DIR}")
        return hosts

    def _run_host_render(
        self,
        exe: Path,
        extra_args: list[str],
        *,
        env: dict[str, str] | None,
        out_bmp: Path,
    ) -> subprocess.CompletedProcess[str]:
        cmd = [
            str(exe),
            str(self.pack),
            "--resume",
            str(self.save),
            "--no-audio",
            "--render-check",
            str(out_bmp),
            *extra_args,
        ]
        return subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            env=env,
            startupinfo=_win32_hidden_startupinfo(),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )

    def test_approved_arabic_dub_override_validates_and_renders_distinct_on_both_hosts(self) -> None:
        src_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        baseline_kit = self.work / "mod_kit_baseline"
        overridden_kit = self.work / "mod_kit_overridden"
        shutil.copytree(src_kit, baseline_kit)
        shutil.copytree(src_kit, overridden_kit)

        # Load & modify ONLY inside temporary copy (never mutate examples/classic_mod_kit/).
        review_csv = overridden_kit / "arabic_moves_and_ui_review.csv"
        dub_csv = overridden_kit / "arabic_dub_template.csv"
        review_rows = studio.load_arabic_moves_and_ui_review_csv(review_csv)
        with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
            dub_rows = list(csv.DictReader(fh))

        approved_move_ar = "تسديدة القيادة الذهبية المعتمدة"
        approved_actor_ar = "الكابتن ماجد الاختباري"
        approved_speaker_ar = "ماجد كامل (معتمد)"
        approved_choice_ar = "تمريرة الجناح المعتمدة"

        move_hit = False
        for row in review_rows:
            if row["id"] == "move_drive_shot":
                row["human_approved_arabic_dub"] = approved_move_ar
                row["notes"] = "QA synthetic override test"
                move_hit = True
        self.assertTrue(move_hit, "Expected move_drive_shot row in arabic_moves_and_ui_review.csv")

        review_rows.extend(
            [
                {
                    "id": "qa_story_speaker_tsubasa",
                    "category": "story_dialogue",
                    "english": "Tsubasa Ozora",
                    "japanese": "大空翼",
                    "current_arabic_draft": "تسوباسا أوزورا",
                    "human_approved_arabic_dub": approved_speaker_ar,
                    "notes": "QA temporary story speaker override",
                },
                {
                    "id": "qa_story_choice_wing",
                    "category": "story_dialogue",
                    "english": "Wing One-Two",
                    "japanese": "サイドのワンツー",
                    "current_arabic_draft": "تمريرة الجناح",
                    "human_approved_arabic_dub": approved_choice_ar,
                    "notes": "QA temporary story choice override",
                },
            ]
        )

        actor_hit = False
        for drow in dub_rows:
            tid = str(drow.get("type_id", "")).strip()
            if tid == "1":
                drow["human_arabic_dub"] = approved_actor_ar
                actor_hit = True
            elif tid.isdigit() and 2 <= int(tid) <= 20:
                drow["human_arabic_dub"] = f"اللاعب رقم {tid}"
        self.assertTrue(actor_hit, "Expected type_id=1 row in arabic_dub_template.csv")

        studio.save_arabic_moves_and_ui_review_csv(review_rows, review_csv)
        self.assertTrue(review_csv.read_bytes().startswith(b"\xef\xbb\xbf"))

        export_report = studio.export_approved_arabic_dub_overrides(
            review_rows,
            overridden_kit,
            dub_template_rows=dub_rows,
        )
        self.assertGreaterEqual(export_report["applied_count"], 4)
        self.assertGreater(export_report["story_applied"], 0)
        self.assertGreater(export_report["roster_applied"], 0)

        val_report = validator.validate_pack(overridden_kit)
        self.assertTrue(val_report.get("valid"), f"Validator rejected overridden kit: {val_report}")
        self.assertEqual(val_report.get("errors"), [])

        preview_checks = (
            ("story", "--story-preview"),
            ("story_cutscene", "--preview-story-cutscene"),
            ("xp_card", "--preview-xp-card"),
            ("match_stats", "--preview-match-stats"),
        )
        for hname, exe, lang_flag, env in self._hosts():
            plain_over_bmp = self.work / f"{hname}_overridden_plain_ar.bmp"
            p_plain = self._run_host_render(
                exe,
                ["--mod-pack", str(overridden_kit), lang_flag, "ar"],
                env=env,
                out_bmp=plain_over_bmp,
            )
            self.assertEqual(p_plain.returncode, 0, f"{hname} overridden mod plain failed: {p_plain.stderr}")
            offline.verify_bmp(plain_over_bmp)
            overridden_mode_hashes: dict[str, str] = {"plain": _sha256(plain_over_bmp)}

            for mode_tag, preview_flag in preview_checks:
                with self.subTest(host=hname, mode=mode_tag):
                    unmodded_bmp = self.work / f"{hname}_unmodded_{mode_tag}_ar.bmp"
                    baseline_bmp = self.work / f"{hname}_baseline_{mode_tag}_ar.bmp"
                    overridden_bmp1 = self.work / f"{hname}_overridden_{mode_tag}_ar_1.bmp"
                    overridden_bmp2 = self.work / f"{hname}_overridden_{mode_tag}_ar_2.bmp"
                    overridden_en_bmp = self.work / f"{hname}_overridden_{mode_tag}_en.bmp"
                    overridden_ja_bmp = self.work / f"{hname}_overridden_{mode_tag}_ja.bmp"

                    p_unmod = self._run_host_render(
                        exe,
                        [preview_flag, lang_flag, "ar"],
                        env=env,
                        out_bmp=unmodded_bmp,
                    )
                    self.assertEqual(p_unmod.returncode, 0, f"{hname} unmodded {preview_flag} failed: {p_unmod.stderr}")
                    offline.verify_bmp(unmodded_bmp)

                    p_base = self._run_host_render(
                        exe,
                        ["--mod-pack", str(baseline_kit), preview_flag, lang_flag, "ar"],
                        env=env,
                        out_bmp=baseline_bmp,
                    )
                    self.assertEqual(p_base.returncode, 0, f"{hname} baseline mod {preview_flag} failed: {p_base.stderr}")
                    offline.verify_bmp(baseline_bmp)

                    p_over1 = self._run_host_render(
                        exe,
                        ["--mod-pack", str(overridden_kit), preview_flag, lang_flag, "ar"],
                        env=env,
                        out_bmp=overridden_bmp1,
                    )
                    self.assertEqual(p_over1.returncode, 0, f"{hname} overridden mod {preview_flag} run1 failed: {p_over1.stderr}")
                    offline.verify_bmp(overridden_bmp1)

                    p_over2 = self._run_host_render(
                        exe,
                        ["--mod-pack", str(overridden_kit), preview_flag, lang_flag, "ar"],
                        env=env,
                        out_bmp=overridden_bmp2,
                    )
                    self.assertEqual(p_over2.returncode, 0, f"{hname} overridden mod {preview_flag} run2 failed: {p_over2.stderr}")
                    offline.verify_bmp(overridden_bmp2)

                    p_en = self._run_host_render(
                        exe,
                        ["--mod-pack", str(overridden_kit), preview_flag, lang_flag, "en"],
                        env=env,
                        out_bmp=overridden_en_bmp,
                    )
                    self.assertEqual(p_en.returncode, 0, f"{hname} overridden mod {preview_flag} en failed: {p_en.stderr}")
                    offline.verify_bmp(overridden_en_bmp)

                    p_ja = self._run_host_render(
                        exe,
                        ["--mod-pack", str(overridden_kit), preview_flag, lang_flag, "ja"],
                        env=env,
                        out_bmp=overridden_ja_bmp,
                    )
                    self.assertEqual(p_ja.returncode, 0, f"{hname} overridden mod {preview_flag} ja failed: {p_ja.stderr}")
                    offline.verify_bmp(overridden_ja_bmp)

                    h_unmod = _sha256(unmodded_bmp)
                    h_base = _sha256(baseline_bmp)
                    h_over1 = _sha256(overridden_bmp1)
                    h_over2 = _sha256(overridden_bmp2)
                    h_en = _sha256(overridden_en_bmp)
                    h_ja = _sha256(overridden_ja_bmp)
                    self.assertEqual(h_over1, h_over2, f"{hname} {preview_flag} overridden mod was non-deterministic")
                    self.assertNotEqual(h_over1, h_unmod, f"{hname} {preview_flag} overridden render matched un-modded default")
                    self.assertEqual(
                        len({h_en, h_over1, h_ja}),
                        3,
                        f"{hname} {preview_flag} overridden mod EN/AR/JA collided",
                    )
                    if mode_tag in ("story", "story_cutscene"):
                        self.assertNotEqual(h_over1, h_base, f"{hname} {preview_flag} overridden render matched baseline starter mod")
                    overridden_mode_hashes[mode_tag] = h_over1

            with self.subTest(host=hname, check="overridden_preview_modes_distinct"):
                self.assertEqual(
                    len(set(overridden_mode_hashes.values())),
                    1 + len(preview_checks),
                    f"{hname} overridden preview flags collided: {overridden_mode_hashes}",
                )


def main(argv: list[str] | None = None) -> int:
    global BUILD_DIR
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=BUILD_DIR,
        help="Path to compiled Classic build directory",
    )
    args, remaining = parser.parse_known_args(argv)
    BUILD_DIR = args.build_dir.resolve()
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(ArabicDubOverrideHostRoundtripTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
