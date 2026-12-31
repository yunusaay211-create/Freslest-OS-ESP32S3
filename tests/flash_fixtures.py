"""Synthetic ESP images and a byte-addressed 16 MiB board for installer tests."""
import hashlib
from pathlib import Path
import struct
import sys
from unittest import mock
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'installer'))
from flash_layout import FLASH_BYTES, TABLE, MARKER, V3, partition_table
from release_version import OS_VERSION, DOOM_VERSION


def payload_file(model, name):
    if name == 'partition-table.bin':
        return partition_table(V3)
    if name == 'ota_data_initial.bin':
        return b'\xff'*8192
    if name == 'littlefs.bin':
        return bytes(0x50000)
    assert name in ('freslest_os_s3.bin', 'freslest_doom_s3.bin', 'bootloader.bin')
    desc = bytearray(256)
    desc[:4] = b'\x32\x54\xcd\xab'
    version = OS_VERSION if name == 'freslest_os_s3.bin' else DOOM_VERSION
    desc[16:48] = version.encode('ascii').ljust(32,b'\0')
    desc[48:80] = Path(name).stem.encode().ljust(32,b'\0')
    tags = {'vga': 'FRESLEST_LCD:ILI9341\0FRESLEST_VIDEO:VGA25175_25175000'}
    desc += MARKER + tags.get(model, f'FRESLEST_LCD:{model.upper()}').encode() + b'\0fl_board\0'
    if name == 'freslest_doom_s3.bin' and model == 'vga':
        desc += b'DOOM_VGA:PRIVATE_320x240'
    desc += bytes(-len(desc)%4)
    head = bytearray(24)
    head[:4] = b'\xe9\x01\x02\x4f'
    head[12] = 9
    head[23] = 1
    image = head + struct.pack('<II', 0x3c000020,len(desc)) + desc
    checksum = 0xef
    for b in desc:
        checksum ^= b
    image += bytes((-len(image)-1)%16) + bytes([checksum])
    return bytes(image) + hashlib.sha256(image).digest()


def fake_tool(layout=None):
    tool = mock.Mock()
    tool.__version__ = '4.11.0'
    esp = tool.detect_chip.return_value
    esp.CHIP_NAME, esp.secure_download_mode, esp.IS_STUB = 'ESP32-S3', False, False
    esp.get_secure_boot_enabled.return_value = esp.get_flash_encryption_enabled.return_value = False
    esp.read_mac.return_value = bytes.fromhex('02deadcafe01')
    esp.memory = bytearray(b'\xff')*FLASH_BYTES
    if layout:
        esp.memory[TABLE:TABLE+3072] = partition_table(layout)
    def run_stub():
        esp.IS_STUB = True
        return esp
    esp.run_stub.side_effect = run_stub
    esp.read_flash.side_effect = lambda pos,n: bytes(esp.memory[pos:pos+n])
    esp.flash_md5sum.side_effect = lambda pos,n: hashlib.md5(esp.memory[pos:pos+n]).hexdigest()
    def erase(pos,n):
        assert pos%4096==n%4096==0 and 0 <= pos < pos+n <= FLASH_BYTES
        esp.memory[pos:pos+n] = b'\xff'*n
    esp.erase_region.side_effect = erase
    tool.detect_flash_size.return_value = '16MB'
    esp.writes = []
    def write(device, args):
        assert device is esp and not args.erase_all and not args.force
        assert esp.WRITE_FLASH_ATTEMPTS == 1
        for pos,f in args.addr_filename:
            data = f.read()
            esp.writes.append(pos)
            erase(pos,(len(data)+4095)&~4095)
            esp.memory[pos:pos+len(data)] = data
    tool.cmds.write_flash.side_effect = write
    return tool


def emulated_stub(tool):
    """Run esptool's real write_flash and compression, double only ROM I/O."""
    import esptool
    esp = tool.detect_chip.return_value
    tool.cmds = esptool.cmds
    esp.IMAGE_CHIP_ID = 9
    esp.FLASH_WRITE_SIZE,esp.FLASH_SECTOR_SIZE = 16384,4096
    esp.BOOTLOADER_FLASH_OFFSET = 0
    esp.get_chip_revision.return_value = 1
    esp.get_major_chip_version.return_value = 1
    esp.flash_id.return_value = 0x1840ef
    def begin(n, compressed, address):
        esp.addr = address
        esp.n = n
        esp.stream = bytearray()
        esp.writes.append(address)
        return (compressed+16383)//16384
    def block(data,seq,timeout):
        assert len(esp.stream)==seq*16384
        esp.stream.extend(data)
    def finish(reboot,timeout):
        assert not reboot
        raw = zlib.decompress(esp.stream)
        assert len(raw)==esp.n
        esp.memory[esp.addr:esp.addr+esp.n] = raw
    esp.flash_defl_begin.side_effect = begin
    esp.flash_defl_block.side_effect = block
    esp.flash_defl_finish.side_effect = finish
    return tool
