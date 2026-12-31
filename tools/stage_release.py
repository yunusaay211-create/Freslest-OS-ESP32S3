"""Verify local ESP-IDF builds and stage OTA, USB and the Windows installer.

This tool does not read prebuilt firmware, WAD or audio payload archives.
Run inside the ESP-IDF environment with littlefs-python==0.19.0 installed.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

from local_firmware_release import (ROOT, PROFILES, OS_VERSION, package, require, checksums,
                                    reference_table, verify_profile)
from make_doom_update_zip import (DOOM_PROJECT, OS_PROJECT, DOOM_SLOT_SIZE, checked_image,
                                  _manifest, _write_package)
from make_update_zip import NAMES, make_package
from payload import ITEMS, validated_payload
from board_config import ADDRESS
from release_version import DOOM_VERSION
from flash_layout import V3, identify

GUIDE = """Freslest OS {version} · USB üzerinden güncelleme

Yalnız Freslest A/B v3 kartlar içindir. A/B v2 kartlarda önce
Freslest_Installer.exe içinden yedekli v2 → v3 geçişi yap. Bölüm düzenini
USB veya Wi-Fi güncellemesiyle değiştirme. Gerçek cihaz testi bekliyor.

Bu dış arşivi bilgisayarda çıkar. Yalnız kurulu ekran profiline uygun OS ZIP dosyasını
açmadan FAT16/FAT32 belleğin köküne kopyala. VGA çıkışını sonradan seçtiysen OS
paketini kurulu ilk profile göre seç. Dosyaları ve kayıtları önceden yedekle.

Ekran           OS              Doom
ILI9341         OS41.ZIP        DOOM41.ZIP
ILI9488         OS88.ZIP        DOOM88.ZIP
VGA             OSVGA.ZIP       DOOMVGA.ZIP

Mevcut Freslest A/B v3 kurulumunda UART üzerinden güç ver. Belleği uygun 5 V
VBUS ile native USB/OTG portuna tak. Freslest Update menüsünde OS Update ile
doğru paketi seç ve onayla. Gücü kesme. Başarılı açılışı bekle. Yalnız pasif OS
bölümü yazılır. Yükleme WAD, Doom, kayıtlar, LittleFS veya GPIO ayarını değiştirmez.

