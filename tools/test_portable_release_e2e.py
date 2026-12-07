#!/usr/bin/env python3
"""Portable Windows release E2E staging, bundle audit, and in-bundle SDL+Win32 execution test."""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import unittest

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_mod_validator as validator  # noqa: E402
from tools import package_windows_release as packager  # noqa: E402
from tools import verify_all_offline as offline  # noqa: E402

BUILD_DIR = Path(
    os.environ.get("CAPTAIN_BUILD_DIR", str(REPO_ROOT / "build" / "task013-msvc-final"))
).resolve()


def _audit_staged_tree(staged_dir: Path) -> int:
    """Run the shared staged-tree audit, additionally allowing the optional online relay EXE.

    verify_all_offline.ALLOWED_STAGED_NATIVE predates captain-online-relay.exe; the relay is the only
    extra native binary the packager may stage, so it is allowed here (and only here) by name.
    """
    original = offline.ALLOWED_STAGED_NATIVE
    offline.ALLOWED_STAGED_NATIVE = set(original) | set(packager.OPTIONAL_BINARIES)
    try:
        return offline.audit_staged_tree(staged_dir)
    finally:
        offline.ALLOWED_STAGED_NATIVE = original


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0  # SW_HIDE
    return si


class PortableReleaseE2ETests(unittest.TestCase):
    stage_root: Path = REPO_ROOT.parent / "Captain-Majid-analysis" / "_tmp_qa_portable_e2e"
    packaged_dir: Path
    scratch_dir: Path
    pack_path: Path
    save_path: Path

    @classmethod
    def setUpClass(cls) -> None:
        if cls.stage_root.exists():
            shutil.rmtree(cls.stage_root, ignore_errors=True)
        cls.stage_root.mkdir(parents=True, exist_ok=True)
        cls.packaged_dir = cls.stage_root / "portable"
        cls.scratch_dir = cls.stage_root / "scratch"
        cls.scratch_dir.mkdir(parents=True, exist_ok=True)

        cls.sdl_src = BUILD_DIR / "captain-classic-sdl.exe"
        cls.win_src = BUILD_DIR / "captain-match-window.exe"
        cls.rt_src = BUILD_DIR / "match-runtime-tests.exe"
        cls.lab_src = BUILD_DIR / "captain-match-lab.exe"

        if not (cls.sdl_src.is_file() and cls.win_src.is_file()):
            return

        cls.pack_path = cls.scratch_dir / "e2e.cmjpack"
        cls.pack_path.write_bytes(offline.synthetic_pack())
        sess_path = cls.scratch_dir / "e2e.cmjsession"
        cls.save_path = cls.scratch_dir / "e2e.cmjmatch"

        if cls.rt_src.is_file() and cls.lab_src.is_file():
            subprocess.run(
                [str(cls.rt_src), "--write-synthetic-pass-target", str(sess_path)],
                check=True,
                capture_output=True,
                timeout=20,
            )
            subprocess.run(
                [str(cls.lab_src), str(cls.pack_path), str(sess_path), "--demo", "1", "6", "--save", str(cls.save_path)],
                check=True,
                capture_output=True,
                timeout=20,
            )

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.stage_root, ignore_errors=True)

    def test_portable_release_layout_and_in_bundle_hosts_en_ar(self) -> None:
        if not (self.sdl_src.is_file() and self.win_src.is_file()):
            self.skipTest(f"Need Windows host EXEs in {BUILD_DIR}")
        if not self.save_path.is_file():
            self.skipTest(f"Need runtime/lab fixtures in {BUILD_DIR}")

        # Stage real portable bundle using package_windows_release CLI
        pkg_cmd = [
            sys.executable,
            "-m",
            "tools.package_windows_release",
            "--source-root",
            str(REPO_ROOT),
            "--build-dir",
            str(BUILD_DIR),
            "--output-dir",
            str(self.packaged_dir),
        ]
        env_py = dict(os.environ)
        existing_pp = env_py.get("PYTHONPATH", "")
        env_py["PYTHONPATH"] = os.pathsep.join([str(REPO_ROOT)] + ([existing_pp] if existing_pp else []))
        pkg_proc = subprocess.run(
            pkg_cmd,
            cwd=str(REPO_ROOT),
            env=env_py,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=60,
        )
        self.assertEqual(pkg_proc.returncode, 0, f"packager failed:\n{pkg_proc.stdout}\n{pkg_proc.stderr}")

        # Verify portable layout, DLLs, starter mod kit, and Arabic review CSVs
        staged_sdl = self.packaged_dir / "captain-classic-sdl.exe"
        staged_win = self.packaged_dir / "captain-match-window.exe"
        self.assertTrue(staged_sdl.is_file(), f"Missing {staged_sdl}")
        self.assertTrue(staged_win.is_file(), f"Missing {staged_win}")
        self.assertTrue((self.packaged_dir / "README_PORTABLE.txt").is_file())
        self.assertTrue((self.packaged_dir / "SHA256SUMS").is_file())

        # One-click launchers: SDL hosts use --lang, generated inside the bundle (never in the repo root).
        for lname, lang in packager.SDL_LAUNCHERS:
            ltext = (self.packaged_dir / lname).read_text(encoding="ascii")
            self.assertIn(f"--lang {lang} ", ltext)
            self.assertIn("--first-match", ltext)
            self.assertIn("captain-classic-sdl.exe", ltext)
            self.assertNotIn("captain-match-window.exe", ltext)
            self.assertNotIn("--language ", ltext)
        relay_present = (BUILD_DIR / "captain-online-relay.exe").is_file()
        self.assertEqual((self.packaged_dir / "captain-online-relay.exe").is_file(), relay_present)
        self.assertEqual((self.packaged_dir / packager.RELAY_LAUNCHER).is_file(), relay_present)
        sums_text = (self.packaged_dir / "SHA256SUMS").read_text(encoding="utf-8")
        for lname in packager.GENERATED_LAUNCHERS:
            if (self.packaged_dir / lname).is_file():
                self.assertIn(lname, sums_text)
        # SDL2.dll resolves from the build dir or the repo SDK fallback, so SDL launchers need no PATH edits.
        if packager.locate_runtime_dll(REPO_ROOT, BUILD_DIR, "SDL2.dll") is not None:
            self.assertTrue((self.packaged_dir / "SDL2.dll").is_file())

        staged_kit = self.packaged_dir / "examples" / "classic_mod_kit"
        self.assertTrue((staged_kit / "manifest.json").is_file())
        self.assertTrue((staged_kit / "arabic_dub_template.csv").is_file())
        self.assertTrue((staged_kit / "arabic_moves_and_ui_review.csv").is_file())

        val_report = validator.validate_pack(staged_kit)
        self.assertTrue(val_report.get("valid"), f"Bundled starter kit validation failed: {val_report}")
        self.assertEqual(val_report.get("errors"), [])

        # Confirm zero forbidden private/debug files in staged portable layout
        _audit_staged_tree(self.packaged_dir)

        # Execute BOTH packaged EXEs directly from cwd=packaged_dir with BUILD_DIR stripped from PATH (no DLL leakage)
        def _isolated_env(extra: dict[str, str] | None = None) -> dict[str, str]:
            env = dict(os.environ)
            if extra:
                env.update(extra)
            build_norm = os.path.normcase(str(BUILD_DIR.resolve()))
            raw_path = env.get("PATH", "")
            filtered_parts = [
                p for p in raw_path.split(os.pathsep)
                if p and os.path.normcase(os.path.abspath(p)) != build_norm
            ]
            env["PATH"] = os.pathsep.join(filtered_parts)
            return env

        pre_staged_tree = sorted(
            str(p.relative_to(self.packaged_dir))
            for p in self.packaged_dir.rglob("*")
        )

        hosts = (
            ("sdl", staged_sdl, "--lang", _isolated_env({"SDL_VIDEODRIVER": "dummy"})),
            ("win32", staged_win, "--language", _isolated_env()),
        )
        preview_modes = (
            ("story", "--story-preview"),
            ("xp_card", "--preview-xp-card"),
            ("match_stats", "--preview-match-stats"),
            ("subs", "--preview-subs"),
            ("tactics", "--preview-tactics"),
            ("lineup", "--preview-lineup"),
            ("action_menu", "--preview-action-menu"),
            ("pk_shootout", "--preview-pk-shootout"),
            ("story_cutscene", "--preview-story-cutscene"),
        )
        for hname, exe, lang_flag, env in hosts:
            ar_mode_hashes: dict[str, str] = {}
            for mode_tag, preview_flag in preview_modes:
                digests: dict[str, str] = {}
                for lang in ("en", "ar", "ja"):
                    with self.subTest(host=hname, mode=mode_tag, lang=lang):
                        out_bmp = self.scratch_dir / f"portable_{hname}_{mode_tag}_{lang}.bmp"
                        # Place --no-audio --render-check <bmp> first
                        cmd = [
                            str(exe),
                            str(self.pack_path),
                            "--resume",
                            str(self.save_path),
                            "--no-audio",
                            "--render-check",
                            str(out_bmp),
                            "--mod-pack",
                            "examples/classic_mod_kit",
                            preview_flag,
                            lang_flag,
                            lang,
                        ]
                        proc = subprocess.run(
                            cmd,
                            cwd=str(self.packaged_dir),
                            env=env,
                            startupinfo=_win32_hidden_startupinfo(),
                            capture_output=True,
                            text=True,
                            encoding="utf-8",
                            errors="replace",
                            timeout=30,
                        )
                        self.assertEqual(
                            proc.returncode,
                            0,
                            f"Packaged {hname} {preview_flag} failed from cwd={self.packaged_dir} ({lang}):\n{proc.stdout}\n{proc.stderr}",
                        )
                        w, h, nbytes = offline.verify_bmp(out_bmp)
                        self.assertGreater(w, 0)
                        self.assertGreater(h, 0)
                        self.assertGreater(nbytes, 10_000)
                        digests[lang] = _sha256(out_bmp)

                        if lang == "ar":
                            out_bmp_r2 = self.scratch_dir / f"portable_{hname}_{mode_tag}_{lang}_r2.bmp"
                            cmd_r2 = [*cmd[:6], str(out_bmp_r2), *cmd[7:]]
                            proc_r2 = subprocess.run(
                                cmd_r2,
                                cwd=str(self.packaged_dir),
                                env=env,
                                startupinfo=_win32_hidden_startupinfo(),
                                capture_output=True,
                                text=True,
                                encoding="utf-8",
                                errors="replace",
                                timeout=30,
                            )
                            self.assertEqual(proc_r2.returncode, 0, f"Packaged {hname} {preview_flag} repeat run failed")
                            offline.verify_bmp(out_bmp_r2)
                            self.assertEqual(
                                digests["ar"],
                                _sha256(out_bmp_r2),
                                f"Packaged {hname} {preview_flag} ar non-deterministic",
                            )
                with self.subTest(host=hname, mode=mode_tag, check="en_ar_ja_distinct"):
                    self.assertEqual(
                        len(set(digests.values())),
                        3,
                        f"Packaged {hname} {preview_flag} EN/AR/JA collided: {digests}",
                    )
                ar_mode_hashes[mode_tag] = digests["ar"]

            with self.subTest(host=hname, check="preview_modes_distinct"):
                self.assertEqual(
                    len(set(ar_mode_hashes.values())),
                    len(preview_modes),
                    f"Packaged {hname} preview modes collided: {ar_mode_hashes}",
                )

        # Confirm zero leftover artifacts created inside packaged_dir after running both hosts
        post_staged_tree = sorted(
            str(p.relative_to(self.packaged_dir))
            for p in self.packaged_dir.rglob("*")
        )
        self.assertEqual(post_staged_tree, pre_staged_tree)
        _audit_staged_tree(self.packaged_dir)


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
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(PortableReleaseE2ETests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
