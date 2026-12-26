"""Create one OS-only ZIP for the Wi-Fi panel and the native USB updater."""
import argparse
import json
from pathlib import Path
import sys

from make_doom_update_zip import OS_PROJECT, OS_SLOT_SIZE, _manifest, _write_package, checked_image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
from release_version import OS_VERSION

NAMES = {'ili9341': 'OS41.ZIP', 'ili9488': 'OS88.ZIP', 'vga': 'OSVGA.ZIP'}


def profile_for_image(data):
    # VGA builds share their fallback panel with ILI9341. The exact marker,
    # descriptor, image checksum and slot size are checked by checked_image.
    if b'FRESLEST_VIDEO:VGA' in data:
        return 'vga'
    if b'FRESLEST_LCD:ILI9341' in data:
        return 'ili9341'
    if b'FRESLEST_LCD:ILI9488' in data:
        return 'ili9488'
    raise ValueError('OS image has no supported panel marker')


def make_package(output=None, image_path=None, profile=None):
    path = Path(image_path or ROOT/'firmware/freslest_os_s3.bin')
    if profile is None:
        profile = profile_for_image(path.read_bytes())
    image = checked_image(path, OS_PROJECT, OS_SLOT_SIZE, profile)
    manifest = _manifest('os', image, profile, explicit_display=True)
    if json.loads(manifest)['version'] != OS_VERSION:
        raise ValueError('The OS descriptor does not match the installer release')
    output = Path(output or ROOT / 'updates' / NAMES[profile])
    for model, name in NAMES.items():
        if name == output.name.upper() and model != profile:
            raise ValueError('Refusing to put a different profile in ' + name)
    _write_package(output, [('freslest-update.json', manifest),
                            ('firmware/' + OS_PROJECT + '.bin', image)])
    if image_path is None:  # Preserve build_all.py's standalone manifest.
        (ROOT / 'freslest-update.json').write_bytes(manifest)
    return output


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--image', type=Path)
    parser.add_argument('--profile', choices=NAMES)
    args = parser.parse_args()
    print(make_package(args.output, args.image, args.profile))
