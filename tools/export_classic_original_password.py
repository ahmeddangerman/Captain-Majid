#!/usr/bin/env python3
"""Export standalone private NES password content, without ROM code or pointers.

CMJPWD01 has a fixed403-byte payload after its eight-byte header. It contains
numeric codec operands and opaque glyph/menu keys; it is not the PC campaign
password format and does not provide a Unicode alphabet or live input timing.
"""
import argparse
import hashlib
from pathlib import Path
import struct

from reference_identity import PAYLOAD_SHA256


MAGIC = b"CMJPWD01"
PAYLOAD_SIZE = 403
CONTENT_SIZE = len(MAGIC) + PAYLOAD_SIZE

# Owning instruction guards. ?? denotes an exported immediate operand.
# All addresses use physical PRGbank1 in its CPU A000..BFFF window.
_GUARDS = (
    (0xB032, "a280cacaa5e6dd90baa5e7fd91ba90f28a4a60"),
    (0xB045, "0aaabd90baa8bd91baaa60"),
    (0xA01E, "ad48044aa5262a18ae4604e0??2a8d6006"),
    (0xA05E, "a5e71869012045b09838e5ea85ea8ae5eb85eb46eb66ea46eb66ea200c9e68aaa5e70a0a05ec9d5606"),
    (0xA08D, "a5e229f08d63064a4a4a4a0d610685eb2002a4a5ec8d6206a5ed290f0d61068d6106"),
    (0xA0B3, "a6ed2038a4a2ffe8dd55b2d0faa5edc90fb009e6eb8a1865eb293faabd6ebc85eca6edbd41b2186980a8a222a5ec20ca88"),
    (0xA276, "ae7306bd55b2293085ebae7506bd55b2290f05eb85eba200bd6406e00fb007e6eb38e5eb293fa8b955b22074a4e8e012d0e62002a4ad6206c5ecd009ad6106290fc5edf022"),
    (0xA36B, "ad60064a4a8526ad600629034a8d4804a9009002a9??8d4604ad61062aa9002a8d4d04"),
    (0xA402, "ad610629f0186d630685eca900690085eda200bd56061865ec85eca5ed690085ede8e00bd0eda5ec1869??85eca5ed69??290f85ed60"),
    (0xA438, "bc8aad8a2903f02ec901f01ac902f006"),
    (0xA474, "293f85ecbc8aad8a2903f049c901f028c9"),
    (0xA13B, "a96e85e6a9bc85e7a9c485e8a92185e9a90085eca90585eba90d85ed"),
    (0xA153, "a90d85eda4ecb1e6a4e8a6e920ca88e6e8e6e8e6ecc6edd0eba5e818692685e8a5e9690085e9c6ebd0d6"),
    (0xA203, "aabde8b129c00a2a2aa8b929b2a8bde8b120d8a4"),
    (0xA231, "a6ecbd55b2c9??f0328aa4ed996406bd6ebca6edbc41b2a22120ca88a9128d0107a6ede8e0129002a20086ed"),
    (0xA3D6, "a6edbd2db229804a386a4a8d58051869088d5c05"),
    (0xA1E0, "a51c290faabdedb2300d1865ecc941901038e9414c01a21865ecc941900318694185ec"),
)


def _read(prg, address, size):
    if not (0xA000 <= address and address + size <= 0xC000):
        raise ValueError("Password content leaves the owning A000..BFFF window")
    start = 8192 + address - 0xA000
    return bytes(prg[start:start + size])


def export_classic_original_password(prg):
    """Return an immutable standalone content file, never executable ROM bytes."""
    if not isinstance(prg, (bytes, bytearray, memoryview)) or len(prg) != 32 * 8192:
        raise ValueError("Expected 32 PRG banks")
    for address, pattern in _GUARDS:
        actual = _read(prg, address, len(pattern) // 2)
        if any(token != "??" and value != int(token, 16)
               for value, token in zip(actual, (pattern[i:i + 2]
                                                for i in range(0, len(pattern), 2)))):
            raise ValueError(f"Owning password instructions differ at PRGbank1:${address:04X}")

    marker = _read(prg, 0xA237, 1)
    if _read(prg, 0xB295, 1) != marker:
        raise ValueError("Password confirmation cell differs from its owning comparison")
    result = MAGIC + _read(prg, 0xBA90, 128)
    # BB10/11 are an actual adjacent read by encoder B045(A64), not a65th
    # monotonic level threshold. Keep that separate word explicit.
    result += _read(prg, 0xBB10, 2)
    result += _read(prg, 0xB255, 64) + _read(prg, 0xAD8A, 18)
    result += _read(prg, 0xA42C, 1) + _read(prg, 0xA432, 1)
    result += _read(prg, 0xA02A, 1) + _read(prg, 0xA380, 1) + marker
    for address, size in ((0xBC6E, 65), (0xB1E8, 65), (0xB229, 4),
                          (0xB22D, 18), (0xB241, 18), (0xB2ED, 16)):
        result += _read(prg, address, size)
    validate_classic_original_password_content(result)
    return result


def validate_classic_original_password_content(data):
    """Validate the bounded numeric domain; glyph/menu bytes stay opaque."""
    if (not isinstance(data, (bytes, bytearray, memoryview)) or
            len(data) != CONTENT_SIZE or bytes(data[:len(MAGIC)]) != MAGIC):
        raise ValueError("Expected exact CMJPWD01 password content")
    offset = len(MAGIC)
    curve = struct.unpack_from("<64H", data, offset)
    if curve[0] != 0 or any(left > right for left, right in zip(curve, curve[1:])):
        raise ValueError("Password level thresholds must start at zero and not decrease")
    offset += 128 + 2  # Explicit encoder cap word accepts every u16 value.
    if sorted(data[offset:offset + 64]) != list(range(64)):
        raise ValueError("Password permutation must contain each six-bit value once")
    offset += 64
    if bytes(data[offset:offset + 18]) != bytes((6 * i) // 8 for i in range(18)):
        raise ValueError("Password packing offsets must describe contiguous six-bit values")
    offset += 18 + 2 + 2  # Checksum bias u16 and both mode operands are data.
    if data[offset] < 64:
        raise ValueError("Password confirmation marker collides with the alphabet")
    offset += 1 + 65 + 65 + 4 + 18 + 18
    for value in data[offset:offset + 16]:
        signed = value - 256 if value & 128 else value
        if not -65 <= signed <= 65:
            raise ValueError("Password movement leaves the bounded 65-cell cursor domain")
    if offset + 16 != CONTENT_SIZE:
        raise ValueError("Password content layout changed")


def write_private_output(path, data):
    path = Path(path)
    checkout = Path(__file__).resolve().parents[1]
    private_root = checkout.parent / "Captain-Majid-analysis"
    target = path.resolve()
    if target.is_relative_to(checkout) or not target.is_relative_to(private_root.resolve()):
        raise ValueError("Password content must stay in sibling private Captain-Majid-analysis")
    validate_classic_original_password_content(data)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as output:
        output.write(data)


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
        result = export_classic_original_password(rom[16:262160])
        write_private_output(args.output, result)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Original password export rejected: {error}\n")
    print(f"Exported {len(result)} private password-content bytes, SHA256 {hashlib.sha256(result).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
