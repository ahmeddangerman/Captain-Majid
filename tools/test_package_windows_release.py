"""Tests for portable Windows release packaging, ZIP roundtrip, mod validation, and host smoke."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from tools import classic_mod_validator as validator  # noqa: E402
from tools.package_windows_release import (  # noqa: E402
    ASIAN_CUP_LAUNCHER,
    ASIAN_CUP_MOD_PACK,
    GENERATED_LAUNCHERS,
    PORTABLE_README,
    RELAY_LAUNCHER,
    ROOT_LAUNCHERS,
    SDL2_FALLBACK_REL,
    SDL_LAUNCHERS,
    locate_runtime_dll,
    package_windows_portable,
    render_generated_launchers,
    render_mod_pack_launcher,
)


def _write_fake_pe(path: Path) -> None:
    # Valid tiny MZ + PE\0\0 + COFF x64 header matching validator's native PE check.
    buf = bytearray(256)
    buf[0:2] = b"MZ"
    buf[60:64] = (128).to_bytes(4, "little")
    buf[128:132] = b"PE\0\0"
    buf[132:134] = (0x8664).to_bytes(2, "little")
    path.write_bytes(bytes(buf))


def _synthetic_shot_pack() -> bytes:
    one_profile = b"\x01\x00"
    empty_vector = b"\x00\x00"
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    return b"".join(
        (
            b"CMJSHOT1",
            bytes(32),
            bytes(35),
            empty_vector,
            bytes(11),
            empty_vector,
            one_profile,
            bytes(31),
            one_profile,
            bytes(8),
            field_actions,
            field_actions,
            keeper_actions,
            bytes(10),
            one_profile,
            bytes(1),
            one_profile,
            bytes(2),
            bytes(4),
            bytes(2),
            bytes(4),
            bytes(8),
        )
    )


def _zip_directory(source_dir: Path, zip_path: Path) -> list[str]:
    names: list[str] = []
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for item in sorted(source_dir.rglob("*")):
            if item.is_file():
                rel = item.relative_to(source_dir).as_posix()
                zf.write(item, rel)
                names.append(rel)
    return names


def _verify_sha256sums(root_dir: Path) -> None:
    sums_path = root_dir / "SHA256SUMS"
    assert sums_path.is_file()
    lines = [ln for ln in sums_path.read_text(encoding="utf-8").splitlines() if ln.strip()]
    assert lines
    for line in lines:
        digest, rel = line.split("  ", 1)
        target = root_dir / rel
        assert target.is_file(), f"Missing SHA256SUMS file: {rel}"
        actual = hashlib.sha256(target.read_bytes()).hexdigest()
        assert actual == digest, f"SHA-256 mismatch for {rel}: {actual} != {digest}"


def _verify_bmp(path: Path) -> tuple[int, int, int]:
    data = path.read_bytes()
    assert len(data) >= 54 and data[:2] == b"BM", f"Invalid BMP signature: {path}"
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    height = abs(height)
    assert width > 0 and height > 0 and bpp in (24, 32), f"Bad BMP {width}x{height}@{bpp}"
    assert len(data) > 10_000, f"Unexpectedly small BMP ({len(data)} bytes)"
    return width, height, len(data)


class PackageWindowsReleaseTests(unittest.TestCase):
    def test_packages_clean_portable_release_zip_and_rejects_private_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            build_dir = root / "build"
            build_dir.mkdir()
            _write_fake_pe(build_dir / "captain-match-window.exe")
            _write_fake_pe(build_dir / "captain-classic-sdl.exe")
            _write_fake_pe(build_dir / "SDL2.dll")

            out_dir = root / "portable-out"
            report = package_windows_portable(REPO, build_dir, out_dir)
            self.assertTrue(report["valid"], report["errors"])

            zip_path = root / "portable-release.zip"
            packed_names = set(_zip_directory(out_dir, zip_path))
            for expected in (
                "captain-match-window.exe",
                "captain-classic-sdl.exe",
                "SDL2.dll",
                *ROOT_LAUNCHERS,
                *(name for name, _ in SDL_LAUNCHERS),
                "examples/classic_mod_kit/manifest.json",
                "examples/classic_mod_kit/scripts.json",
                "examples/classic_mod_kit/shader_preset.json",
                "examples/classic_mod_kit/story_pack.json",
                "examples/rebirth_showcase_kit/manifest.json",
                "examples/rebirth_showcase_kit/scripts.json",
                "docs/PLAYABLE_DEMO.md",
                "docs/ENGINE_FOUNDATION_AND_MODDING.md",
                "README_PORTABLE.txt",
                "SHA256SUMS",
            ):
                self.assertIn(expected, packed_names)

            extracted = root / "extracted"
            with zipfile.ZipFile(zip_path, "r") as zf:
                zf.extractall(extracted)

            _verify_sha256sums(extracted)
            mod_report = validator.validate_pack(extracted / "examples" / "classic_mod_kit")
            self.assertTrue(mod_report["valid"], mod_report["errors"])
            showcase_report = validator.validate_pack(extracted / "examples" / "rebirth_showcase_kit")
            self.assertTrue(showcase_report["valid"], showcase_report["errors"])

            # Injecting a private .nes or .cmjpack file must fail cleanly without creating target.
            (build_dir / "leak.nes").write_bytes(b"NES\x1a")
            bad_out = root / "portable-bad"
            bad_report = package_windows_portable(REPO, build_dir, bad_out)
            self.assertFalse(bad_report["valid"])
            self.assertFalse(bad_out.exists())

    def test_portable_zip_extract_validates_and_launches_both_hosts(self):
        real_build = REPO / "build" / "task013-msvc-final"
        required = (
            real_build / "captain-match-window.exe",
            real_build / "captain-classic-sdl.exe",
            real_build / "match-runtime-tests.exe",
            real_build / "captain-match-lab.exe",
        )
        if not all(p.is_file() for p in required):
            self.skipTest("Compiled build/task013-msvc-final executables not present")

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            staged = root / "staged"
            report = package_windows_portable(REPO, real_build, staged)
            self.assertTrue(report["valid"], report["errors"])

            zip_path = root / "captain-majid-portable.zip"
            packed_names = set(_zip_directory(staged, zip_path))
            self.assertIn("examples/classic_mod_kit/scripts.json", packed_names)
            self.assertIn("examples/rebirth_showcase_kit/scripts.json", packed_names)
            self.assertIn("docs/ENGINE_FOUNDATION_AND_MODDING.md", packed_names)
            self.assertIn("Open Creator Studio.cmd", packed_names)

            extracted = root / "extracted"
            with zipfile.ZipFile(zip_path, "r") as zf:
                zf.extractall(extracted)
            _verify_sha256sums(extracted)

            # Validate extracted mod kit via classic_mod_validator CLI
            val_proc = subprocess.run(
                [sys.executable, str(REPO / "tools" / "classic_mod_validator.py"), str(extracted / "examples" / "classic_mod_kit")],
                cwd=str(REPO),
                capture_output=True,
                text=True,
                timeout=30,
                check=True,
            )
            cli_report = json.loads(val_proc.stdout)
            self.assertTrue(cli_report["valid"], cli_report["errors"])

            # Prepare synthetic zero-ROM save in scratch outside extracted tree
            scratch = root / "scratch"
            scratch.mkdir()
            pack = scratch / "smoke.cmjpack"
            pack.write_bytes(_synthetic_shot_pack())
            sess = scratch / "smoke.cmjsession"
            save = scratch / "smoke.cmjmatch"
            subprocess.run(
                [str(real_build / "match-runtime-tests.exe"), "--write-synthetic-pass-target", str(sess)],
                cwd=str(scratch),
                capture_output=True,
                check=True,
                timeout=20,
            )
            subprocess.run(
                [str(real_build / "captain-match-lab.exe"), str(pack), str(sess), "--demo", "1", "5", "--save", str(save)],
                cwd=str(scratch),
                capture_output=True,
                check=True,
                timeout=20,
            )

            sdl_bmp = scratch / "zip_sdl_ar.bmp"
            win_bmp = scratch / "zip_win_ar.bmp"
            sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
            subprocess.run(
                [
                    str(extracted / "captain-classic-sdl.exe"),
                    str(pack),
                    "--resume",
                    str(save),
                    "--mod-pack",
                    "examples/classic_mod_kit",
                    "--story-preview",
                    "--lang",
                    "ar",
                    "--no-audio",
                    "--render-check",
                    str(sdl_bmp),
                ],
                cwd=str(extracted),
                env=sdl_env,
                capture_output=True,
                check=True,
                timeout=30,
            )
            sw, sh, _ = _verify_bmp(sdl_bmp)
            self.assertEqual((sw, sh), (960, 720))

            subprocess.run(
                [
                    str(extracted / "captain-match-window.exe"),
                    str(pack),
                    "--resume",
                    str(save),
                    "--mod-pack",
                    "examples/classic_mod_kit",
                    "--story-preview",
                    "--language",
                    "ar",
                    "--no-audio",
                    "--render-check",
                    str(win_bmp),
                ],
                cwd=str(extracted),
                capture_output=True,
                check=True,
                timeout=30,
            )
            ww, wh, _ = _verify_bmp(win_bmp)
            self.assertEqual((ww, wh), (1200, 760))


class PortableLauncherTests(unittest.TestCase):
    """Generated one-click launchers, optional relay EXE and SDL2.dll auto-location."""

    def _stage(self, root: Path, *, relay: bool, sdl_dll: bool, source_root: Path = REPO) -> tuple[dict, Path]:
        build_dir = root / "build"
        build_dir.mkdir()
        _write_fake_pe(build_dir / "captain-match-window.exe")
        _write_fake_pe(build_dir / "captain-classic-sdl.exe")
        if relay:
            _write_fake_pe(build_dir / "captain-online-relay.exe")
        if sdl_dll:
            _write_fake_pe(build_dir / "SDL2.dll")
        out_dir = root / "portable-out"
        return package_windows_portable(source_root, build_dir, out_dir), out_dir

    def test_generated_sdl_launchers_use_lang_and_are_hashed(self):
        with tempfile.TemporaryDirectory() as tmp:
            report, out_dir = self._stage(Path(tmp), relay=False, sdl_dll=True)
            self.assertTrue(report["valid"], report["errors"])
            for name, lang in SDL_LAUNCHERS:
                text = (out_dir / name).read_bytes().decode("ascii")
                self.assertIn("\r\n", text)
                self.assertNotIn("\n", text.replace("\r\n", ""))
                self.assertIn(f"--first-match", text)
                self.assertIn(f"--lang {lang} ", text)
                self.assertNotIn("--language", text)
                self.assertIn('set "game=%~dp0captain-classic-sdl.exe"', text)
                self.assertNotIn("captain-match-window.exe\"", text)
            self.assertFalse((out_dir / RELAY_LAUNCHER).exists())
            self.assertFalse((out_dir / "captain-online-relay.exe").exists())
            _verify_sha256sums(out_dir)
            sums = (out_dir / "SHA256SUMS").read_text(encoding="utf-8")
            for name, _ in SDL_LAUNCHERS:
                self.assertIn(f"  {name}\n", sums.replace("\r\n", "\n"))

    def test_relay_exe_and_launcher_only_when_relay_in_build_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            report, out_dir = self._stage(Path(tmp), relay=True, sdl_dll=True)
            self.assertTrue(report["valid"], report["errors"])
            self.assertTrue((out_dir / "captain-online-relay.exe").is_file())
            text = (out_dir / RELAY_LAUNCHER).read_bytes().decode("ascii")
            self.assertIn("captain-online-relay.exe", text)
            self.assertIn("--port", text)
            _verify_sha256sums(out_dir)
            sums = (out_dir / "SHA256SUMS").read_text(encoding="utf-8")
            self.assertIn("captain-online-relay.exe", sums)
            self.assertIn(RELAY_LAUNCHER, sums)

    def test_generated_launchers_stay_out_of_the_repo_root(self):
        before = {p.name for p in REPO.glob("*.cmd")}
        with tempfile.TemporaryDirectory() as tmp:
            report, _ = self._stage(Path(tmp), relay=True, sdl_dll=True)
            self.assertTrue(report["valid"], report["errors"])
        self.assertEqual(before, {p.name for p in REPO.glob("*.cmd")})
        for name in GENERATED_LAUNCHERS:
            self.assertFalse((REPO / name).exists(), name)

    def test_dry_run_creates_nothing_and_reports_generated_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            build_dir = root / "build"
            build_dir.mkdir()
            _write_fake_pe(build_dir / "captain-match-window.exe")
            _write_fake_pe(build_dir / "captain-classic-sdl.exe")
            _write_fake_pe(build_dir / "SDL2.dll")
            out_dir = root / "dry"
            report = package_windows_portable(REPO, build_dir, out_dir, dry_run=True)
            self.assertTrue(report["valid"], report["errors"])
            self.assertFalse(out_dir.exists())
            paths = {f["path"] for f in report["files"]}
            for name, _ in SDL_LAUNCHERS:
                self.assertIn(name, paths)

    def test_sdl2_dll_falls_back_to_source_sdk_when_missing_in_build_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fake_source = root / "source"
            shutil.copytree(REPO / "examples", fake_source / "examples")
            (fake_source / "docs").mkdir()
            sdk_bin = fake_source / Path(SDL2_FALLBACK_REL)
            sdk_bin.mkdir(parents=True)
            _write_fake_pe(sdk_bin / "SDL2.dll")
            report, out_dir = self._stage(root, relay=False, sdl_dll=False, source_root=fake_source)
            self.assertTrue(report["valid"], report["errors"])
            self.assertEqual((out_dir / "SDL2.dll").read_bytes(), (sdk_bin / "SDL2.dll").read_bytes())
            _verify_sha256sums(out_dir)

    def test_build_dir_sdl2_dll_wins_over_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fake_source = root / "source"
            shutil.copytree(REPO / "examples", fake_source / "examples")
            sdk_bin = fake_source / Path(SDL2_FALLBACK_REL)
            sdk_bin.mkdir(parents=True)
            _write_fake_pe(sdk_bin / "SDL2.dll")
            build_dir = root / "build"
            build_dir.mkdir()
            _write_fake_pe(build_dir / "captain-match-window.exe")
            _write_fake_pe(build_dir / "captain-classic-sdl.exe")
            _write_fake_pe(build_dir / "SDL2.dll")
            with open(build_dir / "SDL2.dll", "ab") as handle:
                handle.write(b"build-copy")
            self.assertEqual(locate_runtime_dll(fake_source, build_dir, "SDL2.dll"), build_dir / "SDL2.dll")

    def test_no_sdl2_dll_anywhere_is_not_fatal(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fake_source = root / "source"
            shutil.copytree(REPO / "examples", fake_source / "examples")
            report, out_dir = self._stage(root, relay=False, sdl_dll=False, source_root=fake_source)
            self.assertTrue(report["valid"], report["errors"])
            self.assertFalse((out_dir / "SDL2.dll").exists())

    def test_symlinked_sdl2_dll_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            real = root / "real.dll"
            _write_fake_pe(real)
            build_dir = root / "build"
            build_dir.mkdir()
            link = build_dir / "SDL2.dll"
            try:
                os.symlink(real, link)
            except (OSError, NotImplementedError):
                self.skipTest("symlink creation not permitted")
            fake_source = root / "source"
            fake_source.mkdir()
            self.assertIsNone(locate_runtime_dll(fake_source, build_dir, "SDL2.dll"))

    def test_readme_documents_lang_vs_language_audio_and_relay(self):
        for needle in ("--lang", "--language", "chiptune", "captain-online-relay", "--first-match", "SHA256SUMS"):
            self.assertIn(needle, PORTABLE_README)
        for name in GENERATED_LAUNCHERS:
            self.assertIn(name, PORTABLE_README)
        self.assertTrue(PORTABLE_README.isascii())
        self.assertTrue(all(lang in PORTABLE_README for lang in ("--lang ar", "--lang en", "--lang ja")))

    def test_optional_asian_cup_mod_launcher_staged_when_pack_present(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fake_source = root / "source"
            shutil.copytree(REPO / "examples" / "classic_mod_kit", fake_source / "examples" / "classic_mod_kit")
            asia_dir = fake_source / "examples" / "asia-cup-story-pack"
            asia_dir.mkdir(parents=True)
            (asia_dir / "manifest.json").write_text(
                json.dumps({
                    "schema_version": 1,
                    "pack_id": "test.asia.cup",
                    "version": "1.0.0",
                    "title": {"en": "Asian Cup", "ar": "بطولة آسيا", "ja": "アジア杯"},
                    "description": {"en": "Asian Cup Mod", "ar": "تعديل بطولة آسيا", "ja": "アジア杯モッド"},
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
                    "entry_scene_id": "opener",
                    "scenes": [{
                        "scene_id": "opener",
                        "lines": [{
                            "speaker": {"en": "Tsubasa", "ar": "تسوباسا", "ja": "翼"},
                            "body": {"en": "Kickoff!", "ar": "انطلاق!", "ja": "キックオフ！"},
                        }],
                    }],
                }, ensure_ascii=False),
                encoding="utf-8",
            )
            (fake_source / "docs").mkdir()

            report, out_dir = self._stage(root, relay=True, sdl_dll=True, source_root=fake_source)
            self.assertTrue(report["valid"], report["errors"])
            self.assertEqual(len(report["errors"]), 0)
            self.assertTrue((out_dir / ASIAN_CUP_LAUNCHER).is_file())
            self.assertTrue((out_dir / "examples" / "asia-cup-story-pack" / "manifest.json").is_file())
            self.assertTrue((out_dir / RELAY_LAUNCHER).is_file())

            cmd_text = (out_dir / ASIAN_CUP_LAUNCHER).read_bytes().decode("ascii")
            self.assertIn("\r\n", cmd_text)
            self.assertNotIn("\n", cmd_text.replace("\r\n", ""))
            self.assertIn("--lang ar ", cmd_text)
            self.assertIn('--mod-pack "%modpack%"', cmd_text)
            self.assertIn("examples\\asia-cup-story-pack", cmd_text)
            self.assertIn("--difficulty story", cmd_text)
            self.assertIn("--story-preview", cmd_text)
            _verify_sha256sums(out_dir)

            # Injecting a forbidden file inside asia-cup-story-pack must fail cleanly
            (asia_dir / "bad.nes").write_bytes(b"NES\x1a")
            bad_out = root / "bad-asia-out"
            bad_report = package_windows_portable(fake_source, root / "build", bad_out)
            self.assertFalse(bad_report["valid"])
            self.assertFalse(bad_out.exists())

    def test_custom_mod_shortcut_validation_and_rendering(self):
        launchers = render_generated_launchers(
            False,
            include_asian_cup=False,
            mod_shortcuts=[("Play Starter Kit (Arabic).cmd", "examples/classic_mod_kit", "ar", "original")],
        )
        self.assertIn("Play Starter Kit (Arabic).cmd", launchers)
        self.assertNotIn(ASIAN_CUP_LAUNCHER, launchers)
        self.assertIn("--difficulty original", launchers["Play Starter Kit (Arabic).cmd"])
        with self.assertRaises(ValueError):
            render_mod_pack_launcher("../escape", lang="ar")
        with self.assertRaises(ValueError):
            render_mod_pack_launcher("examples/classic_mod_kit", lang="fr")
        with self.assertRaises(ValueError):
            render_generated_launchers(False, mod_shortcuts=[("bad/name.cmd", "examples/classic_mod_kit", "ar", "story")])


if __name__ == "__main__":
    unittest.main(verbosity=2)
