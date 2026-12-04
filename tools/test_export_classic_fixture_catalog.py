"""Synthetic fixture-catalog contracts; no original table values are included."""
from pathlib import Path
import tempfile
import unittest

from export_classic_fixture_catalog import (export_classic_fixture_catalog,
    export_classic_result_routes, export_classic_corner_ai_pools,
    write_private_output)


GUARDS = (
    (2, 0xA855, "a5e4c526b04da526f01dc906f021c90cf015c910f0214ca8a8"),
    (2, 0xA86E, "a526c9069008c90c900cc910b010a20020b7a84ca3a8a20c20b7a84ca3a8a21820b7a8a000bd47aa990804e898186904a8c92890f0bd47aa852ca626bd75aa852aa526186903852b60"),
    (2, 0xA8B7, "a90b85eda000bd47aa990003e89818690ca8c98490f060"),
    (28, 0x8B22, "a90b48200cc5a000a9009134c8913468186901c916d0eb"),
    (28, 0x8B39, "ad2b0038e9030aaabdb2ba8538bdb3ba8539a000b138290f8d2e00b1384a4a4a4a8d2f00"),
    (28, 0x8B5D, "a009843aa43ab138c90ff01518690a200cc5a43ac8b138c8843aa00091344c618b"),
)

ROUTE_GUARDS = (
    (0x81F9, "a626bd98838526"),
    (0x822F, "ae2600bd4284f00c"),
    (0x823D, "a526c920b020"),
    (0x8263, "a90585274c7bc5"),
    (0x81E6, "a20120b9c42015a0"),
    (0x8206, "a20120b9c42012a0"),
)


CORNER_POOL_GUARDS = (
    (26, 0x9306, "adfb05f008a909204bc54c1893"),
    (28, 0x852E, "a006b13829010a6d1e068d1e06b1384a4a4a4a18690a8d4104"),
    (28, 0x8547, "a900853ca007b13820eb8a18a53c692e853c8a69b1853da9008d3c04853e200b8b8d3b04"),
    (28, 0x8583, "a008b138205e894a4ac90fd00620208a4c998518690a"),
    (28, 0x895E, "a200863d0a263d0a263d0a263d692e853ca53d69b7853dade2002907a8b13c60"),
    (28, 0x8AEB, "a000843d0a263d0a263d0a263d0a263d853ca63d0a263d653c853c8a653daa60"),
    (28, 0x8B0B, "ade20029074a0818653ea8b13c28b0044a4a4a4a290f60"),
)


def corner_pool_fixture():
    prg = bytearray([0xE7] * (32 * 8192))
    for bank, address, encoded in CORNER_POOL_GUARDS:
        start, value = bank * 8192 + (address & 8191), bytes.fromhex(encoded)
        prg[start:start + len(value)] = value
    actions = bytearray()
    for row in range(32):
        values = bytes((row * 7 + column * 71) & 255 for column in range(4))
        start = 29 * 8192 + 0x112E + 48 * row
        prg[start:start + 4] = values
        actions.extend(values)
    recipients = bytes((index * 13) & 255 for index in range(48 * 8))
    start = 29 * 8192 + 0x172E
    prg[start:start + len(recipients)] = recipients
    return prg, bytes(actions), recipients