Doom için ayrıca gerekirse oyun çıkışına uygun DOOM paketini Doom Update ile seç.
Doom'un tek uygulama bölümü vardır. Kesintide OS üzerinden yeniden yükleme gerekebilir.
Oyun verisi ve ses paketi bu arşivde yoktur. İlk kurulum veya kurtarma için Installer
kullanılır. Mevcut NVS, LittleFS ve kayıtlar korunur.
SHA-256 özeti bütünlük içindir. Kaynağı doğrula. Fiziksel cihaz testleri bekliyor.
"""

LABELS = {'ota_data_initial.bin':'otadata', 'freslest_doom_s3.bin':'doom',
          'freslest_os_s3.bin':'os_a', 'doom_flash.wad':'wad', 'littlefs.bin':'spiffs'}


def verify_slots(table):
    require(identify(table) == V3, 'Expected the complete A/B v3 partition map')
    slots = {}
    for offset in range(0, len(table), 32):
        magic, _, _, address, size, raw, _ = struct.unpack_from('<HBBII16sI', table, offset)
        if magic != 0x50aa:
            break
        label = raw.split(b'\0', 1)[0].decode('ascii')
        require(label not in slots, 'Duplicate partition label')
        slots[label] = (address, size)
    for address, name, size in ITEMS:
        if name in LABELS:
            require(slots.get(LABELS[name]) == (address, size), 'Wrong flash layout for ' + name)
    for label, at in [('fl_board',(ADDRESS,4096)),('os_b',(0x500000,0x400000)),('saves',(0xe00000,0x200000))]:
        require(slots.get(label) == at, 'Wrong flash layout for ' + label)
    return slots


def json_file(path):
    return json.loads(path.read_text(encoding='utf-8'))


def usb_pair(directory, updates, model):
    package_name = NAMES[model]
    suffix = package_name[2:-4]
    doom = checked_image(directory/(DOOM_PROJECT+'.bin'), DOOM_PROJECT, DOOM_SLOT_SIZE, model)
    require(doom[48:80].split(b'\0',1)[0].decode('ascii') == DOOM_VERSION, 'Wrong Doom version')
    bundle = {}
    os_zip = make_package(updates/package_name, directory/(OS_PROJECT+'.bin'), model)
    doom_zip = _write_package(updates/f'DOOM{suffix}.ZIP', [
        ('freslest-doom-update.json',_manifest('doom',doom,model,explicit_display=True)),
        ('firmware/'+DOOM_PROJECT+'.bin',doom)])
    for path, project in ((os_zip, OS_PROJECT), (doom_zip, DOOM_PROJECT)):
        with zipfile.ZipFile(path) as archive:
            require(len(archive.namelist()) == 2 and archive.testzip() is None and
                    archive.read('firmware/'+project+'.bin') == (directory/(project+'.bin')).read_bytes(), 'ZIP mismatch')
        bundle[path.name]=path.read_bytes()
    return bundle


def write_usb(root, bundle):
    bundle = dict(bundle)
    bundle['KURULUM.txt'] = GUIDE.format(version=OS_VERSION).replace('\n','\r\n').encode('utf-8-sig')
    bundle['SHA256SUMS.txt'] = checksums(bundle)
    path = _write_package(root/f'Freslest_OS_{OS_VERSION}_USB_Updates.zip', bundle.items())
    with zipfile.ZipFile(path) as archive:
        require(len(archive.namelist()) == len(bundle) and
                all(archive.read(k)==v for k,v in bundle.items()), 'USB bundle mismatch')
    return path


def stage(build, output):
    require(not os.environ.get('GITHUB_ACTIONS'), 'Run locally')
    require(not output.exists(), f'Output exists: {output}')
    table = reference_table(Path(os.environ['IDF_PATH']))
    slots = verify_slots(table)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root = Path(tmp)/'stage'
        firmware, updates = root/'firmware', root/'updates'
        firmware.mkdir(parents=True)
        (firmware/'external-assets-v1').write_text(OS_VERSION + '\n', encoding='ascii')
        little = Path(tmp)/'littlefs.bin'
        subprocess.run([sys.executable, str(ROOT/'tools/make_filesystem.py'), '--output', str(little)], check=True)
        bundle, verified = {}, {}
        report = dict(version=OS_VERSION, layout=V3, chip='ESP32-S3 N16R8', partitions=slots,
                      profiles={}, hardware_test=False)
        for model, package_name in NAMES.items():
            suffix = package_name[2:-4]
            os_dir, doom_dir = build/('OS-'+suffix), build/('Doom-'+suffix)
            raw = verified[model] = verify_profile(os_dir, model, table)
            flash = json_file(os_dir/'flasher_args.json')
            require(flash['flash_files'].get('0x10000') == 'ota_data_initial.bin', 'Bad OTA data mapping')
            ota = (os_dir/'ota_data_initial.bin').read_bytes()
            require(ota == b'\xff'*slots['otadata'][1], 'Unexpected OTA selection data')
            doom_desc = json_file(doom_dir/'project_description.json')
            require(doom_desc['target']=='esp32s3' and doom_desc['project_name']==DOOM_PROJECT,
                    'Unexpected Doom build target')
            # Doom is an independent project. Its generic idf.py flash offset is
            # not an installation address. Use the verified OS partition table.
            require((doom_dir/'partition_table/partition-table.bin').read_bytes() == table,
                    'Doom partition table differs from OS')
            doom = checked_image(doom_dir/(DOOM_PROJECT+'.bin'), DOOM_PROJECT, DOOM_SLOT_SIZE, model)
            doom_version = doom[48:80].split(b'\0',1)[0].decode('ascii')
            require(doom_version == doom_desc['project_version'] == DOOM_VERSION,
                    f'Expected Doom {DOOM_VERSION} in the descriptor and build metadata')
            files = {'bootloader.bin':raw['bootloader.bin'], 'partition-table.bin':raw['partitions.bin'],
                     'ota_data_initial.bin':ota, OS_PROJECT+'.bin':raw['firmware.bin'],
                     DOOM_PROJECT+'.bin':doom, 'littlefs.bin':little.read_bytes()}
            directory = firmware/model
            directory.mkdir()
            for name, data in files.items():
                (directory/name).write_bytes(data)
            manifest = {'firmware/'+k:hashlib.sha256(v).hexdigest() for k,v in files.items()}
            (directory/'SHA256.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
            payload = validated_payload(firmware, 'en', model, expected_version=OS_VERSION, external_assets=True)
            require(len(payload)==6, 'Expected exactly six files')
            report['profiles'][model] = dict(doom=doom_version, files={
                path.name:dict(address=hex(addr),size=size,sha256=sha) for addr,path,size,sha in payload})
            bundle.update(usb_pair(directory, updates, model))
            print(model, OS_VERSION, len(raw['firmware.bin']), 'Doom', doom_version, len(doom))
        require(set(verified)==set(PROFILES), 'Missing profile')
        package(verified, root/'raw')
        write_usb(root, bundle)
        (root/'BUILD.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        root.rename(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,required=True,help='Directory with OS-41/88/VGA and Doom-41/88/VGA')
    parser.add_argument('--output',type=Path,required=True)
    opts = parser.parse_args()
    stage(opts.build.resolve(), opts.output.resolve())
