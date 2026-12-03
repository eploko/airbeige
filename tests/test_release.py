#!/usr/bin/env python3
"""Checks tools/make_release.py, which packs AirBeige and its documents into
one StuffIt archive of a folder, in MacBinary.

Why each check matters:
- StuffIt Expander checks every CRC in a StuffIt archive (the archive's
  entries and both forks of each file); one wrong CRC and nothing expands. The
  CRC is checked against CRC-16/ARC's published check value, and every CRC in
  the archive against it.
- The archive's header, and the start and end entries around the folder,
  must have the lengths StuffIt 1.5.1 expects (as macutils' macunpack and
  the "sit" tool read and write them), or the folder comes out truncated or
  not at all.
- Each file must come out as it went in: both forks, type and creator, dates,
  and the Finder flags, above all "has bundle", without which the Finder
  ignores AirBeige's icon. Flags placing a file on the desktop are cleared.
- The folder is named from the application's 'vers' resource, so the version
  is set in one place. The build names the file from finder.r and passes that
  version; if the two ever differ, the build must stop rather than ship a
  file whose name and contents disagree. A file that is not an application,
  or one without 'vers', must stop it too.
"""
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = ROOT / 'tools' / 'make_release.py'
sys.dont_write_bytecode = True  # a cached build of the tool could hide an edit made within the same second
sys.path.insert(0, str(ROOT / 'tools'))
import make_release as tool  # noqa: E402
import macbinary  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    print(('PASS ' if ok else 'FAIL ') + what)
    if not ok:
        failures += 1


def vers_fork(short):
    """A resource fork holding one resource, 'vers' 1, with that short version."""
    s = short.encode('mac_roman')
    vers = bytes([1, 0x20, 0x80, 0, 0, 0, len(s)]) + s + bytes([0])
    data = len(vers).to_bytes(4, 'big') + vers
    types = (0).to_bytes(2, 'big') + b'vers' + (0).to_bytes(2, 'big') + (10).to_bytes(2, 'big')
    refs = (1).to_bytes(2, 'big') + (0xFFFF).to_bytes(2, 'big') + bytes([0]) + (0).to_bytes(3, 'big') + bytes(4)
    rmap = bytes(16 + 4 + 2 + 2) + (28).to_bytes(2, 'big') + (28 + len(types) + len(refs)).to_bytes(2, 'big') + types + refs
    head = (256).to_bytes(4, 'big') + (256 + len(data)).to_bytes(4, 'big') + len(data).to_bytes(4, 'big') + len(rmap).to_bytes(4, 'big')
    return head + bytes(256 - 16) + data + rmap


def run(*args):
    return subprocess.run([sys.executable, '-I', str(TOOL), *args], capture_output=True)


def entries(sit):
    """The archive's 112-byte entries in order, each with the forks after it."""
    at, out = 22, []
    while at < len(sit):
        h = sit[at:at + 112]
        method = h[1]
        rlen, dlen = int.from_bytes(h[84:88], 'big'), int.from_bytes(h[88:92], 'big')
        forks = 0 if method in (32, 33) else rlen + dlen
        out.append((at, h, sit[at + 112:at + 112 + rlen], sit[at + 112 + rlen:at + 112 + forks]))
        at += 112 + forks
    return out


check(tool.crc16_arc(b'123456789') == 0xBB3D, 'the archive CRC is CRC-16/ARC (check value 0xBB3D)')

app_rsrc = vers_fork('2.5')
app = macbinary.write('Beige', b'APPL', b'ABge', b'code' * 100, app_rsrc, flags=0x2000 | 0x0100 | 0x0001,
                      created=3_000_000_000, modified=3_000_000_100)
doc = macbinary.write('Beige Acknowledgements', b'TEXT', b'ttxt', b'licences\r' * 50, created=3_000_000_000, modified=3_000_000_050)

