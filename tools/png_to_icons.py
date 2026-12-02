#!/usr/bin/env python3
"""Turn AirBeige's icon PNGs into Mac OS icon resources, as Rez source.

Reads a 32x32 and a 16x16 RGBA PNG whose pixels are fully opaque or fully
transparent, in colours of the Mac OS 8-bit system palette, and writes the
'ICN#', 'ics#', 'icl8', 'ics8', 'icl4' and 'ics4' resources (ID 128):

- 8-bit: each colour's index in the system palette; a colour outside it is an
  error, so the icon is never approximated without notice.
- 4-bit: the nearest colour of the 16-colour system palette.
- 1-bit: black where the colour's luma is under half, white elsewhere; the
  mask is every opaque pixel.

The palettes are the system's own colour tables 8 and 4, as a Power Mac G4
running Mac OS 9.2.2 returned them from GetCTable (tests/vectors_g4_clut.txt).

Usage: png_to_icons.py <32x32.png> <16x16.png> <output.r>
"""
import pathlib
import struct
import sys
import zlib


def clut8():
    """The 8-bit system palette: the 6x6x6 cube from white, then ramps of red,
    green, blue and grey without the cube's levels, then black."""
    levels = [0xFF, 0xCC, 0x99, 0x66, 0x33, 0x00]
    ramp = [0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11]
    table = [(r, g, b) for r in levels for g in levels for b in levels][:-1]
    table += [(v, 0, 0) for v in ramp] + [(0, v, 0) for v in ramp] + [(0, 0, v) for v in ramp]
    table += [(v, v, v) for v in ramp] + [(0, 0, 0)]
    return table


# The 4-bit system palette as 16-bit RGB, in index order.
CLUT4 = [
    (0xFFFF, 0xFFFF, 0xFFFF), (0xFC00, 0xF37D, 0x052F), (0xFFFF, 0x648A, 0x028C), (0xDD6B, 0x08C2, 0x06A2),
    (0xF2D7, 0x0856, 0x84EC), (0x46E3, 0x0000, 0xA53E), (0x0000, 0x0000, 0xD400), (0x0241, 0xAB54, 0xEAFF),
    (0x1F21, 0xB793, 0x1431), (0x0000, 0x64AF, 0x11B0), (0x5600, 0x2C9D, 0x0524), (0x90D7, 0x7160, 0x3A34),
    (0xC000, 0xC000, 0xC000), (0x8000, 0x8000, 0x8000), (0x4000, 0x4000, 0x4000), (0x0000, 0x0000, 0x0000),
]


def read_png(path):
    """Decodes a non-interlaced 8-bit RGBA PNG into rows of (r, g, b, a)."""
    data = pathlib.Path(path).read_bytes()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        sys.exit(f'{path}: not a PNG')
    pos, idat, width, height = 8, b'', 0, 0
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b'IHDR':
            width, height, depth, colour, _, _, interlace = struct.unpack('>IIBBBBB', body)
            if (depth, colour, interlace) != (8, 6, 0):
                sys.exit(f'{path}: want 8-bit RGBA, not interlaced')
        elif kind == b'IDAT':
            idat += body
    raw, stride, rows, prev, p = zlib.decompress(idat), width * 4, [], bytearray(width * 4), 0
    for _ in range(height):
        kind, line = raw[p], bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for x in range(stride):
            a = line[x - 4] if x >= 4 else 0
            b = prev[x]
            c = prev[x - 4] if x >= 4 else 0
            if kind == 1:
                line[x] = (line[x] + a) & 255
            elif kind == 2:
                line[x] = (line[x] + b) & 255
            elif kind == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif kind == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x:x + 4]) for x in range(0, stride, 4)])
        prev = line
    return width, height, rows


def pixels(path, size):
    """The icon's pixels, checked: the right size, and no partial transparency."""
    width, height, rows = read_png(path)
    if (width, height) != (size, size):
        sys.exit(f'{path}: {width}x{height}, want {size}x{size}')
    for y, row in enumerate(rows):
        for x, (_, _, _, alpha) in enumerate(row):
            if alpha not in (0, 255):
                sys.exit(f'{path}: pixel {x},{y} is partly transparent ({alpha}); icons need 0 or 255')
    return rows


def index8(path, rows):
    table = {rgb: i for i, rgb in enumerate(clut8())}
    out = []
    for y, row in enumerate(rows):
        for x, (r, g, b, alpha) in enumerate(row):
            if not alpha:
                out.append(0)
            elif (r, g, b) in table:
                out.append(table[(r, g, b)])
            else:
                sys.exit(f'{path}: pixel {x},{y} is #{r:02X}{g:02X}{b:02X}, not in the 8-bit system palette')
    return out


def index4(rows):
    out = []
    for row in rows:
        for r, g, b, alpha in row:
            if not alpha:
                out.append(0)
                continue
            out.append(min(range(16), key=lambda i: (CLUT4[i][0] / 257 - r) ** 2
                           + (CLUT4[i][1] / 257 - g) ** 2 + (CLUT4[i][2] / 257 - b) ** 2))
    return out


def bits(values):
    """Packs 0/1 values into bytes, most significant bit first."""
    out = bytearray()
    for i in range(0, len(values), 8):
        byte = 0
        for v in values[i:i + 8]:
            byte = byte << 1 | v
        out.append(byte)
    return bytes(out)


def nibbles(values):
    return bytes(values[i] << 4 | values[i + 1] for i in range(0, len(values), 2))


def one_bit(rows):
    icon = [1 if alpha and 0.299 * r + 0.587 * g + 0.114 * b < 128 else 0 for row in rows for r, g, b, alpha in row]
    mask = [1 if alpha else 0 for row in rows for _, _, _, alpha in row]
    return bits(icon) + bits(mask)


def resources(png32, png16):
    big, small = pixels(png32, 32), pixels(png16, 16)
    return [
        ('ICN#', one_bit(big)), ('ics#', one_bit(small)),
        ('icl8', bytes(index8(png32, big))), ('ics8', bytes(index8(png16, small))),
        ('icl4', nibbles(index4(big))), ('ics4', nibbles(index4(small))),
    ]


def rez(res):
    lines = ['/* Generated by tools/png_to_icons.py from src/os9/icons; do not edit. */']
    for kind, data in res:
        lines.append(f"data '{kind}' (128) {{")
        for i in range(0, len(data), 32):
            lines.append(f'\t$"{data[i:i + 32].hex().upper()}"')
        lines.append('};')
    return '\n'.join(lines) + '\n'


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    pathlib.Path(sys.argv[3]).write_text(rez(resources(sys.argv[1], sys.argv[2])), encoding='ascii')


if __name__ == '__main__':
    main()
