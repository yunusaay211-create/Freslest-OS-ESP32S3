"""Original NROM-128 diagnostic. Checkerboard, scrolling, one steady APU test tone."""
from pathlib import Path
import struct

def build(path):
    # SEI, CLD, stack reset, PPU off, set background palette and reset scroll.
    code = bytearray.fromhex("""
        78 D8 A2 FF 9A E8 8E 00 20 8E 01 20 86 00
        2C 02 20 A9 3F 8D 06 20 A9 00 8D 06 20
        A9 0F 8D 07 20 A9 21 8D 07 20
        A9 00 8D 06 20 8D 06 20 8D 05 20 8D 05 20
        A9 01 8D 15 40 A9 BF 8D 00 40 A9 08 8D 01 40
        A9 FD 8D 02 40 A9 08 8D 03 40 A9 0A 8D 01 20
    """)
    # Wait for VBLANK, scroll one pixel, repeat. No music or game assets.
    loop = 0x8000 + len(code)
    code.extend(bytes.fromhex("2C 02 20 10 FB E6 00 A5 00 8D 05 20 A9 00 8D 05 20 4C"))
    code.extend(struct.pack("<H", loop))
    rti = 0x8000 + len(code)
    code.append(0x40)
    prg = code.ljust(16384-6,b'\xea') + struct.pack("<3H",rti,0x8000,rti)
    tile = bytes([0xF0]*4+[0x0F]*4+[0]*8)
    path.write_bytes(b"NES\x1a\x01\x01"+bytes(10)+prg+tile*512)
    return path

if __name__=="__main__":
    import sys
    build(Path(sys.argv[1]))
