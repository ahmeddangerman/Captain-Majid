#!/usr/bin/env python3
"""CLI & packager parity tests across captain-classic-sdl, captain-match-window, and package_windows_release."""

from __future__ import annotations

import argparse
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
from tools import package_windows_release as packager  # noqa: E402
from tools import verify_all_offline as offline  # noqa: E402

BUILD_DIR = Path(
    os.environ.get("CAPTAIN_BUILD_DIR", str(REPO_ROOT / "build" / "task013-msvc-final"))
).resolve()


class CliAndPackagerParityTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp = tempfile.TemporaryDirectory(prefix="captain_cli_parity_")
        cls.work = Path(cls.tmp.name)
        cls.pack = cls.work / "syn.cmjpack"
        cls.pack.write_bytes(offline.synthetic_pack())
        cls.sess = cls.work / "syn.cmjsession"
        cls.save = cls.work / "syn.cmjmatch"
        cls.mod_kit = REPO_ROOT / "examples" / "classic_mod_kit"

        cls.sdl_exe = BUILD_DIR / ("captain-classic-sdl.exe" if os.name == "nt" else "captain-classic-sdl")
        cls.win_exe = BUILD_DIR / ("captain-match-window.exe" if os.name == "nt" else "captain-match-window")
        rt_exe = BUILD_DIR / ("match-runtime-tests.exe" if os.name == "nt" else "match-runtime-tests")
        lab_exe = BUILD_DIR / ("captain-match-lab.exe" if os.name == "nt" else "captain-match-lab")

        if rt_exe.is_file() and lab_exe.is_file():
            subprocess.run([str(rt_exe), "--write-synthetic-pass-target", str(cls.sess)], check=True, timeout=20)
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

    def _run_host(
        self,
        exe: Path,
        extra_args: list[str],
        *,
        env: dict[str, str] | None,
        out_bmp: Path,
    ) -> subprocess.CompletedProcess[str]:
        # Place --render-check before extra_args and use SW_HIDE on Windows so invalid
        # options print to stderr instead of opening a blocking MessageBoxW.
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
        startupinfo = None
        if os.name == "nt":
            startupinfo = subprocess.STARTUPINFO()
            startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            startupinfo.wShowWindow = 0  # SW_HIDE
        return subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            env=env,
            startupinfo=startupinfo,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )

    def test_both_hosts_reject_invalid_options_and_missing_mod_pack(self) -> None:
        missing_mod = self.work / "does_not_exist_mod_pack"
        for idx, (hname, exe, lang_flag, env) in enumerate(self._hosts()):
            bad_cases = [
                ("missing_mod_pack", ["--mod-pack", str(missing_mod)]),
                ("bad_shader", ["--shader", "nonexistent_shader_preset"]),
                ("bad_difficulty", ["--difficulty", "impossible_tier"]),
                ("bad_lang", [lang_flag, "zz"]),
                ("bad_camera", ["--camera", "orbit3d"]),
                ("bad_frontend_stage", ["--frontend", "--frontend-stage", "99"]),
            ]
            for label, args in bad_cases:
                with self.subTest(host=hname, case=label):
                    out_bmp = self.work / f"neg_{hname}_{idx}_{label}.bmp"
                    proc = self._run_host(exe, args, env=env, out_bmp=out_bmp)
                    self.assertNotEqual(proc.returncode, 0, f"{hname} unexpectedly accepted {args}")
                    self.assertFalse(out_bmp.exists(), f"{hname} wrote BMP on rejected {args}")

    def test_both_hosts_support_shared_preview_shader_and_difficulty_flags(self) -> None:
        shared_modes = [
            ("frontend", ["--frontend", "--frontend-stage", "5"]),
            ("story_preview", ["--mod-pack", str(self.mod_kit), "--story-preview"]),
            ("replay_theater", ["--replay-theater"]),
            ("help_card", ["--help-card"]),
            ("stats_drawer", ["--stats-drawer"]),
            ("mod_browser", ["--mod-browser"]),
            ("settings_card", ["--settings-card"]),
            ("tactics_preview", ["--tactics-preview"]),
            ("preview_xp_card", ["--preview-xp-card"]),
            ("preview_match_stats", ["--preview-match-stats"]),
            ("preview_subs", ["--preview-subs"]),
            ("preview_tactics", ["--preview-tactics"]),
            ("preview_lineup", ["--preview-lineup"]),
            ("preview_action_menu", ["--preview-action-menu"]),
            ("preview_pk_shootout", ["--preview-pk-shootout"]),
            ("preview_story_cutscene", ["--preview-story-cutscene"]),
            ("shader_crt", ["--shader", "crt_scanlines"]),
            ("shader_lcd", ["--shader", "lcd_handheld"]),
            ("difficulty_hard", ["--difficulty", "hard"]),
        ]
        for hname, exe, lang_flag, env in self._hosts():
            for label, args in shared_modes:
                with self.subTest(host=hname, mode=label):
                    out_bmp = self.work / f"ok_{hname}_{label}.bmp"
                    proc = self._run_host(exe, [*args, lang_flag, "ar"], env=env, out_bmp=out_bmp)
                    self.assertEqual(proc.returncode, 0, f"{hname} failed on {args}: {proc.stderr}")
                    w, h, nbytes = offline.verify_bmp(out_bmp)
                    self.assertGreater(w, 0)
                    self.assertGreater(h, 0)
                    self.assertGreater(nbytes, 10_000)

    def test_optional_duel_preview_flag_parity_when_built(self) -> None:
        for hname, exe, lang_flag, env in self._hosts():
            with self.subTest(host=hname):
                out_bmp = self.work / f"duel_{hname}.bmp"
                proc = self._run_host(exe, ["--duel-preview", lang_flag, "ar"], env=env, out_bmp=out_bmp)
                combined = (proc.stdout or "") + (proc.stderr or "")
                if proc.returncode != 0 and ("Invalid or repeated option" in combined or "Invalid, incomplete or repeated option" in combined):
                    self.skipTest(f"{hname} in {BUILD_DIR} predates Block 30 --duel-preview")
                self.assertEqual(proc.returncode, 0, f"{hname} --duel-preview failed: {combined}")
                offline.verify_bmp(out_bmp)

    def test_portable_packager_dry_run_parity(self) -> None:
        if not (self.sdl_exe.is_file() and self.win_exe.is_file()):
            self.skipTest(f"Need both host EXEs in {BUILD_DIR} for packager parity")
        report = packager.package_windows_portable(
            REPO_ROOT, BUILD_DIR, self.work / "dry_out", dry_run=True
        )
        self.assertTrue(report["valid"], f"Dry-run packager errors: {report.get('errors')}")
        paths = {e["path"] for e in report["files"]}
        self.assertIn("captain-match-window.exe", paths)
        self.assertIn("captain-classic-sdl.exe", paths)
        self.assertIn("examples/classic_mod_kit/manifest.json", paths)

    def test_creator_studio_wizard_and_launch_command_parity(self) -> None:
        hosts = self._hosts()
        with tempfile.TemporaryDirectory(prefix="captain_wizard_cli_") as tmp:
            troot = Path(tmp)
            src_kit = troot / "src_kit"
            shutil.copytree(self.mod_kit, src_kit)
            bundle = studio.import_classic_mod_bundle(src_kit)
            project = bundle["project"]

            # Approve an Arabic story speaker override so rendered --story-preview differs cleanly vs default.
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(src_kit / "arabic_moves_and_ui_review.csv")
            rev_rows.append(
                {
                    "id": "qa_wiz_story_speaker",
                    "category": "story_dialogue",
                    "english": "Tsubasa Ozora",
                    "japanese": "大空翼",
                    "current_arabic_draft": "تسوباسا أوزورا",
                    "human_approved_arabic_dub": "الكابتن ماجد (معالج)",
                    "notes": "QA wizard launch parity",
                }
            )

            for hname, exe, lang_flag, env in hosts:
                with self.subTest(host=hname):
                    wiz_out = troot / f"wiz_mod_{hname}"
                    wiz = studio.run_classic_mod_wizard(
                        project,
                        wiz_out,
                        src_kit,
                        shader_preset="crt_scanlines",
                        review_csv_rows=rev_rows,
                        repo_root=REPO_ROOT,
                        host=hname,
                        language="ar",
                        story_preview=True,
                        no_audio=True,
                        launch=False,
                    )
                    self.assertTrue(wiz["ok"], f"Wizard failed for {hname}: {wiz}")
                    self.assertTrue(wiz["validator_report"]["valid"])

                    launch_info = studio.build_classic_launch_command(
                        wiz_out,
                        repo_root=REPO_ROOT,
                        host=hname,
                        language="ar",
                        shader_preset="crt_scanlines",
                        story_preview=True,
                        no_audio=True,
                    )
                    cmd = launch_info["command"]
                    self.assertIn(lang_flag, cmd)
                    self.assertIn("--mod-pack", cmd)
                    self.assertIn(str(wiz_out), cmd)
                    self.assertIn("--shader", cmd)
                    self.assertIn("crt_scanlines", cmd)
                    self.assertIn("--story-preview", cmd)

                    unmod_bmp = troot / f"unmod_{hname}.bmp"
                    p_unmod = self._run_host(
                        exe,
                        ["--story-preview", lang_flag, "ar"],
                        env=env,
                        out_bmp=unmod_bmp,
                    )
                    self.assertEqual(p_unmod.returncode, 0, f"{hname} unmodded failed: {p_unmod.stderr}")
                    offline.verify_bmp(unmod_bmp)

                    # Extract generated flags and execute on synthetic save with --no-audio --render-check FIRST
                    wiz_bmp = troot / f"wiz_{hname}.bmp"
                    mod_idx = cmd.index("--mod-pack")
                    extracted_flags = [lang_flag, "ar", *cmd[mod_idx : mod_idx + 2], "--shader", "crt_scanlines", "--story-preview"]
                    p_wiz = self._run_host(exe, extracted_flags, env=env, out_bmp=wiz_bmp)
                    self.assertEqual(p_wiz.returncode, 0, f"{hname} wizard flags failed: {p_wiz.stderr}")
                    offline.verify_bmp(wiz_bmp)
                    self.assertNotEqual(
                        hashlib.sha256(wiz_bmp.read_bytes()).hexdigest(),
                        hashlib.sha256(unmod_bmp.read_bytes()).hexdigest(),
                        f"{hname} wizard mod render matched un-modded default",
                    )

                    # When private --first-match packs exist locally, execute build_classic_launch_command's exact CLI too.
                    if launch_info["ready_to_launch"]:
                        fm_bmp = troot / f"wiz_first_match_{hname}.bmp"
                        # cmd starts with [exe, pack, --first-match, --distance, d, --velocity, v, ...]
                        fm_cmd = [str(exe), *cmd[1:7], "--no-audio", "--render-check", str(fm_bmp), *cmd[7:]]
                        if "--no-audio" in fm_cmd[9:]:
                            # avoid duplicate --no-audio
                            tail = [a for a in cmd[7:] if a != "--no-audio"]
                            fm_cmd = [str(exe), *cmd[1:7], "--no-audio", "--render-check", str(fm_bmp), *tail]
                        startupinfo = None
                        if os.name == "nt":
                            startupinfo = subprocess.STARTUPINFO()
                            startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                            startupinfo.wShowWindow = 0
                        p_fm = subprocess.run(
                            fm_cmd,
                            cwd=str(REPO_ROOT),
                            env=env,
                            startupinfo=startupinfo,
                            capture_output=True,
                            text=True,
                            encoding="utf-8",
                            errors="replace",
                            timeout=30,
                        )
                        self.assertEqual(
                            p_fm.returncode,
                            0,
                            f"{hname} launch_command first-match failed: {p_fm.stdout}\n{p_fm.stderr}",
                        )
                        offline.verify_bmp(fm_bmp)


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
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(CliAndPackagerParityTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
