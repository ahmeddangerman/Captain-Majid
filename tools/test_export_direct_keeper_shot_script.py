"""ROM-free tests for the opaque mapped script12 callback table."""
import unittest

from export_direct_keeper_flow import read_direct_keeper_shot_script


class ShotScriptExporterTests(unittest.TestCase):
    def valid_read(self, window):
        try:
            return read_direct_keeper_shot_script(window)
        except ValueError as error:
            self.fail(f"A valid mapped window was rejected: {error}")

    def test_asymmetric_rows_and_interior_sentinels_are_not_sorted(self):
        rows = bytes((i * 37 + 19) & 255 for i in range(35))
        rows = rows[:21] + bytes((255, 1, 7)) + rows[24:]
        window = bytearray(0x4000)
        window[0x308:0x32B] = rows
        before = bytes(window)
        self.assertEqual(self.valid_read(window), rows)
        self.assertEqual(bytes(window), before)

    def test_only_the_owning_thirty_five_bytes_are_read(self):
        window = bytearray([211] * 0x4000)
        window[0x308:0x32B] = bytes(range(35))
        window[0x307] = 93
        window[0x32B] = 187
        self.assertEqual(self.valid_read(window), bytes(range(35)))

    def test_bytes_bytearray_and_opaque_extreme_rows_preserve_values(self):
        for value in (0, 255):
            for factory in (bytes, bytearray):
                with self.subTest(value=value, factory=factory.__name__):
                    self.assertEqual(self.valid_read(factory([value] * 0x4000)),
                                     bytes([value] * 35))

    def test_inexact_windows_and_other_types_are_rejected(self):
        for window in (b"", bytes(0x3FFF), bytes(0x4001), bytes(0x10000),
                       [0] * 0x4000, "x" * 0x4000, None):
            with self.subTest(kind=type(window).__name__, size=len(window) if window is not None else None):
                with self.assertRaises(ValueError):
                    read_direct_keeper_shot_script(window)


if __name__ == "__main__":
    unittest.main()
