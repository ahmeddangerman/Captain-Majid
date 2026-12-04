#!/usr/bin/env python3
"""Export a private192-byte original progression suffix; no tables are embedded.

Wire:64 little-endian threshold words,30 normalized remap source slots, then34
campaign bytes. Logical Bank0 thresholds/remaps map to physical PRGbank1 at CPU
A000..BFFF; the roster campaign lookup maps physical PRGbank2 at CPU A000.
This is not bank2's straight-line8000 alias. Loss destinations are not exported.
"""
import argparse
import hashlib
from pathlib import Path

from reference_identity import PAYLOAD_SHA256


def _slice(prg, bank, address, size):
    if not (0xa000 <= address and address + size <= 0xc000):
        raise ValueError("Expected an owning CPU A000..BFFF window")
    start = bank * 8192 + address - 0xa000
    return bytes(prg[start:start + size])


def export_classic_progression(prg):
    if len(prg) != 32 * 8192:
        raise ValueError("Expected32 PRG banks")
    # These instruction checks pin table widths, mapper roles and offset units.
    guards = (
        (1, 0xb032, "a280cacaa5e6dd90baa5e7fd91ba90f28a4a60"),
        (1, 0xb050, "a526c910f016c90cf00bc906d042a010a2bb4c70b0a01aa2bb4c70b0a024a2bb84e686e7"),
        (1, 0xb074, "a0ecb96803996a05c8d0f7a90085e9"),
        (1, 0xb083, "4aa8b1e6aaa4e9bd5606995404bd5706995504e6e9e6e9a5e9c914d0e360"),
        (2, 0xa8a8, "a626bd75aa852a"),
    )
    for bank, address, encoded in guards:
        pattern = bytes.fromhex(encoded)
        if _slice(prg, bank, address, len(pattern)) != pattern:
            raise ValueError(f"Owning progression instructions differ at PRGbank{bank}:${address:04X}")
    encoded_curve = _slice(prg, 1, 0xba90, 128)
    curve = [int.from_bytes(encoded_curve[i:i + 2], "little") for i in range(0, 128, 2)]
    if curve[0] != 0 or any(a > b for a, b in zip(curve, curve[1:])):
        raise ValueError("Level thresholds must begin at0 and be nondecreasing")
    offsets = b"".join(_slice(prg, 1, address, 10) for address in (0xbb10, 0xbb1a, 0xbb24))
    if any(value > 18 or value % 2 for value in offsets):
        raise ValueError("Remap source offsets must be even bytes0..18")
    campaigns = _slice(prg, 2, 0xaa75, 34)
    if any(value > 2 for value in campaigns):
        raise ValueError("Campaign metadata must be in0..2")
    result = encoded_curve + bytes(value // 2 for value in offsets) + campaigns
    if len(result) != 192:
        raise ValueError("Progression suffix width changed")
    return result


def write_private_output(path, payload, *, private_root=None):
    path = Path(path)
    private_root = (Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
                    if private_root is None else Path(private_root))
    if not path.resolve().is_relative_to(private_root.resolve()):
        raise ValueError("Derived progression data must stay in private Captain-Majid-analysis")
    if len(payload) != 192:
        raise ValueError("Expected exactly192 progression bytes")
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as output:
        output.write(payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        rom = args.rom.read_bytes()
        if (len(rom) != 393232 or rom[:4] != b"NES\x1a" or
                hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256):
            raise ValueError("ROM does not match the approved Japanese payload")
        payload = export_classic_progression(rom[16:262160])
        write_private_output(args.output, payload)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Progression export rejected: {error}\n")
    print(f"Exported192 private progression bytes, SHA256 {hashlib.sha256(payload).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
