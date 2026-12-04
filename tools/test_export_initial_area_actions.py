"""Synthetic extraction/privacy checks; no original table values are stored."""
import contextlib
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import export_initial_area_actions as exporter


def fixture():
    prg = bytearray(32 * 8192)
    # Instruction guards pin the original readers, not gameplay table contents.
    guards = (
        (0x834C, "ae3b04bdd7830a0a853b"),
        (0x8356, "ae3d04a902ac4204f007c00bf003bddd83"),
        (0x8367, "18653baa0a853ba901bce18320e98e"),
        (0x90DD, "ae3b04bd09914c03c6"),
    )
    for address, encoded in guards:
        start = 26 * 8192 + address - 0x8000
        prg[start:start + len(encoded) // 2] = bytes.fromhex(encoded)
    groups = bytes((11, 23, 35, 47, 59, 71))
    elapsed = bytes((81, 93, 105, 117, 129, 141))
    prg[26 * 8192 + 0x3D7:26 * 8192 + 0x3DD] = groups
    prg[26 * 8192 + 0x1109:26 * 8192 + 0x110F] = elapsed
    return prg, groups + elapsed, guards


class InitialAreaActionExporterTests(unittest.TestCase):
    def test_wire_is_six_attack_groups_then_six_empty_elapsed_bytes(self):
        prg, expected, _ = fixture()
        before = bytes(prg)
        result = exporter.export_initial_area_actions(prg)
        self.assertEqual(result, expected)
        self.assertIsInstance(result, bytes)
        self.assertEqual(len(result), 12)
        self.assertEqual(bytes(prg), before)

    def test_every_byte_of_each_owning_guard_is_required(self):
        _, _, guards = fixture()
        for address, encoded in guards:
            for offset in range(len(encoded) // 2):
                prg, _, _ = fixture()
                prg[26 * 8192 + address - 0x8000 + offset] ^= 1
                with self.subTest(address=address, offset=offset), self.assertRaises(ValueError):
                    exporter.export_initial_area_actions(prg)

    def test_exact_prg_size_is_required(self):
        for size in (0, 8192, 32 * 8192 - 1, 32 * 8192 + 1):
            with self.subTest(size=size), self.assertRaises(ValueError):
                exporter.export_initial_area_actions(bytes(size))

    def test_physical_bank26_cpu8000_mapping_excludes_alias_and_adjacent_bytes(self):
        prg, expected, _ = fixture()
        # Neither the adjacent own-area table nor other mapped banks are inputs.
        prg[26 * 8192 + 0xA63:26 * 8192 + 0xA69] = bytes([255] * 6)
        for bank in (25, 27):
            prg[bank * 8192 + 0x3D7:bank * 8192 + 0x3DD] = bytes([255] * 6)
            prg[bank * 8192 + 0x1109:bank * 8192 + 0x110F] = bytes([255] * 6)
        for offset in (0x3D6, 0x3DD, 0x1108, 0x110F):
            prg[26 * 8192 + offset] = 255
        self.assertEqual(exporter.export_initial_area_actions(prg), expected)

    def test_table_bytes_are_copied_without_unproved_normalization(self):
        prg, _, _ = fixture()
        prg[26 * 8192 + 0x3D7:26 * 8192 + 0x3DD] = bytes((255, 0, 128, 3, 254, 1))
        prg[26 * 8192 + 0x1109:26 * 8192 + 0x110F] = bytes((0, 255, 128, 127, 254, 1))
        self.assertEqual(exporter.export_initial_area_actions(memoryview(prg)),
                         bytes((255, 0, 128, 3, 254, 1, 0, 255, 128, 127, 254, 1)))

    def test_default_writer_denies_checkout_independently_of_temp(self):
        checkout = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory(dir=checkout) as directory:
            target = Path(directory) / "denied.bin"
            with self.assertRaises(ValueError):
                exporter.write_private_output(target, bytes(12))
            self.assertFalse(target.exists())

    def test_writer_allows_only_sibling_private_root_and_never_overwrites(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            checkout = root / "checkout"
            source = checkout / "tools" / "export_initial_area_actions.py"
            private = root / "Captain-Majid-analysis"
            with patch.object(exporter, "__file__", str(source)):
                for target in (checkout / "denied.bin", root / "outside.bin",
                               private / ".." / "escaped.bin"):
                    with self.subTest(target=target), self.assertRaises(ValueError):
                        exporter.write_private_output(target, bytes(12))
                    self.assertFalse(target.exists())
                target = private / "nested" / "suffix.bin"
                payload = bytes(range(12))
                exporter.write_private_output(target, payload)
                self.assertTrue(target.is_file())
                self.assertEqual(target.read_bytes(), payload)
                with self.assertRaises(FileExistsError):
                    exporter.write_private_output(target, bytes([255] * 12))
                self.assertEqual(target.read_bytes(), payload)

    def test_invalid_payload_cannot_create_output_or_parent(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "checkout" / "tools" / "export_initial_area_actions.py"
            target = root / "Captain-Majid-analysis" / "new-parent" / "suffix.bin"
            with patch.object(exporter, "__file__", str(source)):
                for payload in (b"", bytes(11), bytes(13), "abcdefghijkl"):
                    with self.subTest(payload=payload), self.assertRaises(ValueError):
                        exporter.write_private_output(target, payload)
                self.assertFalse(target.parent.exists())

    def test_wide_memoryview_rejects_before_creating_output_or_parent(self):
        payload = memoryview(bytearray(24)).cast("H")
        self.assertEqual(len(payload), 12)
        self.assertEqual(payload.nbytes, 24)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "checkout" / "tools" / "export_initial_area_actions.py"
            target = root / "Captain-Majid-analysis" / "new-parent" / "suffix.bin"
            with patch.object(exporter, "__file__", str(source)), self.assertRaises(ValueError):
                exporter.write_private_output(target, payload)
            self.assertFalse(target.exists())
            self.assertFalse(target.parent.exists())

    def test_strided_memoryview_writes_exactly_its_twelve_bytes(self):
        payload = memoryview(bytearray(range(24)))[::2]
        self.assertEqual(len(payload), 12)
        self.assertFalse(payload.contiguous)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "checkout" / "tools" / "export_initial_area_actions.py"
            target = root / "Captain-Majid-analysis" / "new-parent" / "suffix.bin"
            with patch.object(exporter, "__file__", str(source)):
                exporter.write_private_output(target, payload)
            self.assertEqual(target.read_bytes(), bytes(payload))
            self.assertEqual(target.stat().st_size, 12)

    def test_checkout_cannot_become_private_by_matching_the_private_root_name(self):
        with tempfile.TemporaryDirectory() as directory:
            checkout = Path(directory) / "Captain-Majid-analysis"
            target = checkout / "denied.bin"
            source = checkout / "tools" / "export_initial_area_actions.py"
            with patch.object(exporter, "__file__", str(source)), self.assertRaises(ValueError):
                exporter.write_private_output(target, bytes(12))
            self.assertFalse(target.exists())

    def test_cli_rejects_unapproved_rom_before_creating_output(self):
        with tempfile.TemporaryDirectory() as directory:
            rom = Path(directory) / "synthetic.nes"
            target = Path(directory) / "denied.bin"
            for data in (b"NES\x1a", b"NES\x1a" + bytes(393228)):
                rom.write_bytes(data)
                with patch("sys.argv", ["exporter", str(rom), str(target)]), \
                        contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                    exporter.main()
                self.assertEqual(error.exception.code, 1)
                self.assertFalse(target.exists())

    def test_cli_uses_approved_payload_then_exclusive_private_writer(self):
        prg, expected, _ = fixture()
        data = b"NES\x1a" + bytes(12) + prg + bytes(131072)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            rom = root / "synthetic.nes"
            rom.write_bytes(data)
            target = root / "Captain-Majid-analysis" / "suffix.bin"
            source = root / "checkout" / "tools" / "export_initial_area_actions.py"
            with patch.object(exporter, "__file__", str(source)), \
                    patch.object(exporter, "PAYLOAD_SHA256", hashlib.sha256(data[16:]).hexdigest(), create=True), \
                    patch("sys.argv", ["exporter", str(rom), str(target)]), \
                    contextlib.redirect_stdout(io.StringIO()) as stdout:
                self.assertEqual(exporter.main(), 0)
                self.assertTrue(target.is_file())
                self.assertEqual(target.read_bytes(), expected)
                self.assertIn(hashlib.sha256(expected).hexdigest(), stdout.getvalue())
                with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                    exporter.main()
                self.assertEqual(error.exception.code, 1)
                self.assertEqual(target.read_bytes(), expected)


if __name__ == "__main__":
    unittest.main()
