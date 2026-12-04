#!/usr/bin/env python3
"""Turn a UTF-8 Rez source into ASCII, writing each other character as a Mac Roman escape.

Mac OS 9 reads resource strings as Mac Roman. Writing the source in UTF-8
keeps it readable; this rewrites every non-ASCII character as Rez's "\\0xNN"
escape for its Mac Roman byte. The Command key's sign, ⌘ (U+2318), which
Mac Roman lacks, becomes 0x11, where the system fonts draw it, as menus show
their key equivalents. Any other character Mac Roman cannot represent stops
the build, naming its line, so no string is silently damaged.

Usage: rez_macroman.py <input.r> <output.r>
"""
import pathlib
import sys

# Characters outside Mac Roman that the system fonts draw at a control code.
SYSTEM_FONT_GLYPHS = {'\u2318': 0x11}  # ⌘, the Command key


def convert(text, source='input'):
    out = []
    for number, line in enumerate(text.splitlines(keepends=True), 1):
        for ch in line:
            if ord(ch) < 128:
                out.append(ch)
                continue
            if ch in SYSTEM_FONT_GLYPHS:
                out.append('\\0x%02X' % SYSTEM_FONT_GLYPHS[ch])
                continue
            try:
                byte = ch.encode('mac_roman')
            except UnicodeEncodeError:
                sys.exit(f'{source}:{number}: "{ch}" (U+{ord(ch):04X}) has no Mac Roman form')
            out.append('\\0x%02X' % byte[0])
    return ''.join(out)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    source = pathlib.Path(sys.argv[1])
    pathlib.Path(sys.argv[2]).write_text(convert(source.read_text(encoding='utf-8'), str(source)), encoding='ascii')


if __name__ == '__main__':
    main()
