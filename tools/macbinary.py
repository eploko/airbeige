"""MacBinary II, the one-file form of a Mac file (both forks and its Finder
information), as AirBeige's build writes and reads it.

A 128-byte header (name, type, creator, Finder flags, fork lengths, dates and
a CRC-16/XMODEM of its first 124 bytes), then the data fork and the resource
fork, each padded to a multiple of 128 bytes.
"""
import sys

MAC_EPOCH = 2082844800  # seconds from 1904 to 1970


def crc16(data):
    """CRC-16/XMODEM (polynomial 0x1021, initial 0), as MacBinary II uses."""
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def write(name, file_type, creator, data, rsrc=b'', flags=0, created=0, modified=0):
    """A MacBinary II file; flags are the Finder flags, the dates Mac time."""
    encoded = name.encode('mac_roman')
    if not 0 < len(encoded) <= 31:
        sys.exit(f'"{name}" is not a Mac file name of 1 to 31 characters')
    header = bytearray(128)
    header[1] = len(encoded)
    header[2:2 + len(encoded)] = encoded
    header[65:69] = file_type
    header[69:73] = creator
    header[73] = flags >> 8
    header[83:87] = len(data).to_bytes(4, 'big')
    header[87:91] = len(rsrc).to_bytes(4, 'big')
    header[91:95] = created.to_bytes(4, 'big')
    header[95:99] = modified.to_bytes(4, 'big')
    header[101] = flags & 0xFF
    header[122] = 129  # written for MacBinary II
    header[123] = 129  # and readable by it
    header[124:126] = crc16(header[:124]).to_bytes(2, 'big')
    return bytes(header) + data + bytes(-len(data) % 128) + rsrc + bytes(-len(rsrc) % 128)


def read(blob):
    """The file in a MacBinary II blob, as a dict; stops on a bad header."""
    header = blob[:128]
    if len(header) < 128 or header[0] != 0 or int.from_bytes(header[124:126], 'big') != crc16(header[:124]):
        sys.exit('not a MacBinary II file: its header CRC does not match')
    dlen = int.from_bytes(header[83:87], 'big')
    rlen = int.from_bytes(header[87:91], 'big')
    rsrc_at = 128 + dlen + (-dlen % 128)
    return {
        'name': header[2:2 + header[1]].decode('mac_roman'),
        'type': bytes(header[65:69]),
        'creator': bytes(header[69:73]),
        'flags': header[73] << 8 | header[101],
        'created': int.from_bytes(header[91:95], 'big'),
        'modified': int.from_bytes(header[95:99], 'big'),
        'data': blob[128:128 + dlen],
        'rsrc': blob[rsrc_at:rsrc_at + rlen],
    }
