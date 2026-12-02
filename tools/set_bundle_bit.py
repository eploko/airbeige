#!/usr/bin/env python3
"""Set the Finder's "has bundle" flag in a MacBinary file, in place.

The Finder reads an application's icon and BNDL resources only when this flag
is set, and Retro68 writes the Finder flags as zero. The flag is bit 13 of the
Finder flags, whose high byte sits at offset 73 of the MacBinary header; the
header's CRC (offset 124) is then recomputed. The existing CRC is checked
first, so a mismatch in the CRC method stops the build instead of producing a
header Mac OS rejects.

Usage: set_bundle_bit.py <file.bin>
"""
import pathlib
import sys

HAS_BUNDLE_HIGH_BYTE = 0x20  # kHasBundle = 0x2000


def crc16(data):
    """CRC-16/XMODEM (polynomial 0x1021, initial 0), as MacBinary II uses."""
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    path = pathlib.Path(sys.argv[1])
    data = bytearray(path.read_bytes())
    if len(data) < 128 or data[0] != 0 or not 1 <= data[1] <= 63:
        sys.exit(f'{path}: not a MacBinary file')
    stored = data[124] << 8 | data[125]
    if crc16(data[:124]) != stored:
        sys.exit(f'{path}: header CRC {stored:04X} does not match {crc16(data[:124]):04X}; not touching it')
    data[73] |= HAS_BUNDLE_HIGH_BYTE
    crc = crc16(data[:124])
    data[124], data[125] = crc >> 8, crc & 0xFF
    path.write_bytes(bytes(data))


if __name__ == '__main__':
    main()
