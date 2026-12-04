#!/usr/bin/env python3
"""Export a private sparse fixture catalog, independently of selected-team packs.

Wire:46 home/reset seed bytes, an entry-count byte, then ascending entries
containing stage, record length and the complete team record. V already owns the
34 campaign bytes. This payload supplies neither levels nor stamina defaults.
The consumer must reject a missing stage and select its field/GK/AI views as one
operation. No original table values or PRG pointers enter the public source.
"""
import argparse
import hashlib
from pathlib import Path

from reference_identity import PAYLOAD_SHA256


_GUARDS = (
    (2, 0xA855, "a5e4c526b04da526f01dc906f021c90cf015c910f0214ca8a8"),
    (2, 0xA86E, "a526c9069008c90c900cc910b010a20020b7a84ca3a8a20c20b7a84ca3a8a21820b7a8a000bd47aa990804e898186904a8c92890f0bd47aa852ca626bd75aa852aa526186903852b60"),
    (2, 0xA8B7, "a90b85eda000bd47aa990003e89818690ca8c98490f060"),
    (28, 0x8B22, "a90b48200cc5a000a9009134c8913468186901c916d0eb"),
    (28, 0x8B39, "ad2b0038e9030aaabdb2ba8538bdb3ba8539a000b138290f8d2e00b1384a4a4a4a8d2f00"),
    (28, 0x8B5D, "a009843aa43ab138c90ff01518690a200cc5a43ac8b138c8843aa00091344c618b"),
)


def _seeds_valid(seeds):
    formation_offsets = (11, 23, 45)
    if len(seeds) != 46 or any(seeds[i] > 3 for i in formation_offsets):
        raise ValueError("Invalid home formation seed")
    if any(not 1 <= value < 35 for i, value in enumerate(seeds) if i not in formation_offsets):
        raise ValueError("Invalid home or reserve raw-type seed")


def _record_valid(record):
    if not 10 <= len(record) <= 32 or len(record) % 2:
        raise ValueError("Invalid bounded team-record length")
    if record[0] & 15 > 3 or record[0] >> 4 > 2:
        raise ValueError("Invalid original team formation/defense")
    if record[-1] != 15 or any(not 1 <= value <= 11 for value in record[9:-1:2]):
        raise ValueError("Invalid named-player slot or team terminator")
    # This provider admits the observed rival-type namespace. Mechanical byte
    # stores outside it are not evidence of a usable named-player profile.
    if any(not 35 <= value < 118 for value in record[10:-1:2]):
        raise ValueError("Named-player type leaves the observed35..117 namespace")


def _payload_valid(payload):
    if len(payload) < 47:
        raise ValueError("Truncated fixture-catalog payload")
    _seeds_valid(payload[:46])
    count, offset, last_stage = payload[46], 47, -1
    if not 1 <= count <= 34:
        raise ValueError("Fixture catalog must contain1..34 explicit entries")
    for _ in range(count):
        if offset + 2 > len(payload):
            raise ValueError("Truncated fixture-catalog entry")
        stage, length = payload[offset:offset + 2]
        offset += 2
        if not last_stage < stage < 34 or offset + length > len(payload):
            raise ValueError("Unordered/duplicate stage or truncated team record")
        _record_valid(payload[offset:offset + length])
        offset += length
        last_stage = stage
    if offset != len(payload):
        raise ValueError("Trailing fixture-catalog bytes")


def export_classic_fixture_catalog(prg, stages=(0, 1)):
    if len(prg) != 32 * 8192:
        raise ValueError("Expected32 PRG banks")
    try:
        stages = tuple(stages)
    except TypeError as error:
        raise ValueError("Expected explicit fixture stages") from error
    if (not stages or any(type(stage) is not int or not 0 <= stage < 34 for stage in stages)
            or tuple(sorted(set(stages))) != stages):
        raise ValueError("Fixture stages must be distinct ascending integers0..33")
    for bank, address, encoded in _GUARDS:
        start, expected = bank * 8192 + (address & 8191), bytes.fromhex(encoded)
        if bytes(prg[start:start + len(expected)]) != expected:
            raise ValueError(f"Owning fixture instruction differs at PRGbank{bank}:${address:04X}")

    def stats(address, size=1):
        if not 0x8000 <= address or address + size > 0xC000:
            raise ValueError("Team record leaves the owning bank28/29 window")
        return bytes(prg[(28 if cpu < 0xA000 else 29) * 8192 + (cpu & 8191)]
                     for cpu in range(address, address + size))

    seeds = bytes(prg[2 * 8192 + 0xA47:2 * 8192 + 0xA75])
    _seeds_valid(seeds)
    payload = bytearray(seeds + bytes((len(stages),)))
    for stage in stages:
        pointer = int.from_bytes(stats(0xBAB2 + 2 * stage, 2), "little")
        record = bytearray(stats(pointer, 9))
        for _ in range(12):
            slot = stats(pointer + len(record))[0]
            record.append(slot)
            if slot == 15:
                break
            record.extend(stats(pointer + len(record)))
        else:
            raise ValueError("Team record has no bounded terminator")
        _record_valid(record)
        payload.extend((stage, len(record)))
        payload.extend(record)
    result = bytes(payload)
    _payload_valid(result)
    return result


