"""Only the existing Doom partition can be written by this updater."""
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(getattr(sys,'_MEIPASS',Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT.parent/'installer'))
from migration import connection, write_region
from flash_layout import V3, validate_image
from release_version import DOOM_VERSION
from payload import firmware_matches_profile

ADDRESS = 0x20000
LIMIT = 0xe0000


def checked_image(directory=None):
    directory = Path(directory) if directory is not None else ROOT/'payload'
    path = directory/'freslest_doom_s3.bin'
    image = path.read_bytes()
    manifest = json.loads((directory/'manifest.json').read_text())
    if len(image)>LIMIT or hashlib.sha256(image).hexdigest()!=manifest['sha256']:
        raise ValueError('Doom dosyası geçersiz.')
    validate_image(image, 'freslest_doom_s3', DOOM_VERSION)
    if not firmware_matches_profile(image,'vga') or b'DOOM_VGA:PRIVATE_320x240' not in image:
        raise ValueError('Doom VGA sürümü eşleşmiyor.')
    return path, image


def image_path(directory=None):
    return checked_image(directory)[0]


def flash_doom(port, baud=460800, directory=None):
    image = checked_image(directory)[1]
    import esptool
    with connection(esptool, port, baud, 'tr') as (esp, layout):
        if layout != V3:
            raise ValueError('A/B v3 gerekli. Eski kart için Freslest_Installer.exe ile geçiş yap.')
        write_region(esptool,esp,ADDRESS,image)
