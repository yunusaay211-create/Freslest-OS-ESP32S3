"""Checked v2 migration. Only full setup can change the map or the GPIO record."""
import hashlib
import io
import os
from pathlib import Path
import tempfile
from contextlib import contextmanager
from types import SimpleNamespace
import zlib

from episode1 import OLD_SIZE, E1_SIZE, E1_SHA256, compact, digest, read_owned
from flash_layout import BLANK, V2, V3, FLASH_BYTES, TABLE, USER_DATA, WAD_V2, WAD_V3, identify
from translations import translate

MAGIC = b'FRESBAK\x01'
BACKUP_BYTES = len(MAGIC) + 6 + FLASH_BYTES + 32
MODES = ('install', 'migrate', 'backup', 'restore', 'resume')


def read_exact(esp, start, length):
    data = esp.read_flash(start, length)
    if len(data) != length:
        raise IOError('Incomplete flash read / Eksik Flash okuması')
    return data


def board_id(esp):
    mac = bytes(esp.read_mac())
    if len(mac) != 6 or mac in (bytes(6), b'\xff'*6):
        raise ValueError('Invalid board identity / Kart kimliği geçersiz')
    return mac


@contextmanager
def connection(esptool, port, baud, language='en'):
    """Keep the one checked S3 stub alive. Never reconnect midway on a different board."""
    if esptool.__version__ != '4.11.0':
        raise RuntimeError('esptool 4.11.0 required')
    esp = esptool.detect_chip(port=port)
    try:
        if esp.CHIP_NAME != 'ESP32-S3' or esp.secure_download_mode:
            raise RuntimeError(translate('bad_chip', language, chip=esp.CHIP_NAME))
        if esp.get_secure_boot_enabled() or esp.get_flash_encryption_enabled():
            raise RuntimeError(translate('locked_board', language))
        if not esp.IS_STUB:
            esp.flash_spi_attach(0)
        size = esptool.detect_flash_size(esp)
        if size != '16MB':
            raise RuntimeError(translate('bad_flash', language, size=size or '?'))
        if not esp.IS_STUB:
            esp = esp.run_stub()
        if not esp.IS_STUB:
            raise RuntimeError('ESP32-S3 stub required')
        esp.WRITE_FLASH_ATTEMPTS = 1
        if baud != 115200:
            esp.change_baud(baud)
        esp.flash_set_parameters(FLASH_BYTES)
        layout = identify(read_exact(esp, TABLE, 4096))
        if layout == BLANK:
            # A missing table alone can also mean an interrupted update.
            if esp.flash_md5sum(0, FLASH_BYTES) != hashlib.md5(b'\xff'*FLASH_BYTES).hexdigest():
                raise RuntimeError(translate('partial_board', language))
        print(f'{port} / {esp.CHIP_NAME} / {size} / {layout}')
        yield esp, layout
        esp.hard_reset()
    finally:
        esp._port.close()


def load_backup(path, mac):
    with open(path, 'rb') as f:
        data = f.read(BACKUP_BYTES+1)
    if (len(data) != BACKUP_BYTES or not data.startswith(MAGIC+mac) or
            hashlib.sha256(data[:-32]).digest() != data[-32:]):
        raise ValueError('Wrong board or damaged backup / Yedek bozuk veya başka karta ait')
    image = data[len(MAGIC)+6:-32]
    if identify(image[TABLE:TABLE+4096]) not in (V2, V3):
        raise ValueError('Unsupported backup / Yedek düzeni desteklenmiyor')
    return image


def snapshot(esp, layout, mac, folder):
    if layout not in (V2, V3) or not folder or not Path(folder).is_dir():
        raise ValueError('Backup folder and a known layout required / Tanınan düzen ve yedek klasörü gerekli')
    print('Reading 16 MiB / 16 MiB okunuyor')
    # Split the serial read to bound memory and give progress on slow COM ports.
    chunks = []
    for pos in range(0, FLASH_BYTES, 0x100000):
        chunks.append(read_exact(esp, pos, 0x100000))
        print(f'{len(chunks)}/16 MiB')
    image = b''.join(chunks)
    if (identify(image[TABLE:TABLE+4096]) != layout or board_id(esp) != mac or
            esp.flash_md5sum(0, FLASH_BYTES) != hashlib.md5(image).hexdigest()):
        raise RuntimeError('Board or partition map changed / Kart veya bölüm tablosu değişti')
    payload = MAGIC + mac + image
    with tempfile.NamedTemporaryFile(dir=folder, prefix='Freslest-'+layout[-2:]+'-', suffix='.part',
                                     delete=False) as out:
        path = Path(out.name)
        out.write(payload)
        out.write(hashlib.sha256(payload).digest())
        out.flush()
        os.fsync(out.fileno())
    # No write to the board before a complete, verified file exists on disk.
    dest = path.with_suffix('.fresbak')
    if dest.exists():
        raise FileExistsError(dest)
    path.rename(dest)
    if load_backup(dest, mac) != image:
        raise IOError('Backup verification failed / Yedek doğrulanamadı')
    print('Verified private backup / Özel yedek doğrulandı', dest)
    return image, dest


