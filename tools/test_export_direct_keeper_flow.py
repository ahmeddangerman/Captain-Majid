"""ROM-free asymmetric mapped-window tests; no original table bytes."""
import unittest

from export_direct_keeper_flow import (
    export_direct_keeper_flow,
    read_direct_keeper_human_directions,
    read_direct_keeper_result_thresholds,
)


def fixture(pointer=0xA123):
    gameplay = bytearray(0x4000)
    menu = bytearray(0x4000)
    gameplay[0x8D9B - 0x8000:0x8D9D - 0x8000] = pointer.to_bytes(2, "little")
    for index, pair in ((4, (37, 229)), (5, (113, 19))):
        start = pointer - 0x8000 + 2 * index
        gameplay[start:start + 2] = bytes(pair)
    gameplay[0x87DB - 0x8000] = 0x83
    gameplay[0x87DC - 0x8000] = 0x7F
    menu[0xD359 - 0xC000:0xD362 - 0xC000] = bytes((201, 203, 205, 31, 207, 209, 219, 211, 213))
    return gameplay, menu


class DirectKeeperFlowExporterTests(unittest.TestCase):
    def test_exact_suffix_uses_role_windows_and_pointer_relative_pairs(self):
        gameplay, menu = fixture()
        before = bytes(gameplay), bytes(menu)
        actual = export_direct_keeper_flow(gameplay, menu)
        self.assertEqual(actual, bytes((31, 219, 37, 229, 1, 113, 19, 0)))
        self.assertEqual(len(actual), 8)
        self.assertEqual((bytes(gameplay), bytes(menu)), before)

    def test_both_pointer_bounds_include_the_last_consumed_pair_byte(self):
        for pointer in (0x8000, 0xBFF4):
            with self.subTest(pointer=pointer):
                gameplay, menu = fixture(pointer)
                self.assertEqual(export_direct_keeper_flow(gameplay, menu), bytes((31, 219, 37, 229, 1, 113, 19, 0)))

    def test_eligibility_consumes_only_sign_bit_and_headers_are_opaque(self):
        for first, second in ((0, 127), (128, 255), (255, 0)):
            gameplay, menu = fixture()
            gameplay[0x87DB - 0x8000] = first
            gameplay[0x87DC - 0x8000] = second
            menu[0xD35C - 0xC000], menu[0xD35F - 0xC000] = 0, 255
            with self.subTest(first=first, second=second):
                self.assertEqual(export_direct_keeper_flow(gameplay, menu),
                                 bytes((0, 255, 37, 229, first >> 7, 113, 19, second >> 7)))

    def test_only_exact_sixteen_kibibyte_windows_are_admitted(self):
        gameplay, menu = fixture()
        for size in (0, 0x3FFF, 0x4001, 0x10000):
            for which in (0, 1):
                args = [gameplay, menu]
                args[which] = bytes(size)
                with self.subTest(size=size, which=which), self.assertRaises(ValueError):
                    export_direct_keeper_flow(*args)

    def test_outside_pointer_rejects_before_any_alias_or_wrap_read(self):
        for pointer in (0, 0x7FFF, 0xBFF5, 0xFFFF):
            gameplay, menu = fixture()
            gameplay[0x8D9B - 0x8000:0x8D9D - 0x8000] = pointer.to_bytes(2, "little")
            before = bytes(gameplay), bytes(menu)
            with self.subTest(pointer=pointer), self.assertRaises(ValueError):
                export_direct_keeper_flow(gameplay, menu)
            self.assertEqual((bytes(gameplay), bytes(menu)), before)

    def test_zero_range_rejects_atomically_but_zero_or_full_byte_offsets_are_valid(self):
        for index in (4, 5):
            gameplay, menu = fixture()
            gameplay[0xA123 - 0x8000 + 2 * index] = 0
            before = bytes(gameplay), bytes(menu)
            with self.subTest(index=index), self.assertRaises(ValueError):
                export_direct_keeper_flow(gameplay, menu)
            self.assertEqual((bytes(gameplay), bytes(menu)), before)
        gameplay, menu = fixture()
        gameplay[0xA123 - 0x8000 + 9] = 0
        gameplay[0xA123 - 0x8000 + 11] = 255
        self.assertEqual(export_direct_keeper_flow(gameplay, menu), bytes((31, 219, 37, 0, 1, 113, 255, 0)))

    def test_human_directions_use_their_own_menu_slice_without_normalization(self):
        _, menu = fixture()
        menu[0xD362 - 0xC000:0xD366 - 0xC000] = bytes((0, 255, 37, 219))
        menu[0xD366 - 0xC000:0xD36A - 0xC000] = bytes((53, 54, 55, 56))
        before = bytes(menu)
        self.assertEqual(read_direct_keeper_human_directions(menu), bytes((0, 255, 37, 219)))
        self.assertEqual(bytes(menu), before)

    def test_result_thresholds_use_three_gameplay_bytes_and_preserve_ties(self):
        for values in ((211, 91, 0), (255, 255, 0), (0, 0, 0)):
            gameplay, _ = fixture()
            gameplay[0x8974 - 0x8000:0x8979 - 0x8000] = bytes((19, *values, 23))
            before = bytes(gameplay)
            with self.subTest(values=values):
                self.assertEqual(read_direct_keeper_result_thresholds(gameplay), bytes(values))
            self.assertEqual(bytes(gameplay), before)

    def test_result_thresholds_reject_ascending_or_nonzero_tail_atomically(self):
        for values in ((13, 14, 0), (211, 91, 1)):
            gameplay, _ = fixture()
            gameplay[0x8975 - 0x8000:0x8978 - 0x8000] = bytes(values)
            before = bytes(gameplay)
            with self.subTest(values=values), self.assertRaises(ValueError):
                read_direct_keeper_result_thresholds(gameplay)
            self.assertEqual(bytes(gameplay), before)

    def test_new_extractors_require_exact_role_window_lengths(self):
        for size in (0, 0x3FFF, 0x4001, 0x10000):
            for extractor in (read_direct_keeper_human_directions, read_direct_keeper_result_thresholds):
                with self.subTest(size=size, extractor=extractor.__name__), self.assertRaises(ValueError):
                    extractor(bytes(size))

    def test_seven_new_bytes_append_after_the_unchanged_y_suffix(self):
        gameplay, menu = fixture()
        old = export_direct_keeper_flow(gameplay, menu)
        menu[0xD362 - 0xC000:0xD366 - 0xC000] = bytes((0, 255, 37, 219))
        gameplay[0x8975 - 0x8000:0x8978 - 0x8000] = bytes((211, 91, 0))
        self.assertEqual(export_direct_keeper_flow(gameplay, menu), old)
        extension = read_direct_keeper_human_directions(menu) + read_direct_keeper_result_thresholds(gameplay)
        self.assertEqual(extension, bytes((0, 255, 37, 219, 211, 91, 0)))
        self.assertEqual(old + extension, bytes((31, 219, 37, 229, 1, 113, 19, 0, 0, 255, 37, 219, 211, 91, 0)))


if __name__ == "__main__":
    unittest.main()
