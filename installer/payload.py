"""Display-specific firmware verification, independent of GUI/serial dependencies."""
import hashlib
import json
from pathlib import Path
from translations import translate
from board_config import SECTOR
from flash_layout import V3, WAD_V3, identify, validate_image
from episode1 import E1_SHA256, read_owned
from release_version import DOOM_VERSION

DISPLAY_MODELS = {
    'ili9488': 'ILI9488 — 480×320',
    'ili9341': 'ILI9341 — 320×240',
    'vga': 'VGA RGB332 — 25.175 MHz (640×480 / 59.94 Hz)',
}
REQUIRED_PROFILE_TAGS = {
    'ili9488': (b'FRESLEST_LCD:ILI9488',),
    'ili9341': (b'FRESLEST_LCD:ILI9341',),
    'vga': (b'FRESLEST_LCD:ILI9341', b'FRESLEST_VIDEO:VGA25175_25175000'),
}
VGA_TAGS = (REQUIRED_PROFILE_TAGS['vga'][1], b'FRESLEST_VIDEO:VGA252_25200000')


def firmware_matches_profile(data, profile):
    """Verify an app's profile markers; shared by packaging and installation."""
    required = REQUIRED_PROFILE_TAGS[profile]
    # Reject multiple panel tags and partial/obsolete VGA presets.
    for prefix in (b'FRESLEST_LCD:', b'FRESLEST_VIDEO:VGA'):
        expected = next((tag for tag in required if tag.startswith(prefix)), None)
        pos = data.find(prefix)
        if (pos >= 0) != (expected is not None):
            return False
        while pos >= 0:
            if not data.startswith(expected + b'\0', pos):
                return False
            pos = data.find(prefix, pos + len(prefix))
    return True

ITEMS = [
    (0x000000, 'bootloader.bin',0x8000),
    (0x008000, 'partition-table.bin',0x1000),
    (0x010000, 'ota_data_initial.bin',0x2000),
    (0x020000, 'freslest_doom_s3.bin',0xE0000),
    (0x100000, 'freslest_os_s3.bin',0x400000),
    (WAD_V3, 'doom_flash.wad',0x400000),
    (0xDB0000, 'littlefs.bin',0x50000),
]

# User-owned v2 and raw sources are normalized before hashing the v3 segment.
WAD_SHA256 = E1_SHA256


def validated_payload(firmware_root, language='tr', display='ili9488', expected_version=None,
                      *, external_assets=False, wad=None):
    if display not in DISPLAY_MODELS:
        raise ValueError('Unknown display model: ' + str(display))
    directory=Path(firmware_root)/display
    # The preserved release payload is ILI9488 only. Other profiles never fall back.
    legacy=expected_version is None and display=='ili9488' and not directory.exists()
    if legacy:directory=Path(firmware_root)
    if not (directory/'SHA256.json').is_file():
        raise RuntimeError(translate('missing_display',language,display=DISPLAY_MODELS[display]))
    manifest=json.loads((directory/'SHA256.json').read_text(encoding='utf-8'))
    result=[]
    modern = expected_version and tuple(map(int,expected_version.split("."))) >= (1,6,6)
    for address,name,limit in ITEMS:
        path = directory / name
        expected = manifest.get('firmware/' + name)
        if external_assets and name == 'doom_flash.wad':
            if expected is not None or path.exists() or not expected_version:
                raise RuntimeError('Conflicting WAD deployment modes')
            if wad is None:
                continue
            path, expected = Path(wad), WAD_SHA256
        source_limit = 16*1024*1024 if name == 'doom_flash.wad' and modern else limit
        if not path.is_file() or not 0 < path.stat().st_size <= source_limit:
            raise RuntimeError(translate('invalid_file',language,name=name))
        try:
            data = read_owned(path) if name=='doom_flash.wad' and modern else path.read_bytes()
        except ValueError as exc:
            raise RuntimeError(translate('invalid_file',language,name=name)) from exc
        digest=hashlib.sha256(data).hexdigest()
        if not data or len(data)>limit or digest!=expected:
            raise RuntimeError(translate('invalid_file',language,name=name))
        if name in ('freslest_os_s3.bin','freslest_doom_s3.bin'):
            matches = (not any(tag in data for tag in VGA_TAGS) if legacy
                       else firmware_matches_profile(data, display))
            if not matches:
                raise RuntimeError(translate('wrong_display',language,display=DISPLAY_MODELS[display],name=name))
        if expected_version and tuple(map(int,expected_version.split('.'))) >= (1,5,3):
            if name=='partition-table.bin' and SECTOR not in (data[i:i+32] for i in range(0,len(data),32)):
                raise RuntimeError('Missing fl_board partition')
            if name in ('freslest_os_s3.bin','freslest_doom_s3.bin') and b'fl_board\0' not in data:
                raise RuntimeError('Missing GPIO reader in '+name)
        if expected_version and name == 'freslest_os_s3.bin':
            version = data[0x30:0x50].split(b'\0', 1)[0]
            if data[0x20:0x24] != b'\x32\x54\xcd\xab' or version != expected_version.encode('ascii'):
                raise RuntimeError(translate('wrong_version', language))
        if modern:
            try:
                if name == 'partition-table.bin' and identify(data) != V3:
                    raise ValueError('Expected an A/B v3 partition table')
                if name == 'ota_data_initial.bin' and data != b'\xff' * limit:
                    raise ValueError('Non-blank OTA data')
                if name == 'littlefs.bin' and len(data) != limit:
                    raise ValueError('Unexpected filesystem size')
                if name == 'bootloader.bin':
                    validate_image(data)
                if name in ('freslest_os_s3.bin', 'freslest_doom_s3.bin'):
                    validate_image(data, path.stem, expected_version if name=='freslest_os_s3.bin' else DOOM_VERSION)
            except ValueError as exc:
                raise RuntimeError(translate('invalid_file', language, name=name)+' ('+str(exc)+')') from exc
        result.append((address,path,len(data),digest))
    return result