def write_region(esptool, esp, address, data):
    if not data or address < 0 or address % 4096 or address+len(data) > FLASH_BYTES:
        raise ValueError('Invalid flash range')
    # Pinned esptool 4.11.0 API. The CLI would reconnect or upload the stub again.
    stream = io.BytesIO(data)
    stream.name = f'0x{address:x}.bin'
    args = SimpleNamespace(addr_filename=[(address, stream)], no_stub=False, force=False,
                           compress=True, no_compress=False, encrypt=False, encrypt_files=None,
                           ignore_flash_encryption_efuse_setting=False, erase_all=False,
                           flash_mode='keep', flash_freq='keep', flash_size='keep')
    esptool.cmds.write_flash(esp, args)
    if esp.flash_md5sum(address, len(data)) != hashlib.md5(data).hexdigest():
        raise IOError(f'Flash verification failed / Flash doğrulaması başarısız 0x{address:x}')


def frozen_payload(payload, record):
    """Freeze and recheck all selected bytes before opening a port."""
    result = {}
    for address, path, length, checksum in payload:
        data = read_owned(path) if address == WAD_V3 else path.read_bytes()
        if address in result or len(data) != length or digest(data) != checksum:
            raise ValueError('Changed firmware / Firmware değişti')
        result[address] = data
    if (len(record) != 48 or record[:6] != b'FLGP\x01\x30' or
            zlib.crc32(record[:-4]) != int.from_bytes(record[-4:], 'little')):
        raise ValueError('GPIO record / GPIO kaydı')
    result[0x12000] = record
    return result


def migration_wad(image):
    if identify(image[TABLE:TABLE+4096]) != V2:
        raise ValueError('Use the original A/B v2 backup / İlk A/B v2 yedeğini kullan')
    return compact(image[WAD_V2:WAD_V2+OLD_SIZE])[0]


def execute(esptool, port, baud, language, mode, files, folder=None, source=None):
    if mode not in MODES:
        raise ValueError('Unknown setup operation')
    with connection(esptool, port, baud, language) as (esp, layout):
        mac = board_id(esp)
        if mode == 'install' and layout == V2:
            raise ValueError(translate('need_migration', language))
        if mode in ('migrate','resume') and layout != V2:
            raise ValueError(translate('need_v2', language))
        if mode in ('restore','backup') and layout == BLANK:
            raise ValueError(translate('no_data', language))
        old = load_backup(source, mac) if mode in ('restore', 'resume') else None
        backup = None
        if mode != 'install':
            current, backup = snapshot(esp, layout, mac, folder)
            if mode == 'backup':
                return backup, False
            if mode == 'restore':
                for start, n in USER_DATA:
                    if current[start:start+n] != old[start:start+n]:
                        write_region(esptool, esp, start, old[start:start+n])
                        if read_exact(esp, start, n) != old[start:start+n]:
                            raise IOError(translate('restore_failed', language))
                return backup, False

        writes = dict(files)
        allowed = {0:0x8000, TABLE:0x1000, 0x10000:0x2000, 0x12000:48,
                   0x20000:0xe0000, 0x100000:0x400000, 0xdb0000:0x50000}
        if (set(writes)-{WAD_V3} != set(allowed) or any(not 0 < len(writes[a]) <= n for a,n in allowed.items())
                or identify(writes[TABLE]) != V3 or writes[0x10000] != b'\xff'*8192):
            raise ValueError('Incomplete A/B v3 package / Eksik A/B v3 paketi')
        if layout != BLANK:
            del writes[0xdb0000]  # Existing LittleFS must survive, even when migrating.
        if layout == V3:
            # The exact table was verified. Avoid erasing this boot-critical sector on repair.
            del writes[TABLE]
        if mode == 'resume':
            writes[WAD_V3] = migration_wad(old)
        elif mode == 'migrate' and WAD_V3 not in writes:
            writes[WAD_V3] = migration_wad(current)
        if WAD_V3 in writes and digest(writes[WAD_V3]) != E1_SHA256:
            raise ValueError('Invalid Episode 1 data')
        has_wad = WAD_V3 in writes or (layout == V3 and
                    digest(read_exact(esp, WAD_V3, E1_SIZE)) == E1_SHA256)
        if board_id(esp) != mac or identify(read_exact(esp, TABLE, 4096)) != layout:
            raise RuntimeError(translate('partial_board', language))
        if layout == V2:
            # This region contains only the old WAD. Clear remnants inside the
            # expanded slots, the new WAD and the reserved gap, never LittleFS.
            esp.erase_region(WAD_V2, 0xdb0000-WAD_V2)
        # Write payload first, then boot selection. Commit the new table last.
        # This is not power-loss atomic. Retain the pre-migration backup.
        for start in (WAD_V3, 0xdb0000, 0x20000, 0x100000, 0x12000, 0x10000, 0, TABLE):
            if start in writes:
                write_region(esptool, esp, start, writes[start])
        if identify(read_exact(esp,TABLE,4096)) != V3:
            raise IOError(translate('partial_board', language))
        if layout == V2:
            for start,n in USER_DATA:
                if read_exact(esp, start, n) != current[start:start+n]:
                    raise IOError(translate('restore_failed', language))
        return backup, has_wad
