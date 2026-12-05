"""Tests for portable Windows release packaging, ZIP roundtrip, mod validation, and host smoke."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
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
from tools.package_windows_release import ROOT_LAUNCHERS, package_windows_portable  # noqa: E402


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


if __name__ == "__main__":
    unittest.main(verbosity=2)
