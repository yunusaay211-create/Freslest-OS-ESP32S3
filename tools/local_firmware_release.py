"""Build all three OS profiles locally. No network access or automatic publishing."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

from make_doom_update_zip import LAYOUT, OS_PROJECT, OS_SLOT_SIZE, checked_image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
from release_version import OS_VERSION

PROFILES = {'vga': ('vga', 9341), 'ili9341': ('lcd', 9341), 'ili9488': ('lcd', 9488)}
IMAGES = {
    'bootloader.bin': (0, 'bootloader/bootloader.bin'),
    'partitions.bin': (0x8000, 'partition_table/partition-table.bin'),
    'firmware.bin': (0x100000, OS_PROJECT + '.bin'),
}
ARCHIVE = f'Freslest_OS_{OS_VERSION}_ESP32-S3_N16R8.zip'
GUIDE = f"""Freslest OS {OS_VERSION} • ESP32-S3 N16R8 • ESP-IDF 5.4.4
VGA 640×480, ILI9341 320×240 veya ILI9488 480×320 klasörünü seç.
Her klasörde aynı derlemenin ham dosyaları ve SHA-256 özetleri var.
Bootloader 0x000000, bölüm tablosu 0x008000, OS A 0x100000.
0x010000 OTA seçim verilerine ayrılmıştır. OS imajını buraya yazma.
16 MiB Flash, 8 MiB Octal PSRAM, Freslest A/B v3.
A/B v2 cihazlara bu BIN dosyalarını yazma. Geçiş için Freslest_Installer.exe
içindeki v2 → v3 işleminde tam yedek al. NVS, LittleFS ve kayıtlar yerinde kalır.
Yeni kart için tam kurucuyu kullan. USB ve Wi-Fi güncellemesi yalnız aynı
düzende çalışır. Fiziksel kart testi bekliyor.
"""


def require(ok, message):
    if not ok:
        raise ValueError(message)


def validate_config(project, sdk, flash):
    require(project['project_name'] == OS_PROJECT and project['project_version'] == OS_VERSION,
            'OS name/version differs from installer')
    require(project['target'] == sdk['IDF_TARGET'] == flash['extra_esptool_args']['chip'] == 'esp32s3',
            'ESP32-S3 required')
    require(sdk['SPIRAM'] and sdk['SPIRAM_MODE_OCT'] and sdk['ESPTOOLPY_FLASHSIZE'] == '16MB',
            'Expected 16 MB flash and octal PSRAM')
    require(flash['flash_settings'] == dict(flash_mode='dio', flash_freq='80m', flash_size='16MB'),
            'Wrong flash settings')
    files = {int(offset, 0): name for offset, name in flash['flash_files'].items()}
    require(all(files.get(offset) == path for offset, path in IMAGES.values()),
            'Unexpected flash offset or file')


def verify_profile(directory, profile, table):
    from esptool.bin_image import ESP32S3FirmwareImage

    validate_config(*(json.loads((directory / name).read_text(encoding='utf-8'))
                      for name in ('project_description.json', 'config/sdkconfig.json', 'flasher_args.json')))
    app = checked_image(directory / IMAGES['firmware.bin'][1], OS_PROJECT, OS_SLOT_SIZE, profile)
    require(app[48:80].split(b'\0')[0] == OS_VERSION.encode('ascii'), 'Wrong OS version')
    require(app[144:176].split(b'\0')[0] == b'v5.4.4', 'Expected ESP-IDF v5.4.4')
    boot = (directory / IMAGES['bootloader.bin'][1]).read_bytes()
    require(32 < len(boot) <= 0x8000 and boot[:1] == b'\xe9' and boot[2:4] == app[2:4] == b'\x02\x4f',
            'Incorrect bootloader or flash header')
    image = ESP32S3FirmwareImage(io.BytesIO(boot))
    require(image.chip_id == 9 and image.append_digest and image.data_length + 32 == len(boot)
            and image.stored_digest == image.calc_digest and image.checksum == image.calculate_checksum(),
            'Invalid ESP32-S3 bootloader')
    parts = (directory / IMAGES['partitions.bin'][1]).read_bytes()
    require(parts == table and 0 < len(parts) <= 0x1000, 'Partition table differs from OS/partitions.csv')
    return {'firmware.bin': app, 'bootloader.bin': boot, 'partitions.bin': parts}


def checksums(files):
    return ''.join(f'{hashlib.sha256(data).hexdigest()}  {path}\n'
                   for path, data in sorted(files.items())).encode('ascii')


def package(verified, destination):
    require(set(verified) == set(PROFILES), 'All display profiles required')
    for profile, files in verified.items():
        require(set(files) == set(IMAGES) and all(files.values()), f'Incomplete set for {profile}')
        for name in ('bootloader.bin', 'partitions.bin'):
            require(files[name] == verified['vga'][name], f'Inconsistent {name}')
    require(len({files['firmware.bin'] for files in verified.values()}) == 3, 'Duplicate OS images')
    require(not destination.exists(), f'Output exists: {destination}')
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        stage = Path(tmp) / 'release'
        stage.mkdir()
        # The unqualified Release asset is VGA. Inside each folder the name is firmware.bin.
        assets = dict(verified['vga'])
        for lcd in ('ili9341', 'ili9488'):
            assets[f'firmware-{lcd}.bin'] = verified[lcd]['firmware.bin']
        manifest = {'version': OS_VERSION, 'idf': 'v5.4.4', 'target': 'esp32s3', 'board': 'N16R8',
                    'layout': LAYOUT, 'offsets': {k: hex(v[0]) for k, v in IMAGES.items()},
                    'profiles': list(PROFILES)}
        members = {'OKU-BENI.txt': GUIDE.encode('utf-8'),
                   'manifest.json': (json.dumps(manifest, indent=2) + '\n').encode('ascii')}
        for profile, files in verified.items():
            members.update({f'{profile}/{name}': data for name, data in files.items()})
            members[f'{profile}/SHA256SUMS.txt'] = checksums(files)
        path = stage / ARCHIVE
        with zipfile.ZipFile(path, 'w') as archive:
            for name, data in sorted(members.items()):
                archive.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        with zipfile.ZipFile(path) as archive:
            require(archive.namelist() == sorted(members)
                    and all(archive.read(k) == v for k, v in members.items()), 'Archive readback mismatch')
        assets[ARCHIVE] = path.read_bytes()
        assets['SHA256SUMS.txt'] = checksums(assets)
        for name, data in assets.items():
            (stage / name).write_bytes(data)
            require((stage / name).read_bytes() == data, f'Write failed: {name}')
        stage.rename(destination)


def reference_table(idf):
    return subprocess.check_output([sys.executable, str(idf / 'components/partition_table/gen_esp32part.py'),
                                    '--quiet', '--flash-size', '16MB', str(ROOT / 'OS/partitions.csv')])


def build(destination):
    if os.environ.get('GITHUB_ACTIONS'):
        raise SystemExit('Firmware builds must run locally')
    require(not destination.exists(), f'Output exists: {destination}')
    idf = Path(os.environ.get('IDF_PATH', ''))
    tool = idf / 'tools/idf.py'
    require(tool.is_file(), 'Activate ESP-IDF 5.4.4 first')
    table = reference_table(idf)
    base = ROOT / 'build/local-os'
    verified = {}
    for profile, (output, model) in PROFILES.items():
        build_dir = base / profile
        build_dir.mkdir(parents=True, exist_ok=True)
        config = build_dir / 'sdkconfig'
        if (ROOT / 'OS/sdkconfig').exists():
            shutil.copyfile(ROOT / 'OS/sdkconfig', config)
        log = build_dir / f'{profile}.log'
        with log.open('w', encoding='utf-8') as stream:
            result = subprocess.run([sys.executable, str(tool), '-C', str(ROOT / 'OS'), '-B', str(build_dir),
                                     f'-DSDKCONFIG={config}', f'-DFRESLEST_VGA_PROFILE={output}', f'-DFRESLEST_LCD_MODEL={model}', 'build'],
                                    env=dict(os.environ, IDF_COMPONENT_MANAGER='0', IDF_TARGET='esp32s3'),
                                    stdout=stream, stderr=subprocess.STDOUT)
        if result.returncode:
            with log.open(encoding='utf-8', errors='replace') as lines:
                errors = [s.strip() for s in lines if re.search(
                    r'error:|CMake Error|FAILED:|undefined reference|overflowed|does not fit', s)]
            raise SystemExit('\n'.join(errors[:12] + [f'{profile} build failed. See {log}']))
        verified[profile] = verify_profile(build_dir, profile, table)
        print(f"{profile} OK, {OS_SLOT_SIZE - len(verified[profile]['firmware.bin'])} bytes free")
    package(verified, destination)
    print(f'Local release files ready in {destination}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'dist' / OS_VERSION)
    build(parser.parse_args().output.resolve())
