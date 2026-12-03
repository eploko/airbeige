#!/usr/bin/env python3
"""Checks tools/licences_to_rez.py, which puts the licences into AirBeige and
into the "AirBeige Acknowledgements" document shipped beside it.

Why each check matters:
- StuffIt Expander refuses a MacBinary file whose header CRC is wrong, so
  the CRC is checked against CRC-16/XMODEM's published check value.
- The header's name, type and creator decide what the Finder makes of the
  expanded file: a document named "AirBeige Acknowledgements" that opens in
  SimpleText. A wrong length or missing padding would cut the text short.
- The document and the resource inside the application must hold the same
  licences, byte for byte: one copy must not go stale.
- Text over TextEdit's 32 KB, or a name the Finder cannot hold, must stop the
  build rather than ship a document SimpleText cannot open.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = ROOT / 'tools' / 'licences_to_rez.py'
sys.dont_write_bytecode = True  # a cached build of the tool could hide an edit made within the same second
sys.path.insert(0, str(ROOT / 'tools'))
import macbinary  # noqa: E402

LICENCES = [f'AirBeige={ROOT / "LICENSE"}',
            f'BearSSL={ROOT / "third_party/bearssl/LICENSE.txt"}',
            f'Apple Lossless Audio Codec={ROOT / "third_party/alac/LICENSE"}',
            f'mDNSResponder={ROOT / "third_party/mdnsresponder/LICENSE"}',
            f"mDNSResponder's MD5 code={ROOT / 'third_party/notices/mDNSResponder-MD5.txt'}"]
TITLE = 'AirBeige Acknowledgements'

failures = 0


def check(ok, what):
    global failures
    print(('PASS ' if ok else 'FAIL ') + what)
    if not ok:
        failures += 1


def run(*args):
    return subprocess.run([sys.executable, '-I', str(TOOL), *args], capture_output=True)


check(macbinary.crc16(b'123456789') == 0x31C3, 'the header CRC is CRC-16/XMODEM (check value 0x31C3)')

with tempfile.TemporaryDirectory() as tmp:
    tmp = pathlib.Path(tmp)
    document, resource = tmp / 'doc.bin', tmp / 'ack.r'
    check(run('--document', TITLE, str(document), *LICENCES).returncode == 0, 'the document is written')
    check(run(str(resource), *LICENCES).returncode == 0, 'the resource is written')
    doc = document.read_bytes()
    header, length = doc[:128], int.from_bytes(doc[83:87], 'big')
    check(header[1] == len(TITLE) and header[2:2 + len(TITLE)] == TITLE.encode('mac_roman'), 'the document is named ' + TITLE)
    check(header[65:69] == b'TEXT' and header[69:73] == b'ttxt', 'it is a SimpleText document (TEXT, ttxt)')
    check(header[87:91] == bytes(4), 'it has no resource fork')
    check(header[122] == 129 and header[123] == 129, 'it is marked MacBinary II')
    check(int.from_bytes(header[124:126], 'big') == macbinary.crc16(header[:124]), 'its header CRC is right')
    check(len(doc) == 128 + length + (-length % 128), 'its data fork is padded to 128 bytes')
    text = doc[128:128 + length]
    check(text.startswith(b'AirBeige\r\rMIT License') and b'\n' not in text, "it opens with AirBeige's licence, in CR lines")
    hexdata = ''.join(re.findall(r'\$"([0-9A-F]+)"', resource.read_text()))
    check(bytes.fromhex(hexdata) == text, 'it holds the same text as the resource inside AirBeige')

    big = tmp / 'big.txt'
    big.write_text('word ' * 8000)
    check(run('--document', TITLE, str(tmp / 'x.bin'), f'Big={big}').returncode != 0, 'text over 32 KB stops the build')
    check(run('--document', 'A' * 32, str(tmp / 'y.bin'), *LICENCES).returncode != 0, 'a name over 31 characters stops the build')

print('FAILED' if failures else 'PASSED', failures, 'failures')
sys.exit(1 if failures else 0)