def route_fixture():
    prg = bytearray(32 * 8192)
    for address, encoded in ROUTE_GUARDS:
        value = bytes.fromhex(encoded)
        prg[address & 8191:(address & 8191) + len(value)] = value
    losses = bytes((i // 3) * 3 for i in range(34))
    events = bytes((i * 7) % 256 for i in range(34))
    prg[0x398:0x3BA] = losses
    prg[0x442:0x464] = events
    return prg, losses, events


def fixture():
    prg = bytearray(32 * 8192)
    def put(bank, address, data):
        at = bank * 8192 + (address & 8191)
        prg[at:at + len(data)] = data
    for bank, address, encoded in GUARDS:
        put(bank, address, bytes.fromhex(encoded))
    seeds = bytes([*range(1, 12), 2, *range(12, 23), 3,
                   *range(23, 34), *range(1, 11), 1])
    assert len(seeds) == 46
    put(2, 0xAA47, seeds)
    records = []
    for stage in range(34):
        pointer = 0xBC00 + stage * 24
        put(29, 0xBAB2 + stage * 2, pointer.to_bytes(2, "little"))
        record = bytes([0x12, 91, 101, 111, 121, 131, 141, 151, 161])
        record += bytes((2, 57, 8, 62, 15)) if stage == 1 else bytes((15,))
        put(29, pointer, record)
        records.append(record)
    return prg, seeds, records


class FixtureCatalogExporterTests(unittest.TestCase):
    def test_sparse_wire_has_seeds_count_then_stage_length_and_full_record(self):
        prg, seeds, records = fixture()
        expected = seeds + bytes((2, 0, len(records[0]))) + records[0]
        expected += bytes((1, len(records[1]))) + records[1]
        self.assertEqual(export_classic_fixture_catalog(prg), expected)
        self.assertEqual(len(expected), 75)

    def test_all_34_entries_are_explicit_and_keep_their_records(self):
        prg, seeds, records = fixture()
        expected = seeds + bytes((34,))
        for stage, record in enumerate(records):
            expected += bytes((stage, len(record))) + record
        self.assertEqual(export_classic_fixture_catalog(prg, range(34)), expected)

    def test_stage_selection_rejects_missing_duplicate_unsorted_and_outside_domain(self):
        for stages in ((), (0, 0), (1, 0), (-1,), (34,), (True,)):
            with self.subTest(stages=stages), self.assertRaises(ValueError):
                export_classic_fixture_catalog(fixture()[0], stages)

    def test_each_owning_instruction_guard_is_required(self):
        for bank, address, _ in GUARDS:
            prg, *_ = fixture()
            prg[bank * 8192 + (address & 8191)] ^= 1
            with self.subTest(bank=bank, address=address), self.assertRaises(ValueError):
                export_classic_fixture_catalog(prg)

    def test_wrong_prg_length_and_invalid_seed_fields_reject(self):
        with self.assertRaises(ValueError):
            export_classic_fixture_catalog(bytes(8192))
        for offset, value in ((0, 0), (1, 35), (11, 4), (23, 255), (35, 0), (45, 4)):
            prg, *_ = fixture()
            prg[2 * 8192 + 0xA47 + offset] = value
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                export_classic_fixture_catalog(prg)

    def test_pointer_bounds_and_bounded_terminator_are_required(self):
        for pointer in (0x7FFF, 0xBFF8):
            prg, *_ = fixture()
            at = 29 * 8192 + 0x1AB2
            prg[at:at + 2] = pointer.to_bytes(2, "little")
            with self.subTest(pointer=pointer), self.assertRaises(ValueError):
                export_classic_fixture_catalog(prg)
        prg, *_ = fixture()
        at = 29 * 8192 + 0x1C00 + 9
        prg[at:at + 24] = bytes([1, 50] * 12)
        with self.assertRaises(ValueError):
            export_classic_fixture_catalog(prg)

    def test_shape_and_named_slot_bounds_are_checked(self):
        for offset, value in ((0, 4), (0, 0x30), (9, 0), (9, 12)):
            prg, *_ = fixture()
            prg[29 * 8192 + 0x1C18 + offset] = value
            with self.subTest(offset=offset, value=value), self.assertRaises(ValueError):
                export_classic_fixture_catalog(prg)

    def test_override_order_and_raw_bytes_are_preserved_without_deduplication(self):
        prg, _, records = fixture()
        at = 29 * 8192 + 0x1C18 + 9
        prg[at:at + 5] = bytes((3, 57, 3, 62, 15))
        exported = export_classic_fixture_catalog(prg, (1,))
        self.assertEqual(exported[-5:], bytes((3, 57, 3, 62, 15)))
        self.assertEqual(exported[46:49], bytes((1, 1, len(records[1]))))

    def test_named_types_outside_the_observed_provider_namespace_reject(self):
        for value in (0, 34, 118, 255):
            prg, *_ = fixture()
            prg[29 * 8192 + 0x1C18 + 10] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                export_classic_fixture_catalog(prg)

    def test_output_is_private_exclusive_and_does_not_accept_malformed_payload(self):
        payload = fixture()[1] + bytes((1, 0, 10)) + fixture()[2][0]
        # TEMP can be an allowed private path under the full-suite wrapper.
        with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]) as directory:
            denied_path = Path(directory) / "catalog.bin"
            with self.assertRaises(ValueError):
                write_private_output(denied_path, payload)
            self.assertFalse(denied_path.exists())
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "catalog.bin"
            with self.assertRaises(ValueError):
                write_private_output(path, b"bad", private_root=directory)
            write_private_output(path, payload, private_root=directory)
            self.assertTrue(path.is_file())
            self.assertEqual(path.read_bytes(), payload)
            with self.assertRaises(FileExistsError):
                write_private_output(path, payload, private_root=directory)


