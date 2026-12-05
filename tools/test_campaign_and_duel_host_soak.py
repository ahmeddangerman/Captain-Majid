#!/usr/bin/env python3
"""Duel preview, campaign intro EN/AR(RTL)/JA determinism & campaign/save soak."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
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

from tools import verify_all_offline as offline  # noqa: E402

BUILD_DIR = Path(
    os.environ.get("CAPTAIN_BUILD_DIR", str(REPO_ROOT / "build" / "task013-msvc-final"))
).resolve()

LANGUAGES = ("en", "ar", "ja")
# crisp_pixel is the sharp-pixel shader preset in classic_agy_shader_presets.cpp.
SHARP_SHADER_PRESET = "crisp_pixel"


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0  # SW_HIDE
    return si


class CampaignAndDuelHostSoakTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp = tempfile.TemporaryDirectory(prefix="captain_campaign_duel_soak_")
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
            # Ensure ball-owner slot 2 starts with healthy Guts (>= 100) so
            # --preview-low-guts demonstrably transitions the stamina card on both hosts.
            raw_sess = bytearray(cls.sess.read_bytes())
            field_idx = raw_sess.find(b"CMJFIELD1")
            if field_idx >= 0:
                struct.pack_into("<BBH", raw_sess, field_idx + 23 + 2 * 4, 1, 5, 700)
                cls.sess.write_bytes(bytes(raw_sess))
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
        # Place --no-audio --render-check <bmp> first and use SW_HIDE on Windows
        # so errors write to stderr without opening a blocking MessageBoxW.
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

    def test_duel_preview_and_campaign_intro_trilingual_determinism(self) -> None:
        modes = (
            ("duel_preview", "--duel-preview"),
            ("campaign_intro", "--campaign-intro"),
        )
        for hname, exe, lang_flag, env in self._hosts():
            for mode_label, mode_flag in modes:
                digests: dict[str, str] = {}
                for lang in LANGUAGES:
                    with self.subTest(host=hname, mode=mode_label, lang=lang):
                        bmp1 = self.work / f"{hname}_{mode_label}_{lang}_1.bmp"
                        bmp2 = self.work / f"{hname}_{mode_label}_{lang}_2.bmp"
                        base_args = [mode_flag, lang_flag, lang, "--shader", SHARP_SHADER_PRESET]

                        p1 = self._run_host_render(exe, base_args, env=env, out_bmp=bmp1)
                        self.assertEqual(p1.returncode, 0, f"{hname} {mode_flag} {lang} run1 failed: {p1.stderr}")
                        w1, h1, nbytes1 = offline.verify_bmp(bmp1)
                        self.assertGreater(w1, 0)
                        self.assertGreater(h1, 0)
                        self.assertGreater(nbytes1, 10_000)

                        p2 = self._run_host_render(exe, base_args, env=env, out_bmp=bmp2)
                        self.assertEqual(p2.returncode, 0, f"{hname} {mode_flag} {lang} run2 failed: {p2.stderr}")
                        offline.verify_bmp(bmp2)

                        h_1 = _sha256(bmp1)
                        h_2 = _sha256(bmp2)
                        self.assertEqual(
                            h_1,
                            h_2,
                            f"{hname} {mode_flag} {lang} non-deterministic under --shader {SHARP_SHADER_PRESET}",
                        )
                        digests[lang] = h_1

                with self.subTest(host=hname, mode=mode_label, check="distinct_langs"):
                    self.assertEqual(
                        len(set(digests.values())),
                        3,
                        f"{hname} {mode_flag} EN/AR/JA renders were not all byte-distinct: {digests}",
                    )

    def test_campaign_progression_password_and_save_cpp_suites(self) -> None:
        suffix = ".exe" if os.name == "nt" else ""
        required_stems = (
            "classic-original-campaign-progression-tests",
            "classic-campaign-tests",
            "classic-campaign-session-io-tests",
            "classic-campaign-cleanup-tests",
            "classic-original-password-tests",
            "classic-agy-password-tests",
            "classic-all34-stages-tests",
            "classic-original-roster-progression-tests",
            "classic-agy-shader-presets-tests",
            "classic-localization-tests",
            "classic-agy-audio-mixer-tests",
            "classic-endurance-stress-tests",
        )
        for stem in required_stems:
            exe = BUILD_DIR / f"{stem}{suffix}"
            if not exe.is_file():
                self.skipTest(f"Campaign test binary missing in {BUILD_DIR}: {exe.name}")
            with self.subTest(binary=exe.name):
                proc = subprocess.run(
                    [str(exe)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=60,
                )
                self.assertEqual(
                    proc.returncode,
                    0,
                    f"{exe.name} failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
                )
                if stem == "classic-agy-shader-presets-tests":
                    m = re.search(r"PASS\s+\((\d+)\s+test groups", proc.stdout)
                    self.assertIsNotNone(m, f"Expected PASS group count in {exe.name}: {proc.stdout}")
                    self.assertGreaterEqual(int(m.group(1)), 51)
                elif stem == "classic-endurance-stress-tests":
                    self.assertIn("PASS", proc.stdout)

        optional_save_tests = BUILD_DIR / f"classic-campaign-save-tests{suffix}"
        if optional_save_tests.is_file():
            with self.subTest(binary=optional_save_tests.name):
                proc = subprocess.run(
                    [str(optional_save_tests)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=60,
                )
                self.assertEqual(proc.returncode, 0, f"{optional_save_tests.name} failed:\n{proc.stdout}\n{proc.stderr}")

        save_slots_exe = BUILD_DIR / f"classic-agy-save-slots-tests{suffix}"
        if save_slots_exe.is_file():
            # classic_agy_save_slots_tests persistence() asserts cwd.filename() == "codex-scratch-task018-saves"
            slots_cwd = self.work / "codex-scratch-task018-saves"
            slots_cwd.mkdir(parents=True, exist_ok=True)
            with self.subTest(binary=save_slots_exe.name):
                proc = subprocess.run(
                    [str(save_slots_exe)],
                    cwd=str(slots_cwd),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=60,
                )
                self.assertEqual(
                    proc.returncode,
                    0,
                    f"{save_slots_exe.name} failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
                )

    def test_campaign_intro_save_dir_isolation_and_roundtrip_cleanliness(self) -> None:
        for hname, exe, lang_flag, env in self._hosts():
            save_a = self.work / f"save_a_{hname}"
            save_b = self.work / f"save_b_{hname}"
            save_a.mkdir(parents=True, exist_ok=True)
            save_b.mkdir(parents=True, exist_ok=True)

            with self.subTest(host=hname, phase="stage5_write_and_reload"):
                bmp_write = self.work / f"intro_{hname}_s5_write.bmp"
                p1 = self._run_host_render(
                    exe,
                    [
                        "--campaign-intro",
                        "--frontend-stage",
                        "5",
                        "--save-dir",
                        str(save_a),
                        lang_flag,
                        "en",
                        "--shader",
                        SHARP_SHADER_PRESET,
                    ],
                    env=env,
                    out_bmp=bmp_write,
                )
                self.assertEqual(p1.returncode, 0, f"{hname} stage 5 save failed: {p1.stderr}")
                offline.verify_bmp(bmp_write)

                cfg_a = save_a / "campaign_progress.json"
                self.assertTrue(cfg_a.is_file(), f"{hname} missing {cfg_a}")
                self.assertEqual(list(save_a.glob("*.tmp")), [], f"{hname} left temp files in {save_a}")
                data_a1 = json.loads(cfg_a.read_text(encoding="utf-8"))
                self.assertEqual(data_a1.get("current_stage"), 4)
                self.assertGreaterEqual(data_a1.get("highest_unlocked_stage", 0), 4)

                # Reload from save_a without --frontend-stage; stage 5 must persist & render identically.
                bmp_reload = self.work / f"intro_{hname}_s5_reload.bmp"
                p2 = self._run_host_render(
                    exe,
                    [
                        "--campaign-intro",
                        "--save-dir",
                        str(save_a),
                        lang_flag,
                        "en",
                        "--shader",
                        SHARP_SHADER_PRESET,
                    ],
                    env=env,
                    out_bmp=bmp_reload,
                )
                self.assertEqual(p2.returncode, 0, f"{hname} stage 5 reload failed: {p2.stderr}")
                offline.verify_bmp(bmp_reload)
                self.assertEqual(_sha256(bmp_write), _sha256(bmp_reload))
                self.assertEqual(list(save_a.glob("*.tmp")), [], f"{hname} left temp files on reload")
                data_a2 = json.loads(cfg_a.read_text(encoding="utf-8"))
                self.assertEqual(data_a2.get("current_stage"), 4)

            with self.subTest(host=hname, phase="isolated_stage12_dir"):
                bmp_b = self.work / f"intro_{hname}_s12.bmp"
                p3 = self._run_host_render(
                    exe,
                    [
                        "--campaign-intro",
                        "--frontend-stage",
                        "12",
                        "--save-dir",
                        str(save_b),
                        lang_flag,
                        "en",
                        "--shader",
                        SHARP_SHADER_PRESET,
                    ],
                    env=env,
                    out_bmp=bmp_b,
                )
                self.assertEqual(p3.returncode, 0, f"{hname} stage 12 save_b failed: {p3.stderr}")
                offline.verify_bmp(bmp_b)

                cfg_b = save_b / "campaign_progress.json"
                self.assertTrue(cfg_b.is_file(), f"{hname} missing {cfg_b}")
                self.assertEqual(list(save_b.glob("*.tmp")), [])
                data_b = json.loads(cfg_b.read_text(encoding="utf-8"))
                self.assertEqual(data_b.get("current_stage"), 11)
                # Confirm save_a remained untouched/isolated at stage 5 (0-based 4).
                self.assertEqual(json.loads(cfg_a.read_text(encoding="utf-8")).get("current_stage"), 4)
                self.assertNotEqual(_sha256(bmp_write), _sha256(bmp_b))

    def test_block34_36_38_preview_flags_determinism_and_parity(self) -> None:
        preview_flags = (
            "--preview-pass-target",
            "--preview-low-guts",
            "--preview-focus-pause",
            "--preview-period-banner",
            "--preview-urgent-clock",
            "--preview-goal-flash",
            "--preview-muted",
            "--preview-stats-compare",
            "--preview-keybinds",
            "--preview-save-browser",
            "--preview-mod-browser",
            "--preview-frontend",
            "--preview-password",
            "--preview-set-piece",
            "--preview-special-banner",
            "--preview-xp-card",
            "--preview-match-stats",
            "--preview-subs",
            "--preview-tactics",
            "--preview-lineup",
            "--preview-action-menu",
            "--preview-pk-shootout",
            "--preview-story-cutscene",
        )
        for hname, exe, lang_flag, env in self._hosts():
            baseline: dict[str, str] = {}

            def _ensure_baseline(lang: str) -> str:
                if lang not in baseline:
                    with self.subTest(host=hname, mode="baseline", lang=lang):
                        bmp_base = self.work / f"pv_{hname}_base_{lang}.bmp"
                        p_base = self._run_host_render(
                            exe,
                            [lang_flag, lang, "--shader", SHARP_SHADER_PRESET],
                            env=env,
                            out_bmp=bmp_base,
                        )
                        self.assertEqual(p_base.returncode, 0, f"{hname} baseline {lang} failed: {p_base.stderr}")
                        w, h, nbytes = offline.verify_bmp(bmp_base)
                        self.assertGreater(w, 0)
                        self.assertGreater(h, 0)
                        self.assertGreater(nbytes, 10_000)
                        baseline[lang] = _sha256(bmp_base)
                return baseline[lang]

            for lang in ("en", "ar"):
                _ensure_baseline(lang)

            for flag in preview_flags:
                tag = flag.lstrip("-").replace("-", "_")
                langs = (
                    ("en", "ar", "ja")
                    if flag in ("--preview-xp-card", "--preview-match-stats", "--preview-subs", "--preview-tactics", "--preview-lineup", "--preview-action-menu", "--preview-pk-shootout", "--preview-story-cutscene")
                    else ("en", "ar")
                )
                digests: dict[str, str] = {}
                for lang in langs:
                    base_digest = _ensure_baseline(lang)
                    with self.subTest(host=hname, flag=flag, lang=lang):
                        bmp1 = self.work / f"pv_{hname}_{tag}_{lang}_1.bmp"
                        bmp2 = self.work / f"pv_{hname}_{tag}_{lang}_2.bmp"
                        args = [flag, lang_flag, lang, "--shader", SHARP_SHADER_PRESET]

                        p1 = self._run_host_render(exe, args, env=env, out_bmp=bmp1)
                        self.assertEqual(p1.returncode, 0, f"{hname} {flag} {lang} run1 failed: {p1.stderr}")
                        w1, h1, nb1 = offline.verify_bmp(bmp1)
                        self.assertGreater(w1, 0)
                        self.assertGreater(h1, 0)
                        self.assertGreater(nb1, 10_000)

                        p2 = self._run_host_render(exe, args, env=env, out_bmp=bmp2)
                        self.assertEqual(p2.returncode, 0, f"{hname} {flag} {lang} run2 failed: {p2.stderr}")
                        offline.verify_bmp(bmp2)

                        sha1 = _sha256(bmp1)
                        sha2 = _sha256(bmp2)
                        self.assertEqual(sha1, sha2, f"{hname} {flag} {lang} non-deterministic across repeat runs")
                        self.assertNotEqual(
                            sha1,
                            base_digest,
                            f"{hname} {flag} {lang} render matched un-flagged baseline",
                        )
                        digests[lang] = sha1

                with self.subTest(host=hname, flag=flag, check="en_distinct_from_ar"):
                    self.assertNotEqual(
                        digests["en"],
                        digests["ar"],
                        f"{hname} {flag} EN and AR produced identical renders",
                    )
                if "ja" in digests:
                    with self.subTest(host=hname, flag=flag, check="en_ar_ja_all_distinct"):
                        self.assertEqual(
                            len(set(digests.values())),
                            3,
                            f"{hname} {flag} EN/AR/JA did not produce 3 distinct renders: {digests}",
                        )

    def test_campaign_stages_1_12_34_difficulties_and_save_dir_roundtrips(self) -> None:
        stage_difficulty_cases = (
            (1, "original"),
            (12, "story"),
            (34, "hard"),
        )
        for hname, exe, lang_flag, env in self._hosts():
            stage_ar_digests: dict[int, str] = {}
            for stage_num, diff in stage_difficulty_cases:
                lang_digests: dict[str, str] = {}
                for lang in ("en", "ar"):
                    save_dir = self.work / f"camp_{hname}_s{stage_num}_{diff}_{lang}"
                    save_dir.mkdir(parents=True, exist_ok=True)
                    with self.subTest(host=hname, stage=stage_num, difficulty=diff, lang=lang):
                        bmp1 = self.work / f"camp_{hname}_s{stage_num}_{diff}_{lang}_w.bmp"
                        p1 = self._run_host_render(
                            exe,
                            [
                                "--campaign-intro",
                                "--frontend-stage",
                                str(stage_num),
                                "--difficulty",
                                diff,
                                "--save-dir",
                                str(save_dir),
                                lang_flag,
                                lang,
                                "--shader",
                                SHARP_SHADER_PRESET,
                            ],
                            env=env,
                            out_bmp=bmp1,
                        )
                        self.assertEqual(p1.returncode, 0, f"{hname} stage {stage_num} {diff} {lang} failed: {p1.stderr}")
                        offline.verify_bmp(bmp1)

                        cfg = save_dir / "campaign_progress.json"
                        self.assertTrue(cfg.is_file(), f"Missing {cfg}")
                        self.assertEqual(list(save_dir.glob("*.tmp")), [])
                        doc1 = json.loads(cfg.read_text(encoding="utf-8"))
                        self.assertEqual(doc1.get("current_stage"), stage_num - 1)
                        self.assertEqual(doc1.get("difficulty"), diff)

                        # Reload from isolated save_dir without --frontend-stage
                        bmp2 = self.work / f"camp_{hname}_s{stage_num}_{diff}_{lang}_r.bmp"
                        p2 = self._run_host_render(
                            exe,
                            [
                                "--campaign-intro",
                                "--difficulty",
                                diff,
                                "--save-dir",
                                str(save_dir),
                                lang_flag,
                                lang,
                                "--shader",
                                SHARP_SHADER_PRESET,
                            ],
                            env=env,
                            out_bmp=bmp2,
                        )
                        self.assertEqual(p2.returncode, 0, f"{hname} stage {stage_num} {diff} {lang} reload failed: {p2.stderr}")
                        offline.verify_bmp(bmp2)
                        self.assertEqual(_sha256(bmp1), _sha256(bmp2))
                        self.assertEqual(list(save_dir.glob("*.tmp")), [])
                        doc2 = json.loads(cfg.read_text(encoding="utf-8"))
                        self.assertEqual(doc2.get("current_stage"), stage_num - 1)
                        self.assertEqual(doc2.get("difficulty"), diff)
                        lang_digests[lang] = _sha256(bmp1)

                with self.subTest(host=hname, stage=stage_num, difficulty=diff, check="en_distinct_from_ar"):
                    self.assertNotEqual(lang_digests["en"], lang_digests["ar"])
                stage_ar_digests[stage_num] = lang_digests["ar"]

            with self.subTest(host=hname, check="stages_1_12_34_distinct"):
                self.assertEqual(len(set(stage_ar_digests.values())), 3)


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
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(CampaignAndDuelHostSoakTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
