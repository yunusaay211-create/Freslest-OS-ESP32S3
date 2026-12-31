"""One strict map for Windows setup, the serial repair tools and local builds."""
import hashlib
import struct
from functools import reduce
from operator import xor

FLASH_BYTES = 16 * 1024 * 1024
TABLE = 0x8000
V2 = 'freslest-s3-ab-v2'
V3 = 'freslest-s3-ab-v3'
BLANK = 'blank'
MARKER = V3.encode('ascii') + b'\0'
WAD_V2 = 0x460000
WAD_V3 = 0x900000
# Only these data ranges may be restored between known maps. In particular
# boot selection, the GPIO record and the update slots are never imported.
USER_DATA = ((0x9000, 0x6000), (0xdb0000, 0x50000), (0xe00000, 0x200000))


def partition_table(layout):
    if layout not in (V2, V3):
        raise ValueError('Unknown partition layout')
    slot = 0x400000 if layout == V3 else 0x1b0000
    wad, length = (WAD_V3, 0x400000) if layout == V3 else (WAD_V2, 0x950000)
    entries = [
        (1, 2,    0x9000, 0x6000, b'nvs'),
        (1, 1,    0xf000, 0x1000, b'phy_init'),
        (1, 0,    0x10000, 0x2000, b'otadata'),
        (1, 0x41, 0x12000, 0x1000, b'fl_board'),
        (0, 0x12, 0x20000, 0xe0000, b'doom'),
        (0, 0x10, 0x100000, slot, b'os_a'),
        (0, 0x11, 0x100000+slot, slot, b'os_b'),
        (0x42, 6, wad, length, b'wad'),
        (1, 0x82, 0xdb0000, 0x50000, b'spiffs'),
        (1, 0x40, 0xe00000, 0x200000, b'saves'),
    ]
    table = b''.join(struct.pack('<HBBII16sI', 0x50aa, *entry, 0) for entry in entries)
    # This is ESP-IDF's on-disk partition table checksum.
    table += b'\xeb\xeb' + b'\xff'*14 + hashlib.md5(table).digest()
    return table.ljust(0xc00, b'\xff')


def identify(table):
    if len(table) in (0xc00, 0x1000):
        if table == b'\xff'*len(table):
            return BLANK
        for layout in (V2, V3):
            if table == partition_table(layout).ljust(len(table), b'\xff'):
                return layout
    raise ValueError('Unknown or damaged partition table. Keep the original backup. / '
                     'Bölüm tablosu tanınmadı veya bozuk. İlk yedeği sakla.')


def validate_image(data, project=None, version=None):
    if (len(data) < 64 or data[0] != 0xe9 or not 1 <= data[1] <= 16 or
            data[2:4] != b'\x02\x4f' or data[12:14] != b'\x09\0' or data[23] != 1):
        raise ValueError('Expected an ESP32-S3 16 MB DIO/80 MHz image')
    if project:
        if (data[32:36] != b'\x32\x54\xcd\xab' or not data.startswith(MARKER, 288) or
                data[80:112].partition(b'\0')[0] != project.encode('ascii') or
                data[48:80].partition(b'\0')[0] != version.encode('ascii') or
                struct.unpack_from('<I', data, 28)[0] < 256 + len(MARKER)):
            raise ValueError('Firmware project, version or A/B v3 layout mismatch')
    checksum, pos = 0xef, 24
    for _ in range(data[1]):
        if pos+8 > len(data):
            raise ValueError('Missing ESP segment header')
        length = struct.unpack_from('<I', data, pos+4)[0]
        pos += 8
        if length > len(data)-pos:
            raise ValueError('Truncated ESP segment')
        checksum = reduce(xor, memoryview(data)[pos:pos+length], checksum)
        pos += length
    end = (pos+16) & ~15
    if end+32 != len(data) or data[end-1] != checksum or hashlib.sha256(data[:end]).digest() != data[end:]:
        raise ValueError('ESP checksum or appended SHA-256 mismatch')
