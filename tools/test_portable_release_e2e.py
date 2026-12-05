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
        if (BUILD_DIR / "SDL2.dll").is_file():
            self.assertTrue((self.packaged_dir / "SDL2.dll").is_file(), "Missing SDL2.dll in portable dir")
        self.assertTrue((self.packaged_dir / "README_PORTABLE.txt").is_file())
        self.assertTrue((self.packaged_dir / "SHA256SUMS").is_file())

        staged_kit = self.packaged_dir / "examples" / "classic_mod_kit"
        self.assertTrue((staged_kit / "manifest.json").is_file())
        self.assertTrue((staged_kit / "arabic_dub_template.csv").is_file())
        self.assertTrue((staged_kit / "arabic_moves_and_ui_review.csv").is_file())

        val_report = validator.validate_pack(staged_kit)
        self.assertTrue(val_report.get("valid"), f"Bundled starter kit validation failed: {val_report}")
        self.assertEqual(val_report.get("errors"), [])

        # Confirm zero forbidden private/debug files in staged portable layout
        offline.audit_staged_tree(self.packaged_dir)

        # Execute BOTH packaged EXEs directly from cwd=packaged_dir (zero repo-relative path leaks)
        hosts = (
            ("sdl", staged_sdl, "--lang", dict(os.environ, SDL_VIDEODRIVER="dummy")),
            ("win32", staged_win, "--language", None),
        )
        for hname, exe, lang_flag, env in hosts:
            digests: dict[str, str] = {}
            for lang in ("en", "ar"):
                with self.subTest(host=hname, lang=lang):
                    out_bmp = self.scratch_dir / f"portable_{hname}_{lang}.bmp"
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
                        "--story-preview",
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
                        f"Packaged {hname} failed from cwd={self.packaged_dir} ({lang}):\n{proc.stdout}\n{proc.stderr}",
                    )
                    w, h, nbytes = offline.verify_bmp(out_bmp)
                    self.assertGreater(w, 0)
                    self.assertGreater(h, 0)
                    self.assertGreater(nbytes, 10_000)
                    digests[lang] = _sha256(out_bmp)
            with self.subTest(host=hname, check="en_ar_distinct"):
                self.assertNotEqual(digests["en"], digests["ar"])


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
