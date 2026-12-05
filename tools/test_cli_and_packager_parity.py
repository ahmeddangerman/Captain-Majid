#!/usr/bin/env python3
"""CLI & packager parity tests across captain-classic-sdl, captain-match-window, and package_windows_release."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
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
