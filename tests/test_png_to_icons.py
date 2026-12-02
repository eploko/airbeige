#!/usr/bin/env python3
"""Checks tools/png_to_icons.py, which turns the icon PNGs into Mac OS icon resources.

Why each check matters:
- 'icl8' stores palette indices. If the tool's palette differs from the one
  Mac OS uses, the Finder shows wrong colours with no error anywhere, so both
  palettes are compared with what a G4 itself returned (vectors_g4_clut.txt).
- The real icons must come back pixel for pixel through the G4's palette, and
  the masks must match their transparency, or the Finder draws a different icon.
- A colour outside the palette, or a partly transparent pixel, must stop the
  build: the alternative is a silently approximated icon.
"""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True  # a cached build of the tool could hide an edit made within the same second
sys.path.insert(0, str(ROOT / 'tools'))
import png_to_icons as tool  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    print(('PASS ' if ok else 'FAIL ') + what)
    failures += not ok


def g4_tables():
    tables = {4: [], 8: []}
    for line in (ROOT / 'tests' / 'vectors_g4_clut.txt').read_text().splitlines():
        parts = line.split()
        if len(parts) == 5 and parts[0] in ('4', '8'):
            tables[int(parts[0])].append(tuple(int(v, 16) for v in parts[2:]))
    return tables


def write_png(path, rows):
    raw = b''.join(b'\0' + bytes(v for px in row for v in px) for row in rows)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    header = struct.pack('>IIBBBBB', len(rows[0]), len(rows), 8, 6, 0, 0, 0)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def refused(rows32, why):
    """The tool, run as the build runs it, must fail on these pixels."""
    with tempfile.TemporaryDirectory() as d:
        d = pathlib.Path(d)
        write_png(d / 'a.png', rows32)
        write_png(d / 'b.png', [[(0, 0, 0, 255)] * 16 for _ in range(16)])
        result = subprocess.run([sys.executable, '-I', str(ROOT / 'tools' / 'png_to_icons.py'),
                                 str(d / 'a.png'), str(d / 'b.png'), str(d / 'out.r')],
                                capture_output=True, text=True)
        check(result.returncode != 0 and not (d / 'out.r').exists(), f'refuses {why}: {result.stderr.strip()}')


def main():
    tables = g4_tables()
    g4_8 = [(r >> 8, g >> 8, b >> 8) for r, g, b in tables[8]]
    check(len(g4_8) == 256 and tool.clut8() == g4_8, "8-bit palette matches the G4's GetCTable(8), index for index")
    check(tool.CLUT4 == tables[4], "4-bit palette matches the G4's GetCTable(4)")

    res = dict(tool.resources(ROOT / 'src/os9/icons/airbeige-32.png', ROOT / 'src/os9/icons/airbeige-16.png'))
    sizes = {'ICN#': 256, 'ics#': 64, 'icl8': 1024, 'ics8': 256, 'icl4': 512, 'ics4': 128}
    check(all(len(res[k]) == n for k, n in sizes.items()), 'every resource has its fixed size')

    for kind, mask_kind, size, name in (('icl8', 'ICN#', 32, 'airbeige-32.png'), ('ics8', 'ics#', 16, 'airbeige-16.png')):
        _, _, rows = tool.read_png(ROOT / 'src/os9/icons' / name)
        mask_bytes = res[mask_kind][size * size // 8:]
        mask = [(mask_bytes[i // 8] >> (7 - i % 8)) & 1 for i in range(size * size)]
        icon_bytes = res[mask_kind][:size * size // 8]
        icon = [(icon_bytes[i // 8] >> (7 - i % 8)) & 1 for i in range(size * size)]
        flat = [px for row in rows for px in row]
        same = all(not px[3] or g4_8[res[kind][i]] == px[:3] for i, px in enumerate(flat))
        check(same, f'{kind} shows every opaque pixel of {name} in its exact colour on the G4')
        check(mask == [1 if px[3] else 0 for px in flat], f'{mask_kind} mask is exactly the opaque pixels of {name}')
        check(all(m or not i for i, m in zip(icon, mask)), f'{mask_kind} draws nothing outside its mask')
        check(any(icon) and not all(i for i, m in zip(icon, mask) if m), f'{mask_kind} has both black and white inside the mask')

    grey = [[(0xDD, 0xDD, 0xDD, 255)] * 32 for _ in range(32)]
    off = [row[:] for row in grey]
    off[5][7] = (0xDE, 0xDD, 0xDD, 255)
    refused(off, 'a colour outside the 8-bit palette')
    half = [row[:] for row in grey]
    half[0][0] = (0, 0, 0, 128)
    refused(half, 'a partly transparent pixel')
    refused(grey[:16], 'a 32-pixel icon of the wrong size')

    print('FAILED' if failures else 'PASSED', f'{failures} failures')
    return 1 if failures else 0


sys.exit(main())