class ResultRouteExporterTests(unittest.TestCase):
    def test_wire_is_exactly34_loss_destinations_then34_opaque_event_selectors(self):
        prg, losses, events = route_fixture()
        self.assertEqual(export_classic_result_routes(prg), losses + events)
        self.assertEqual(len(losses + events), 68)

    def test_all_owning_route_and_award_namespace_guards_are_required(self):
        for address, _ in ROUTE_GUARDS:
            prg, *_ = route_fixture()
            prg[address & 8191] ^= 1
            with self.subTest(address=address), self.assertRaises(ValueError):
                export_classic_result_routes(prg)

    def test_invalid_loss_destination_and_short_prg_reject(self):
        for value in (34, 255):
            prg, *_ = route_fixture()
            prg[0x398] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                export_classic_result_routes(prg)
        with self.assertRaises(ValueError):
            export_classic_result_routes(bytes(8192))

    def test_route_export_does_not_require_or_embed_home_seed_or_selected_team(self):
        prg, losses, events = route_fixture()
        prg[2 * 8192 + 0xA47:2 * 8192 + 0xA75] = bytes([255] * 46)
        self.assertEqual(export_classic_result_routes(prg), losses + events)


class CornerAiPoolExporterTests(unittest.TestCase):
    def test_wire_has32_first_four_action_bytes_then48_complete_recipient_rows(self):
        prg, actions, recipients = corner_pool_fixture()
        before = bytes(prg)
        self.assertEqual(export_classic_corner_ai_pools(prg), actions + recipients)
        self.assertEqual(len(actions + recipients), 512)
        self.assertEqual(bytes(prg), before)

    def test_action_stride_gaps_are_omitted_and_unselected_raw_rows_are_preserved(self):
        prg, actions, recipients = corner_pool_fixture()
        for row in range(32):
            start = 29 * 8192 + 0x112E + 48 * row
            prg[start + 4:start + 48] = bytes([row] * 44)
        self.assertEqual(export_classic_corner_ai_pools(prg), actions + recipients)
        prg[29 * 8192 + 0x112E:29 * 8192 + 0x1132] = bytes([255] * 4)
        prg[29 * 8192 + 0x172E:29 * 8192 + 0x1736] = bytes(8)
        expected = bytes([255] * 4) + actions[4:] + bytes(8) + recipients[8:]
        self.assertEqual(export_classic_corner_ai_pools(prg), expected)

    def test_every_owning_corner_guard_is_required(self):
        for bank, address, _ in CORNER_POOL_GUARDS:
            prg, *_ = corner_pool_fixture()
            prg[bank * 8192 + (address & 8191)] ^= 1
            with self.subTest(bank=bank, address=address), self.assertRaises(ValueError):
                export_classic_corner_ai_pools(prg)

    def test_wrong_prg_length_rejects(self):
        for size in (0, 8192, 32 * 8192 - 1, 32 * 8192 + 1):
            with self.subTest(size=size), self.assertRaises(ValueError):
                export_classic_corner_ai_pools(bytes(size))


if __name__ == "__main__":
    unittest.main()
