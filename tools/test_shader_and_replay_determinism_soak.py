#!/usr/bin/env python3
"""Multi-iteration shader preset and Replay Theater determinism soak across SDL & Win32 hosts."""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import re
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

FALLBACK_SHADERS = (
    "crisp_pixel",
    "crt_scanlines",
    "crt_aperture_grille",
    "ntsc_warm",
    "lcd_handheld",
)
LANGUAGES = ("ar", "en")
SHADER_ITERATIONS = 5
REPLAY_ITERATIONS = 8


def discover_supported_shader_presets() -> tuple[str, ...]:
    """Discover built-in shader presets accepted by set_shader_by_name()."""
    header = REPO_ROOT / "engine" / "src" / "classic_agy_shader_presets.cpp"
    if not header.is_file():
        return FALLBACK_SHADERS
    text = header.read_text(encoding="utf-8", errors="replace")
    m = re.search(
        r"parse_classic_shader_preset_id\s*\([^)]*\).*?\{(.*?)\}",
        text,
        flags=re.DOTALL,
    )
    if not m:
        return FALLBACK_SHADERS
    found: list[str] = []
    for preset in re.findall(r'lower\s*==\s*"([a-z0-9_]+)"', m.group(1)):
        if preset != "custom_external" and preset not in found:
            found.append(preset)
    return tuple(found) if found else FALLBACK_SHADERS


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0  # SW_HIDE
    return si


class ShaderAndReplayDeterminismSoakTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp = tempfile.TemporaryDirectory(prefix="captain_shader_replay_soak_")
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

    def test_all_shader_presets_determinism_and_distinctness(self) -> None:
        shaders = discover_supported_shader_presets()
        self.assertIn("crisp_pixel", shaders)
        self.assertIn("crt_scanlines", shaders)

        for hname, exe, lang_flag, env in self._hosts():
            lang_shader_hashes: dict[tuple[str, str], str] = {}
            for lang in LANGUAGES:
                for preset in shaders:
                    with self.subTest(host=hname, lang=lang, shader=preset):
                        digests: list[str] = []
                        for it in range(SHADER_ITERATIONS):
                            out_bmp = self.work / f"sh_{hname}_{lang}_{preset}_{it}.bmp"
                            proc = self._run_host_render(
                                exe,
                                [lang_flag, lang, "--shader", preset],
                                env=env,
                                out_bmp=out_bmp,
                            )
                            self.assertEqual(
                                proc.returncode,
                                0,
                                f"{hname} {lang} --shader {preset} iter {it} failed: {proc.stderr}",
                            )
                            w, h, nbytes = offline.verify_bmp(out_bmp)
                            self.assertGreater(w, 0)
                            self.assertGreater(h, 0)
                            self.assertGreater(nbytes, 10_000)
                            digests.append(_sha256(out_bmp))
                        self.assertEqual(
                            len(set(digests)),
                            1,
                            f"{hname} {lang} --shader {preset} drifted across {SHADER_ITERATIONS} runs: {digests}",
                        )
                        lang_shader_hashes[(lang, preset)] = digests[0]

                with self.subTest(host=hname, lang=lang, check="filtered_distinct_from_crisp"):
                    crisp_hash = lang_shader_hashes[(lang, "crisp_pixel")]
                    for preset in shaders:
                        if preset != "crisp_pixel":
                            self.assertNotEqual(
                                lang_shader_hashes[(lang, preset)],
                                crisp_hash,
                                f"{hname} {lang} --shader {preset} matched crisp_pixel",
                            )

            for preset in shaders:
                with self.subTest(host=hname, shader=preset, check="ar_distinct_from_en"):
                    self.assertNotEqual(
                        lang_shader_hashes[("ar", preset)],
                        lang_shader_hashes[("en", preset)],
                        f"{hname} --shader {preset} AR and EN produced identical renders",
                    )

    def test_replay_theater_determinism_and_crt_readback_soak(self) -> None:
        for hname, exe, lang_flag, env in self._hosts():
            lang_digests: dict[str, str] = {}
            for lang in ("en", "ar", "ja"):
                with self.subTest(host=hname, mode="replay_theater", lang=lang):
                    digests: list[str] = []
                    for it in range(REPLAY_ITERATIONS):
                        out_bmp = self.work / f"replay_{hname}_{lang}_{it}.bmp"
                        proc = self._run_host_render(
                            exe,
                            ["--replay-theater", lang_flag, lang],
                            env=env,
                            out_bmp=out_bmp,
                        )
                        self.assertEqual(
                            proc.returncode,
                            0,
                            f"{hname} --replay-theater {lang} iter {it} failed: {proc.stderr}",
                        )
                        offline.verify_bmp(out_bmp)
                        digests.append(_sha256(out_bmp))
                    self.assertEqual(
                        len(set(digests)),
                        1,
                        f"{hname} --replay-theater {lang} drifted across {REPLAY_ITERATIONS} runs: {digests}",
                    )
                    lang_digests[lang] = digests[0]

            with self.subTest(host=hname, mode="replay_theater", check="en_ar_ja_all_distinct"):
                self.assertEqual(
                    len(set(lang_digests.values())),
                    3,
                    f"{hname} --replay-theater EN/AR/JA collided: {lang_digests}",
                )

            with self.subTest(host=hname, mode="replay_theater_crt_ar"):
                crt_digests: list[str] = []
                for it in range(SHADER_ITERATIONS):
                    out_bmp = self.work / f"replay_crt_{hname}_ar_{it}.bmp"
                    proc = self._run_host_render(
                        exe,
                        ["--replay-theater", lang_flag, "ar", "--shader", "crt_scanlines"],
                        env=env,
                        out_bmp=out_bmp,
                    )
                    self.assertEqual(
                        proc.returncode,
                        0,
                        f"{hname} --replay-theater ar --shader crt_scanlines iter {it} failed: {proc.stderr}",
                    )
                    offline.verify_bmp(out_bmp)
                    crt_digests.append(_sha256(out_bmp))
                self.assertEqual(
                    len(set(crt_digests)),
                    1,
                    f"{hname} --replay-theater ar crt_scanlines drifted across {SHADER_ITERATIONS} runs",
                )
                self.assertNotEqual(crt_digests[0], lang_digests["ar"])

    def test_difficulty_profiles_determinism_and_default_frame_parity(self) -> None:
        for hname, exe, lang_flag, env in self._hosts():
            default_frames: dict[str, str] = {}
            for lang in ("en", "ar", "ja"):
                with self.subTest(host=hname, mode="default_frame", lang=lang):
                    bmp_def = self.work / f"diff_def_{hname}_{lang}.bmp"
                    p_def = self._run_host_render(
                        exe,
                        [lang_flag, lang],
                        env=env,
                        out_bmp=bmp_def,
                    )
                    self.assertEqual(p_def.returncode, 0, f"{hname} default {lang} failed: {p_def.stderr}")
                    offline.verify_bmp(bmp_def)
                    default_frames[lang] = _sha256(bmp_def)

            for profile in ("original", "story", "hard"):
                prof_hashes: dict[str, str] = {}
                for lang in ("en", "ar", "ja"):
                    with self.subTest(host=hname, difficulty=profile, lang=lang):
                        bmp1 = self.work / f"diff_{profile}_{hname}_{lang}_1.bmp"
                        bmp2 = self.work / f"diff_{profile}_{hname}_{lang}_2.bmp"
                        args = ["--difficulty", profile, lang_flag, lang]

                        p1 = self._run_host_render(exe, args, env=env, out_bmp=bmp1)
                        self.assertEqual(p1.returncode, 0, f"{hname} --difficulty {profile} {lang} run1 failed: {p1.stderr}")
                        offline.verify_bmp(bmp1)

                        p2 = self._run_host_render(exe, args, env=env, out_bmp=bmp2)
                        self.assertEqual(p2.returncode, 0, f"{hname} --difficulty {profile} {lang} run2 failed: {p2.stderr}")
                        offline.verify_bmp(bmp2)

                        sha1 = _sha256(bmp1)
                        sha2 = _sha256(bmp2)
                        self.assertEqual(sha1, sha2, f"{hname} --difficulty {profile} {lang} non-deterministic")
                        if profile == "original":
                            self.assertEqual(
                                sha1,
                                default_frames[lang],
                                f"{hname} --difficulty original {lang} altered default render frame",
                            )
                        prof_hashes[lang] = sha1

                with self.subTest(host=hname, difficulty=profile, check="en_ar_ja_all_distinct"):
                    self.assertEqual(
                        len(set(prof_hashes.values())),
                        3,
                        f"{hname} --difficulty {profile} EN/AR/JA collided: {prof_hashes}",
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
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(ShaderAndReplayDeterminismSoakTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
