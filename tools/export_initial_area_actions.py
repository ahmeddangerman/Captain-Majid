#!/usr/bin/env python3
"""Export a private 12-byte initial-area action suffix, without embedded tables.

Wire: six attack-group bytes at PRGbank26:$83D7, then six empty-prefix elapsed
bytes at $9109. These CPU addresses use bank26's $8000..$9FFF window, independently
of the own-area $8A63 table. This tool does not modify or wrap existing packs.
"""
import argparse
import hashlib
from pathlib import Path

from reference_identity import PAYLOAD_SHA256


_GUARDS = (
    (0x834C, "ae3b04bdd7830a0a853b"),
    (0x8356, "ae3d04a902ac4204f007c00bf003bddd83"),
    (0x8367, "18653baa0a853ba901bce18320e98e"),
    (0x90DD, "ae3b04bd09914c03c6"),
)


def _read(prg, address, size):
    start = 26 * 8192 + address - 0x8000
    return bytes(prg[start:start + size])


def export_initial_area_actions(prg):
    """Read the owning tables; leave raw-byte validation to their consumer."""
    if len(prg) != 32 * 8192:
        raise ValueError("Expected 32 PRG banks")
    for address, encoded in _GUARDS:
        expected = bytes.fromhex(encoded)
        if _read(prg, address, len(expected)) != expected:
            raise ValueError(f"Owning initial-area instructions differ at PRGbank26:${address:04X}")
    return _read(prg, 0x83D7, 6) + _read(prg, 0x9109, 6)


def write_private_output(path, payload):
    """Write only into sibling private analysis storage, without overwriting."""
    path = Path(path)
    checkout = Path(__file__).resolve().parents[1]
    private_root = checkout.parent / "Captain-Majid-analysis"
    target = path.resolve()
    if target.is_relative_to(checkout) or not target.is_relative_to(private_root.resolve()):
        raise ValueError("Initial-area data must stay in sibling private Captain-Majid-analysis")
    if not isinstance(payload, (bytes, bytearray, memoryview)):
        raise ValueError("Expected exactly 12 initial-area action bytes")
    payload = bytes(payload)
    if len(payload) != 12:
        raise ValueError("Expected exactly 12 initial-area action bytes")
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
        result = export_initial_area_actions(rom[16:262160])
        write_private_output(args.output, result)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Initial-area action export rejected: {error}\n")
    print(f"Exported 12 private initial-area action bytes, SHA256 {hashlib.sha256(result).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
