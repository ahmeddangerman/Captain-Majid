import tempfile
import unittest
from pathlib import Path

from tools.package_windows_release import package_windows_portable

REPO = Path(__file__).resolve().parent.parent


def _write_fake_pe(path: Path) -> None:
    # Valid tiny MZ + PE\0\0 + COFF x64 header matching validator's native PE check.
    buf = bytearray(256)
    buf[0:2] = b"MZ"
    buf[60:64] = (128).to_bytes(4, "little")
    buf[128:132] = b"PE\0\0"
    buf[132:134] = (0x8664).to_bytes(2, "little")
    path.write_bytes(bytes(buf))


class PackageWindowsReleaseTests(unittest.TestCase):
    def test_packages_clean_portable_release_and_rejects_private_files(self):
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
            self.assertTrue((out_dir / "captain-match-window.exe").is_file())
            self.assertTrue((out_dir / "captain-classic-sdl.exe").is_file())
            self.assertTrue((out_dir / "SDL2.dll").is_file())
            self.assertTrue((out_dir / "Open Creator Studio.cmd").is_file())
            self.assertTrue((out_dir / "examples" / "classic_mod_kit" / "manifest.json").is_file())
            self.assertTrue((out_dir / "README_PORTABLE.txt").is_file())
            self.assertTrue((out_dir / "SHA256SUMS").is_file())

            # Injecting a private .nes or .cmjpack file must fail cleanly without creating target.
            (build_dir / "leak.nes").write_bytes(b"NES\x1a")
            bad_out = root / "portable-bad"
            bad_report = package_windows_portable(REPO, build_dir, bad_out)
            self.assertFalse(bad_report["valid"])
            self.assertFalse(bad_out.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
