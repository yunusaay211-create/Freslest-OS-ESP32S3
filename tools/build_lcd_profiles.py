"""Build both LCD variants and the VGA preset from source, then stage verified installer payloads.

Run in an ESP-IDF v5.4.4 environment: python tools/build_lcd_profiles.py
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def preserved_doom(update_bundle):
    from make_doom_update_zip import DOOM_PROJECT, _manifest

    filenames = {'ili9488': 'DOOM88.ZIP', 'ili9341': 'DOOM41.ZIP', 'vga': 'DOOMVGA.ZIP'}
    binary_path = 'firmware/' + DOOM_PROJECT + '.bin'
    images = {}
    with zipfile.ZipFile(update_bundle) as bundle:
        for profile, filename in filenames.items():
            with zipfile.ZipFile(io.BytesIO(bundle.read(filename))) as update:
                manifest = json.loads(update.read('freslest-doom-update.json'))
                image = update.read(binary_path)
                if manifest != json.loads(_manifest('doom', image, profile, explicit_display=True)):
                    raise ValueError('Incorrect Doom profile or digest: ' + filename)
                images[profile] = image
    return images


def build(doom_updates=None):
    idf = Path(os.environ.get('IDF_PATH', '')) / 'tools/idf.py'
    if not idf.is_file():
        raise SystemExit('Run in an ESP-IDF v5.4.4 environment; all LCD/VGA profiles require a source build.')
    if os.environ.get('GITHUB_ACTIONS'):
        raise SystemExit('Build locally with ESP-IDF 5.4.4')
    firmware = ROOT / 'build' / 'installer' / 'firmware'
    firmware.mkdir(parents=True,exist_ok=True)
    sys.path.insert(0, str(ROOT / 'installer'))
    from payload import ITEMS, validated_payload, firmware_matches_profile
    from release_version import OS_VERSION
    (firmware/'external-assets-v1').write_text(OS_VERSION+'\n',encoding='ascii')
    previous = preserved_doom(doom_updates) if doom_updates else {}
    for profile,model,video in (('ili9488',9488,'lcd'),('ili9341',9341,'lcd'),('vga',9341,'vga')):
        builds = {}
        for project in (('OS',) if previous else ('OS', 'Doom')):
            directory = ROOT / project
            # Stage each completed profile before switching the CMake define.
            # The same build tree reuses unchanged SDK/Arduino dependencies.
            output = directory / 'build-lcd'
            subprocess.run([sys.executable, str(idf), '-B', str(output),
                            f'-DFRESLEST_LCD_MODEL={model}', f'-DFRESLEST_VGA_PROFILE={video}', 'build'], cwd=directory,
                           env={**os.environ, 'IDF_COMPONENT_MANAGER':'0', 'IDF_TARGET':'esp32s3'}, check=True)
            builds[project] = output
        with tempfile.TemporaryDirectory(dir=firmware.parent) as temp:
            stage = Path(temp)
            little = stage / 'littlefs.bin'
            subprocess.run([sys.executable, str(ROOT/'tools/make_filesystem.py'), '--output', str(little)], check=True)
            sources = {
                'littlefs.bin': little,
                'bootloader.bin': builds['OS'] / 'bootloader/bootloader.bin',
                'partition-table.bin': builds['OS'] / 'partition_table/partition-table.bin',
                'ota_data_initial.bin': builds['OS'] / 'ota_data_initial.bin',
                'freslest_os_s3.bin': builds['OS'] / 'freslest_os_s3.bin',
            }
            if previous:
                from make_doom_update_zip import DOOM_PROJECT, DOOM_SLOT_SIZE, checked_image
                doom_path = stage / 'freslest_doom_s3.bin'
                doom_path.write_bytes(previous[profile])
                checked_image(doom_path, DOOM_PROJECT, DOOM_SLOT_SIZE, profile)
            else:
                doom_path = builds['Doom'] / 'freslest_doom_s3.bin'
            sources['freslest_doom_s3.bin'] = doom_path
            manifest = {}
            for _, name, limit in ITEMS:
                if name == 'doom_flash.wad':
                    continue
                source = sources[name]
                data = source.read_bytes()
                if not data or len(data) > limit:
                    raise ValueError(f'{profile}: {name} does not fit its partition')
                if name in ('freslest_os_s3.bin', 'freslest_doom_s3.bin'):
                    if not firmware_matches_profile(data,profile):
                        raise ValueError(f'{profile}: firmware has the wrong LCD profile: {name}')
                if name == 'freslest_os_s3.bin' and data[0x30:0x50].split(b'\0',1)[0].decode('ascii') != OS_VERSION:
                    raise ValueError(f'{profile}: compiled OS version differs from installer release')
                if source != stage / name:
                    shutil.copyfile(source, stage / name)
                manifest['firmware/' + name] = hashlib.sha256(data).hexdigest()
            (stage / 'SHA256.json').write_text(json.dumps(manifest, indent=2) + '\n')
            shutil.copytree(stage, firmware / profile, dirs_exist_ok=True)
        validated_payload(firmware, 'en', profile, expected_version=OS_VERSION, external_assets=True)
        print(f'Built and verified {profile}: OS, Doom and six asset-free installer segments.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reuse-doom-updates', type=Path, metavar='USB_RELEASE.zip',
                        help='Reuse all three original Doom binaries from the previous release')
    build(parser.parse_args().reuse_doom_updates)