def export_classic_result_routes(prg):
    """Return independent loss34 + win-event34 data, without altering catalog/V.

    Event bytes are opaque original presentation selectors. A nonzero event
    leads to the owning post-event comparison at823D; stages32/33 then enter
    phase5 without incrementing stage26. Award helpers still consume the OLD
    stage before that presentation. This data is not a complete story engine.
    """
    if len(prg) != 32 * 8192:
        raise ValueError("Expected32 PRG banks")
    guards = (
        (0x81F9, "a626bd98838526"),
        (0x822F, "ae2600bd4284f00c"),
        (0x823D, "a526c920b020"),
        (0x8263, "a90585274c7bc5"),
        (0x81E6, "a20120b9c42015a0"),
        (0x8206, "a20120b9c42012a0"),
    )
    for address, encoded in guards:
        start, expected = address & 8191, bytes.fromhex(encoded)
        if bytes(prg[start:start + len(expected)]) != expected:
            raise ValueError(f"Owning result instruction differs at PRGbank0:${address:04X}")
    losses, events = bytes(prg[0x398:0x3BA]), bytes(prg[0x442:0x464])
    if any(stage >= 34 for stage in losses):
        raise ValueError("Loss destination leaves the34-stage catalog")
    return losses + events


def export_classic_corner_ai_pools(prg):
    """Return128 raw corner-action bytes followed by384 recipient bytes.

    Selector9 reads TEAM+7 independently of player-profile row bounds. Its
    action pool uses only the first four bytes of each48-byte B12E row;
    TEAM+8 selects an eight-byte B72E recipient row. Rows not selected by a
    fixture can contain other action namespaces, so validate consumed rows
    in the selected fixture view rather than rejecting this raw pool.
    """
    if len(prg) != 32 * 8192:
        raise ValueError("Expected32 PRG banks")
    guards = (
        (26, 0x9306, "adfb05f008a909204bc54c1893"),
        (28, 0x852E, "a006b13829010a6d1e068d1e06b1384a4a4a4a18690a8d4104"),
        (28, 0x8547, "a900853ca007b13820eb8a18a53c692e853c8a69b1853da9008d3c04853e200b8b8d3b04"),
        (28, 0x8583, "a008b138205e894a4ac90fd00620208a4c998518690a"),
        (28, 0x895E, "a200863d0a263d0a263d0a263d692e853ca53d69b7853dade2002907a8b13c60"),
        (28, 0x8AEB, "a000843d0a263d0a263d0a263d0a263d853ca63d0a263d653c853c8a653daa60"),
        (28, 0x8B0B, "ade20029074a0818653ea8b13c28b0044a4a4a4a290f60"),
    )
    for bank, address, encoded in guards:
        start, expected = bank * 8192 + (address & 8191), bytes.fromhex(encoded)
        if bytes(prg[start:start + len(expected)]) != expected:
            raise ValueError(f"Owning corner instruction differs at PRGbank{bank}:${address:04X}")
    actions = b"".join(bytes(prg[29 * 8192 + 0x112E + row * 48:
                                 29 * 8192 + 0x1132 + row * 48])
                       for row in range(32))
    recipients = bytes(prg[29 * 8192 + 0x172E:29 * 8192 + 0x18AE])
    return actions + recipients


def write_private_output(path, payload, *, private_root=None):
    path = Path(path)
    private_root = (Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
                    if private_root is None else Path(private_root))
    if not path.resolve().is_relative_to(private_root.resolve()):
        raise ValueError("Derived fixture data must stay in private Captain-Majid-analysis")
    _payload_valid(payload)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as output:
        output.write(payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--stages", default="0,1", help="Explicit ascending stages, e.g.0,1 or all")
    args = parser.parse_args()
    try:
        rom = args.rom.read_bytes()
        if (len(rom) != 393232 or rom[:4] != b"NES\x1a" or
                hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256):
            raise ValueError("ROM does not match the approved Japanese payload")
        stages = range(34) if args.stages == "all" else tuple(int(value) for value in args.stages.split(","))
        payload = export_classic_fixture_catalog(rom[16:262160], stages)
        write_private_output(args.output, payload)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Fixture-catalog export rejected: {error}\n")
    print(f"Exported{len(payload)} private fixture bytes, SHA256 {hashlib.sha256(payload).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