with tempfile.TemporaryDirectory() as tmp:
    tmp = pathlib.Path(tmp)
    (tmp / 'app.bin').write_bytes(app)
    (tmp / 'doc.bin').write_bytes(doc)
    check(run('--version', '2.5', str(tmp / 'out.bin'), str(tmp / 'app.bin'), str(tmp / 'doc.bin')).returncode == 0, 'the release is made')
    check(run('--version', '2.6', str(tmp / 'z.bin'), str(tmp / 'app.bin'), str(tmp / 'doc.bin')).returncode != 0,
          "a version other than the application's 'vers' stops the build")
    outer = macbinary.read((tmp / 'out.bin').read_bytes())
    check(outer['name'] == 'Beige 2.5.sit' and outer['type'] == b'SIT!' and outer['creator'] == b'SIT!',
          "it is a StuffIt archive named from the application's 'vers' ('Beige 2.5.sit')")
    sit = outer['data']
    check(sit[0:4] == b'SIT!' and sit[10:14] == b'rLau' and sit[14] == 1, 'the archive header is StuffIt 1.5.1\'s')
    check(int.from_bytes(sit[4:6], 'big') == 1, 'it holds one top-level item, the folder')
    check(int.from_bytes(sit[6:10], 'big') == len(sit), 'its stated length is its length')
    items = entries(sit)
    check([h[1] for _, h, _, _ in items] == [32, 0, 0, 33], 'a start-folder entry, the two files, an end-folder entry')
    check(all(int.from_bytes(h[110:112], 'big') == tool.crc16_arc(h[:110]) for _, h, _, _ in items), 'every entry header CRC is right')
    start_at, start = items[0][0], items[0][1]
    end_at = items[-1][0]
    check(start[3:3 + start[2]] == b'Beige 2.5' and items[-1][1][3:3 + start[2]] == b'Beige 2.5', 'the folder is named "Beige 2.5"')
    check(int.from_bytes(start[88:92], 'big') == end_at + 112 - (start_at + 112) == int.from_bytes(start[96:100], 'big'),
          'the start entry counts everything up to the end entry\'s end')
    for (_, h, rsrc, data), original in zip(items[1:3], (app, doc)):
        o = macbinary.read(original)
        name = h[3:3 + h[2]].decode('mac_roman')
        check(name == o['name'] and h[66:70] == o['type'] and h[70:74] == o['creator'], f'{name}: name, type and creator')
        check(rsrc == o['rsrc'] and data == o['data'], f'{name}: both forks, stored as they are')
        check(int.from_bytes(h[100:102], 'big') == tool.crc16_arc(rsrc) and int.from_bytes(h[102:104], 'big') == tool.crc16_arc(data),
              f'{name}: both forks\' CRCs')
        check(int.from_bytes(h[76:80], 'big') == o['created'] and int.from_bytes(h[80:84], 'big') == o['modified'], f'{name}: dates')
        check(int.from_bytes(h[74:76], 'big') == o['flags'] & ~0x0101, f'{name}: Finder flags kept, desktop placement cleared')
    check(int.from_bytes(items[1][1][74:76], 'big') & 0x2000 != 0, 'the application keeps "has bundle"')

    (tmp / 'plain.bin').write_bytes(macbinary.write('Plain', b'TEXT', b'ttxt', b'x'))
    check(run('--version', '1.0', str(tmp / 'x.bin'), str(tmp / 'plain.bin')).returncode != 0, 'a first file that is not an application stops the build')
    (tmp / 'bare.bin').write_bytes(macbinary.write('Bare', b'APPL', b'ABge', b'x', vers_fork('1.0').replace(b'vers', b'STR#')))
    check(run('--version', '1.0', str(tmp / 'y.bin'), str(tmp / 'bare.bin')).returncode != 0, "an application without 'vers' stops the build")

print('FAILED' if failures else 'PASSED', failures, 'failures')
sys.exit(1 if failures else 0)
