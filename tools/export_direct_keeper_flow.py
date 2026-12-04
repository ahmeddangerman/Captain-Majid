"""Extract an eight-byte direct-keeper suffix from explicit mapped windows.

Inputs are exactly16KiB gameplay8000..BFFF and menuC000..FFFF byte windows,
not PRG files or CPU-indexed64KiB memory. No filesystem or ROM loading occurs.
The owning comparison thresholds already exist in the older pack prefix.
"""


def export_direct_keeper_flow(gameplay, menu):
    """Return two header bytes followed by range/offset/eligible for rows4/5."""
    if not isinstance(gameplay, (bytes, bytearray)) or not isinstance(menu, (bytes, bytearray)):
        raise ValueError("Expected explicit gameplay and menu byte windows")
    if len(gameplay) != 0x4000 or len(menu) != 0x4000:
        raise ValueError("Expected exactly16KiB for each mapped role window")
    pointer_at = 0x8D9B - 0x8000
    pointer = gameplay[pointer_at] | (gameplay[pointer_at + 1] << 8)
    if not 0x8000 <= pointer <= 0xBFF4:
        raise ValueError("Direct-keeper comparison pointer leaves its mapped gameplay window")
    result = bytearray((menu[0xD35C - 0xC000], menu[0xD35F - 0xC000]))
    for index in (4, 5):
        pair_at = pointer - 0x8000 + 2 * index
        variation_range = gameplay[pair_at]
        if not variation_range:
            raise ValueError("Direct-keeper variation range must be nonzero")
        result.extend((variation_range, gameplay[pair_at + 1],
                       int(bool(gameplay[0x87D7 - 0x8000 + index] & 0x80))))
    return bytes(result)


def read_direct_keeper_human_directions(menu_window):
    """Return the four opaque human-GK directions from menuD362..D365."""
    if not isinstance(menu_window, (bytes, bytearray)) or len(menu_window) != 0x4000:
        raise ValueError("Expected exactly16KiB for the mapped menu byte window")
    return bytes(menu_window[0xD362 - 0xC000:0xD366 - 0xC000])


def read_direct_keeper_result_thresholds(gameplay_window):
    """Return three nonincreasing result cuts ending in zero at8975..8977."""
    if not isinstance(gameplay_window, (bytes, bytearray)) or len(gameplay_window) != 0x4000:
        raise ValueError("Expected exactly16KiB for the mapped gameplay byte window")
    cuts = bytes(gameplay_window[0x8975 - 0x8000:0x8978 - 0x8000])
    if cuts[0] < cuts[1] or cuts[1] < cuts[2] or cuts[2] != 0:
        raise ValueError("Direct-keeper result thresholds must be nonincreasing and end in zero")
    return cuts


def read_direct_keeper_shot_script(scene_window):
    """Return script12's opaque7x5 table from mapped8308..832A."""
    if not isinstance(scene_window, (bytes, bytearray)) or len(scene_window) != 0x4000:
        raise ValueError("Expected exactly16KiB for the mapped scene byte window")
    return bytes(scene_window[0x8308 - 0x8000:0x832B - 0x8000])
