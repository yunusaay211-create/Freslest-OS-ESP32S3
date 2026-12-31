"""Repair a verified A/B v3 board over a single serial connection. Never migrates."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
from episode1 import read_owned
from flash_layout import V3, WAD_V3, TABLE, identify, validate_image
from migration import board_id, connection, snapshot, write_region
from payload import ITEMS, DISPLAY_MODELS, firmware_matches_profile
from release_version import OS_VERSION, DOOM_VERSION


def selected(args):
    if args.wad_only:
        return {WAD_V3: read_owned(args.wad_only)}
    directory = args.firmware / args.profile if args.profile else args.firmware
    hashes = json.loads((directory / 'SHA256.json').read_text(encoding='utf-8'))
    if args.files_only:
        targets = {0xdb0000}
    elif args.doom_only:
        targets = {0x20000}
    else:
        # A repair requires a byte-exact table on the board, so never erase it.
        targets = {0, 0x10000, 0x100000}
        if not args.os_only:
            targets.add(0x20000)
        if args.with_files:
            targets.add(0xdb0000)
    writes = {}
    profile = args.profile
    for address, name, limit in ITEMS:
        if address not in targets and address != TABLE:
            continue
        data = (directory/name).read_bytes()
        if not 0 < len(data) <= limit or hashlib.sha256(data).hexdigest() != hashes['firmware/'+name]:
            raise ValueError('Size or checksum mismatch: '+name)
        if address == TABLE and identify(data) != V3:
            raise ValueError('Use a v3 firmware set')
        if address == 0:
            validate_image(data)
        if address == 0x10000 and data != b'\xff'*limit:
            raise ValueError('Wrong boot selection image')
        if address == 0xdb0000 and len(data) != limit:
            raise ValueError('Wrong LittleFS image')
        if address in (0x100000, 0x20000):
            validate_image(data, Path(name).stem, OS_VERSION if address == 0x100000 else DOOM_VERSION)
            matches = [p for p in DISPLAY_MODELS if firmware_matches_profile(data, p)]
            if len(matches) != 1 or (profile and profile != matches[0]):
                raise ValueError('Mixed or invalid display profile')
            profile = matches[0]
        if address in targets:
            writes[address] = data
    if set(writes) != targets:
        raise ValueError('Incomplete firmware set')
    return writes


def repair(tool, port, writes, backup_folder=None):
    with connection(tool, port, 460800) as (esp, layout):
        if layout != V3:
            raise ValueError('A/B v3 required. Use Freslest_Installer.exe for first setup or v2 migration.')
        if 0xdb0000 in writes:
            snapshot(esp, layout, board_id(esp), backup_folder)
        for address in (WAD_V3, 0xdb0000, 0x20000, 0x100000, 0):
            if address in writes:
                write_region(tool, esp, address, writes[address])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('port', help='COM7 or /dev/ttyACM0')
    parser.add_argument('--firmware', type=Path, default=ROOT/'firmware')
    parser.add_argument('--profile', choices=DISPLAY_MODELS, help='Use a staged profile directory')
    parser.add_argument('--backup-folder', type=Path, default=Path.home(),
                        help='Private backup location before explicitly replacing LittleFS')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--with-files',action='store_true',help='Also replace LittleFS after backup')
    group.add_argument('--files-only',action='store_true',help='Replace only LittleFS after backup')
    group.add_argument('--doom-only',action='store_true',help='Repair only the Doom application slot')
    group.add_argument('--os-only',action='store_true',help='Repair OS/startup and boot slot A')
    group.add_argument('--wad-only',type=Path,help='Convert and install only your own matching IWAD')
    parser.add_argument('--dry-run',action='store_true',help='Check the package without opening a port')
    args = parser.parse_args()
    writes = selected(args)
    for address,data in writes.items():
        print(f'0x{address:06x}  {len(data):8d} bytes  {hashlib.sha256(data).hexdigest()}')
    if not args.dry_run:
        import esptool
        repair(esptool,args.port,writes,args.backup_folder)


if __name__ == '__main__':
    main()
