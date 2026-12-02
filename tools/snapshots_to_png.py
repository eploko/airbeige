#!/usr/bin/env python3
"""Turn the window snapshots a G4 test wrote (tests/g4/snapshot.c) into PNG files.

Usage: snapshots_to_png.py <out file> <directory>
"""
import pathlib
import struct
import sys
import zlib


def write_png(path, width, rows):
    raw = b''.join(b'\0' + bytes(row) for row in rows)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, len(rows), 8, 2, 0, 0, 0))
                     + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    lines = pathlib.Path(sys.argv[1]).read_text(errors='replace').splitlines()
    outdir = pathlib.Path(sys.argv[2])
    outdir.mkdir(parents=True, exist_ok=True)
    i = 0
    while i < len(lines):
        parts = lines[i].split()
        if len(parts) == 4 and parts[0] == 'SNAP':
            name, width, height = parts[1], int(parts[2]), int(parts[3])
            rows = []
            for line in lines[i + 1:i + 1 + height]:
                row = bytearray()
                for token in line.split():
                    count, colour = token.split('*')
                    row += bytes.fromhex(colour) * int(count)
                if len(row) != width * 3:
                    sys.exit(f'{name}: a row of {len(row) // 3} pixels, want {width}')
                rows.append(row)
            write_png(outdir / f'{name}.png', width, rows)
            print(outdir / f'{name}.png', f'{width}x{height}')
            i += 1 + height
        else:
            i += 1


if __name__ == '__main__':
    main()
