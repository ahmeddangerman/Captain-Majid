"""Synthetic contract checks; these contain no original table values."""
from pathlib import Path
import tempfile
import unittest

from export_classic_progression import export_classic_progression, write_private_output


def fixture():
    prg = bytearray(32 * 8192)
    def put(bank, address, data):
        start = bank * 8192 + (address & 8191)
        prg[start:start + len(data)] = data
    # Owning instruction guards, not gameplay-table contents.
    put(1, 0xb032, bytes.fromhex("a280cacaa5e6dd90baa5e7fd91ba90f28a4a60"))
    put(1, 0xb050, bytes.fromhex("a526c910f016c90cf00bc906d042a010a2bb4c70b0a01aa2bb4c70b0a024a2bb84e686e7"))
    put(1, 0xb074, bytes.fromhex("a0ecb96803996a05c8d0f7a90085e9"))
    put(1, 0xb083, bytes.fromhex("4aa8b1e6aaa4e9bd5606995404bd5706995504e6e9e6e9a5e9c914d0e360"))
    put(2, 0xa8a8, bytes.fromhex("a626bd75aa852a"))
    thresholds = [i * 257 for i in range(64)]
    put(1, 0xba90, b"".join(x.to_bytes(2, "little") for x in thresholds))
    rows = [list(range(10)), list(reversed(range(10))), [i // 2 for i in range(10)]]
    for address, row in zip((0xbb10, 0xbb1a, 0xbb24), rows):
        put(1, address, bytes(2 * x for x in row))
    campaigns = [i % 3 for i in range(34)]
    put(2, 0xaa75, bytes(campaigns))
    return prg, thresholds, rows, campaigns


class ProgressionExporterTests(unittest.TestCase):
    def test_wire_is_exact_64_words_then_normalized_rows_then_stage_campaigns(self):
        prg, thresholds, rows, campaigns = fixture()
        expected = (b"".join(x.to_bytes(2, "little") for x in thresholds) +
                    bytes(x for row in rows for x in row) + bytes(campaigns))
        self.assertEqual(export_classic_progression(prg), expected)
        self.assertEqual(len(expected), 128 + 30 + 34)

    def test_each_owning_instruction_guard_is_required(self):
        for bank, address in ((1, 0xb032), (1, 0xb050), (1, 0xb074), (1, 0xb083), (2, 0xa8a8)):
            prg, *_ = fixture()
            prg[bank * 8192 + (address & 8191)] ^= 1
            with self.subTest(bank=bank, address=address), self.assertRaises(ValueError):
                export_classic_progression(prg)

    def test_wrong_prg_size_rejects(self):
        with self.assertRaises(ValueError):
            export_classic_progression(bytes(8192))

    def test_curve_requires_zero_start_and_nondecreasing_words(self):
        for index, value in ((0, 1), (20, 0)):
            prg, *_ = fixture()
            start = 8192 + 0x1a90 + index * 2
            prg[start:start + 2] = value.to_bytes(2, "little")
            with self.subTest(index=index), self.assertRaises(ValueError):
                export_classic_progression(prg)

    def test_remap_offsets_must_be_even_and_within_saved_ten_words(self):
        for value in (1, 19, 20, 255):
            prg, *_ = fixture()
            prg[8192 + 0x1b10] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                export_classic_progression(prg)

    def test_duplicate_remap_sources_are_preserved(self):
        prg, _, rows, _ = fixture()
        self.assertEqual(list(export_classic_progression(prg)[148:158]), rows[2])

    def test_campaign_domain_is_checked(self):
        prg, *_ = fixture()
        prg[2 * 8192 + 0xa75] = 3
        with self.assertRaises(ValueError):
            export_classic_progression(prg)

    def test_mapper_namespace_and_curve_cap_do_not_read_the_alias_window(self):
        prg, _, _, campaigns = fixture()
        # Fill the wrong physical bank; the real CPU A000 mapping is bank2.
        prg[3 * 8192 + 0xa75:3 * 8192 + 0xa75 + 34] = bytes([255] * 34)
        before = export_classic_progression(prg)
        prg[8192 + 0x1b10:8192 + 0x1b12] = bytes((16, 18))
        after = export_classic_progression(prg)
        self.assertEqual(before[:128], after[:128])  # The65th word is not a level threshold.
        self.assertEqual(list(after[-34:]), campaigns)

    def test_output_is_exclusive_and_cannot_enter_the_checkout(self):
        # CTest can legitimately put TEMP inside Captain-Majid-analysis.
        # The rejected destination must be the checkout, regardless of TEMP.
        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]) as directory:
            denied_path = Path(directory) / "synthetic.bin"
            with self.assertRaises(ValueError):
                write_private_output(denied_path, bytes(192))
            self.assertFalse(denied_path.exists())
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "synthetic.bin"
            write_private_output(path, bytes(192), private_root=Path(directory))
            self.assertEqual(path.read_bytes(), bytes(192))
            with self.assertRaises(FileExistsError):
                write_private_output(path, bytes([1] * 192), private_root=Path(directory))
            self.assertEqual(path.read_bytes(), bytes(192))


if __name__ == "__main__":
    unittest.main()
