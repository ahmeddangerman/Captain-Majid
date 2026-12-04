"""Synthetic password-content contracts; no original table literals or ROMs."""
import contextlib
import io
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import export_classic_original_password as exporter


def fixture():
    prg = bytearray(32 * 8192)

    def put(address, data):
        start = 8192 + address - 0xA000
        prg[start:start + len(data)] = data

    # Guard opcodes are setup only. Every extracted value below is synthetic.
    for address, pattern in exporter._GUARDS:
        put(address, bytes.fromhex(pattern.replace("??", "00")))
    fields = {
        "thresholds": tuple(i * 37 for i in range(64)),
        "cap": 0x7412,
        "permutation": bytes((i * 13 + 7) & 63 for i in range(64)),
        "offsets": bytes((6 * i) // 8 for i in range(18)),
        "bias": 0x0B67,
        "mode_threshold": 31,
        "restored_mode": 42,
        "confirm_marker": 220,
        "glyphs": bytes((i * 3 + 97) & 255 for i in range(65)),
        "keyboard": bytes((i * 7 + 50) & 255 for i in range(65)),
        "styles": bytes((5, 7, 11, 13)),
        "caret": bytes((i * 9 + 20) & 255 for i in range(18)),
        "output": bytes((i * 2 + 40) & 255 for i in range(18)),
        "movement": bytes((i % 11 - 5) & 255 for i in range(16)),
    }
    put(0xBA90, struct.pack("<64H", *fields["thresholds"]))
    put(0xBB10, struct.pack("<H", fields["cap"]))
    put(0xB255, fields["permutation"] + bytes((fields["confirm_marker"],)))
    put(0xAD8A, fields["offsets"])
    put(0xA42C, bytes((fields["bias"] & 255,)))
    put(0xA432, bytes((fields["bias"] >> 8,)))
    put(0xA02A, bytes((fields["mode_threshold"],)))
    put(0xA380, bytes((fields["restored_mode"],)))
    put(0xA237, bytes((fields["confirm_marker"],)))
    for address, name in ((0xBC6E, "glyphs"), (0xB1E8, "keyboard"),
                          (0xB229, "styles"), (0xB22D, "caret"),
                          (0xB241, "output"), (0xB2ED, "movement")):
        put(address, fields[name])
    return prg, fields


def expected_wire(fields):
    payload = struct.pack("<64HH", *fields["thresholds"], fields["cap"])
    payload += fields["permutation"] + fields["offsets"]
    payload += struct.pack("<HBBB", fields["bias"], fields["mode_threshold"],
                           fields["restored_mode"], fields["confirm_marker"])
    payload += b"".join(fields[name] for name in
                        ("glyphs", "keyboard", "styles", "caret", "output", "movement"))
    return b"CMJPWD01" + payload


class OriginalPasswordExporterTests(unittest.TestCase):
    def test_exact_wire_extracts_nonliteral_data_and_preserves_input(self):
        prg, fields = fixture()
        before = bytes(prg)
        expected = expected_wire(fields)
        self.assertEqual(len(expected), 411)
        self.assertEqual(exporter.export_classic_original_password(prg), expected)
        self.assertEqual(bytes(prg), before)
        self.assertEqual(exporter.export_classic_original_password(bytes(prg)), expected)

    def test_actual_mapper_window_is_required_and_alias_window_is_ignored(self):
        prg, fields = fixture()
        prg[3 * 8192:4 * 8192] = bytes([255] * 8192)
        self.assertEqual(exporter.export_classic_original_password(prg), expected_wire(fields))

    def test_every_owning_guard_is_required(self):
        for address, pattern in exporter._GUARDS:
            prg, _ = fixture()
            index = next(i for i in range(len(pattern) // 2)
                         if pattern[2 * i:2 * i + 2] != "??")
            prg[8192 + address - 0xA000 + index] ^= 1
            with self.subTest(address=address), self.assertRaises(ValueError):
                exporter.export_classic_original_password(prg)

    def test_invalid_prg_lengths_reject(self):
        for length in (0, 8192, 32 * 8192 - 1, 32 * 8192 + 1):
            with self.subTest(length=length), self.assertRaises(ValueError):
                exporter.export_classic_original_password(bytes(length))

    def test_cap_is_a_separate_word_without_extending_the_monotonic_curve(self):
        prg, fields = fixture()
        for cap in (0, 65535):
            prg[8192 + 0x1B10:8192 + 0x1B12] = struct.pack("<H", cap)
            fields["cap"] = cap
            self.assertEqual(exporter.export_classic_original_password(prg), expected_wire(fields))

    def test_confirmation_table_value_must_match_the_exported_operand(self):
        prg, _ = fixture()
        prg[8192 + 0x1295] ^= 1
        with self.assertRaises(ValueError):
            exporter.export_classic_original_password(prg)

    def test_bounded_reader_rejects_size_magic_and_semantic_corruption(self):
        _, fields = fixture()
        valid = expected_wire(fields)
        self.assertIsNone(exporter.validate_classic_original_password_content(valid))
        invalid = [b"", valid[:-1], valid + b"x", b"x" + valid[1:]]
        for index, value in ((8, 1), (8 + 40, 0),
                             (8 + 131, valid[8 + 130]),
                             (8 + 194 + 17, 0), (8 + 216, 63)):
            damaged = bytearray(valid)
            damaged[index] = value
            invalid.append(bytes(damaged))
        for data in invalid:
            with self.subTest(data_length=len(data)), self.assertRaises(ValueError):
                exporter.validate_classic_original_password_content(data)

    def test_full_bias_and_mode_bytes_and_opaque_layout_are_preserved(self):
        prg, fields = fixture()
        fields["bias"], fields["mode_threshold"], fields["restored_mode"] = 65535, 0, 255
        prg[8192 + 0x42C], prg[8192 + 0x432] = 255, 255
        prg[8192 + 0x02A], prg[8192 + 0x380] = 0, 255
        for address, name in ((0xBC6E, "glyphs"), (0xB1E8, "keyboard"),
                              (0xB229, "styles"), (0xB22D, "caret"), (0xB241, "output")):
            fields[name] = bytes([255] * len(fields[name]))
            start = 8192 + address - 0xA000
            prg[start:start + len(fields[name])] = fields[name]
        self.assertEqual(exporter.export_classic_original_password(prg), expected_wire(fields))

    def test_movement_admission_is_signed_and_keeps_the_65_cell_domain(self):
        _, fields = fixture()
        for raw in (65, 191):
            fields["movement"] = bytes([raw] * 16)
            exporter.validate_classic_original_password_content(expected_wire(fields))
        for raw in (66, 127, 128, 190):
            fields["movement"] = bytes([raw] * 16)
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                exporter.validate_classic_original_password_content(expected_wire(fields))

    def test_default_writer_rejects_the_real_checkout_independently_of_temp(self):
        _, fields = fixture()
        checkout = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory(dir=checkout) as directory:
            path = Path(directory) / "denied.cmjpwd"
            with self.assertRaises(ValueError):
                exporter.write_private_output(path, expected_wire(fields))
            self.assertFalse(path.exists())

    def test_writer_allows_only_sibling_private_root_exclusively_and_atomically(self):
        _, fields = fixture()
        valid = expected_wire(fields)
        # Isolate the source-relative root calculation; TEMP may itself be private.
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            checkout = root / "checkout"
            private = root / "Captain-Majid-analysis"
            checkout.mkdir()
            source = checkout / "tools" / "export_classic_original_password.py"
            with patch.object(exporter, "__file__", str(source)):
                for path in (checkout / "denied.bin", root / "outside.bin",
                             private / ".." / "escaped.bin"):
                    with self.subTest(path=path), self.assertRaises(ValueError):
                        exporter.write_private_output(path, valid)
                    self.assertFalse(path.exists())
                path = private / "valid" / "content.cmjpwd"
                with self.assertRaises(ValueError):
                    exporter.write_private_output(path, valid[:-1])
                self.assertFalse(path.exists())
                exporter.write_private_output(path, valid)
                self.assertEqual(path.read_bytes(), valid)
                with self.assertRaises(FileExistsError):
                    exporter.write_private_output(path, valid)
                self.assertEqual(path.read_bytes(), valid)

    def test_checkout_is_still_denied_when_its_name_matches_the_private_root(self):
        _, fields = fixture()
        with tempfile.TemporaryDirectory() as directory:
            checkout = Path(directory) / "Captain-Majid-analysis"
            source = checkout / "tools" / "export_classic_original_password.py"
            path = checkout / "denied.cmjpwd"
            with patch.object(exporter, "__file__", str(source)), self.assertRaises(ValueError):
                exporter.write_private_output(path, expected_wire(fields))
            self.assertFalse(path.exists())

    def test_cli_rejects_an_unapproved_rom_before_writing(self):
        with tempfile.TemporaryDirectory() as directory:
            rom = Path(directory) / "synthetic.input"
            output = Path(directory) / "forbidden.output"
            rom.write_bytes(b"NES\x1a" + bytes(393228))
            with patch("sys.argv", ["exporter", str(rom), str(output)]), \
                    contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                exporter.main()
            self.assertEqual(error.exception.code, 1)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
