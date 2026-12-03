#!/usr/bin/env python3
"""Make AirBeige's release: one StuffIt archive holding the folder
"AirBeige <version>" with the application and the documents shipped beside
it, wrapped in MacBinary II, as small Mac applications of the time shipped.
StuffIt Expander turns the file into "AirBeige <version>.sit" and that into
the folder.

The archive is StuffIt 1.5.1's, uncompressed, as Tom Bereiter's "sit"
(comp.sources.mac, 1988; updated at github.com/aonez/sit) writes it: a
22-byte archive header ("SIT!", the number of top-level items, the archive's
length, "rLau", version 1), then for each file a 112-byte header, its
resource fork and its data fork, with a folder's contents bracketed by
start (32) and end (33) entries; the start entry's lengths count everything
up to the end entry's end. Every CRC is CRC-16/ARC. The folder's version is
read from the application's 'vers' 1 resource, so finder.r stays the one
place it is set; the build, which names the output file with the version,
passes the version it read too, and a mismatch stops the build.

Usage: make_release.py --version <version> <output.bin> <application.bin> [<document.bin> ...]
"""
import pathlib
import sys

sys.dont_write_bytecode = True  # no __pycache__ in the source tree from each build
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # python -I leaves the tools' folder out
import macbinary  # noqa: E402

START_FOLDER, END_FOLDER = 32, 33
ENTRY = 112
CLEARED_FLAGS = 0x0001 | 0x0100  # on the desktop, inited: the Finder places it afresh


def crc16_arc(data):
    """CRC-16/ARC (polynomial 0xA001 reflected, initial 0), as StuffIt uses."""
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def version(rsrc):
    """The short version string of the 'vers' 1 resource in a resource fork."""
    data_at, map_at = int.from_bytes(rsrc[0:4], 'big'), int.from_bytes(rsrc[4:8], 'big')
    types_at = map_at + int.from_bytes(rsrc[map_at + 24:map_at + 26], 'big')
    for t in range(int.from_bytes(rsrc[types_at:types_at + 2], 'big') + 1):
        entry = types_at + 2 + 8 * t
        if rsrc[entry:entry + 4] != b'vers':
            continue
        refs = types_at + int.from_bytes(rsrc[entry + 6:entry + 8], 'big')
        for r in range(int.from_bytes(rsrc[entry + 4:entry + 6], 'big') + 1):
            ref = refs + 12 * r
            if int.from_bytes(rsrc[ref:ref + 2], 'big', signed=True) == 1:
                at = data_at + int.from_bytes(rsrc[ref + 5:ref + 8], 'big') + 4
                return rsrc[at + 7:at + 7 + rsrc[at + 6]].decode('mac_roman')
    sys.exit("the application has no 'vers' 1 resource")


def entry(method_r, method_d, name, file_type=b'\0' * 4, creator=b'\0' * 4, flags=0, created=0, modified=0,
          rsrc_len=0, data_len=0, rsrc_crc=0, data_crc=0):
    """One 112-byte entry header, its own CRC last."""
    encoded = name.encode('mac_roman')
    if not 0 < len(encoded) <= 31:
        sys.exit(f'"{name}" is not a Mac file name of 1 to 31 characters')
    h = bytearray(ENTRY)
    h[0], h[1] = method_r, method_d
    h[2] = len(encoded)
    h[3:3 + len(encoded)] = encoded
    h[66:70], h[70:74] = file_type, creator
    h[74:76] = flags.to_bytes(2, 'big')
    h[76:80], h[80:84] = created.to_bytes(4, 'big'), modified.to_bytes(4, 'big')
    h[84:88], h[88:92] = rsrc_len.to_bytes(4, 'big'), data_len.to_bytes(4, 'big')
    h[92:96], h[96:100] = rsrc_len.to_bytes(4, 'big'), data_len.to_bytes(4, 'big')  # stored as is
    h[100:102], h[102:104] = rsrc_crc.to_bytes(2, 'big'), data_crc.to_bytes(2, 'big')
    h[110:112] = crc16_arc(h[:110]).to_bytes(2, 'big')
    return bytes(h)


def archive(folder, files):
    """A StuffIt archive of one folder holding files (MacBinary dicts)."""
    newest = max(f['modified'] for f in files)
    body = b''.join(entry(0, 0, f['name'], f['type'], f['creator'], f['flags'] & ~CLEARED_FLAGS,
                          f['created'], f['modified'], len(f['rsrc']), len(f['data']),
                          crc16_arc(f['rsrc']), crc16_arc(f['data'])) + f['rsrc'] + f['data']
                    for f in files)
    length = len(body) + ENTRY  # the contents and the end entry
    bracket = dict(created=newest, modified=newest, data_len=length)
    items = (entry(START_FOLDER, START_FOLDER, folder, **bracket) + body
             + entry(END_FOLDER, END_FOLDER, folder, **bracket))
    header = bytearray(22)
    header[0:4] = b'SIT!'
    header[4:6] = (1).to_bytes(2, 'big')  # one top-level item: the folder
    header[6:10] = (22 + len(items)).to_bytes(4, 'big')
    header[10:14] = b'rLau'
    header[14] = 1
    return bytes(header) + items


def main():
    args = sys.argv[1:]
    if len(args) < 4 or args[0] != '--version':
        sys.exit(__doc__)
    expected, output, paths = args[1], args[2], args[3:]
    files = [macbinary.read(pathlib.Path(path).read_bytes()) for path in paths]
    app = files[0]
    if app['type'] != b'APPL':
        sys.exit(f'"{app["name"]}" is not an application')
    found = version(app['rsrc'])
    if found != expected:
        sys.exit(f"the build named the release for version {expected}, but the application's 'vers' says {found}")
    folder = f'{app["name"]} {found}'
    sit = archive(folder, files)
    pathlib.Path(output).write_bytes(
        macbinary.write(folder + '.sit', b'SIT!', b'SIT!', sit, created=app['modified'], modified=app['modified']))


if __name__ == '__main__':
    main()
