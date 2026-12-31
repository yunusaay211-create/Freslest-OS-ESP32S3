"""Build the x64 Windows installer from verified local v3 firmware and optionally the viewer."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
from tools.check_windows_archive import check_archive
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'installer'))
from release_version import OS_VERSION


def verify_display_firmware(firmware_root):
    from payload import DISPLAY_MODELS, validated_payload
    root = Path(firmware_root)
    marker = root / 'external-assets-v1'
    if not marker.is_file() or marker.read_text(encoding='ascii').strip() != OS_VERSION:
        raise RuntimeError('Use the asset-free firmware folder staged by tools/stage_release.py')
    allowed = {marker}
    for model in DISPLAY_MODELS:
        files = validated_payload(root, 'en', model, expected_version=OS_VERSION, external_assets=True)
        allowed.add(root / model / 'SHA256.json')
        allowed.update(path for _,path,_,_ in files)
    if {p for p in root.rglob('*') if p.is_file()} != allowed:
        raise RuntimeError('Unexpected files inside installer payload')
    return {str(p.relative_to(root)): hashlib.sha256(p.read_bytes()).hexdigest() for p in allowed}


def main():
    if sys.platform != 'win32':
        raise SystemExit('This build must run on Windows with 64-bit Python 3.11.')
    if sys.version_info[:2] != (3, 11) or platform.architecture()[0] != '64bit':
        raise SystemExit('Use 64-bit Python 3.11.')
    os.chdir(ROOT)
    parser = argparse.ArgumentParser()
    parser.add_argument('--local-firmware', type=Path, help='Verified source-built folder without game data')
    parser.add_argument('--installer-only', action='store_true', help='Skip the optional USB viewer build')
    opts = parser.parse_args()
    firmware = (opts.local_firmware or ROOT/'build/installer/firmware').resolve()
    expected = verify_display_firmware(firmware)
    common = [sys.executable, '-m', 'PyInstaller', '--noconfirm', '--clean', '--onefile', '--windowed', '--noupx']
    subprocess.run(common + ['--name', 'Freslest_Installer', '--collect-all', 'esptool',
                            '--collect-all', 'serial', '--add-data', f'{firmware};firmware',
                            'installer/installer.py'], check=True)
    names = ['Freslest_Installer.exe']
    if not opts.installer_only:
        subprocess.run(common + ['--name', 'Freslest USB Viewer', '--paths', 'viewer',
                                '--collect-all', 'serial', 'viewer/freslest_viewer.py'], check=True)
        names.append('Freslest USB Viewer.exe')
    hashes = {}
    for name in names:
        paths = check_archive(ROOT/'dist'/name)
        if name == 'Freslest_Installer.exe':
            from PyInstaller.archive.readers import CArchiveReader
            archive = CArchiveReader(str(ROOT/'dist'/name))
            packaged = {p[9:]: hashlib.sha256(archive.extract(p)).hexdigest()
                        for p in paths if p.startswith('firmware\\')}
            if packaged != expected or any(p.lower().endswith(('.wad','.mp3','.nes','.fresbak')) for p in paths):
                raise RuntimeError('Unexpected binary or asset in Windows installer')
        data = (ROOT / 'dist' / name).read_bytes()
        pe = int.from_bytes(data[60:64], 'little')
        if data[:2] != b'MZ' or data[pe:pe + 4] != b'PE\0\0':
            raise RuntimeError('Not a Windows PE executable: ' + name)
        if int.from_bytes(data[pe + 4:pe + 6], 'little') != 0x8664:
            raise RuntimeError('Executable is not x64: ' + name)
        if int.from_bytes(data[pe + 92:pe + 94], 'little') != 2:
            raise RuntimeError('Executable is not a Windows GUI application: ' + name)
        hashes[name] = hashlib.sha256(data).hexdigest()
    (ROOT / 'dist/SHA256SUMS.txt').write_text(''.join(f'{sha}  {name}\n' for name, sha in hashes.items()), encoding='utf-8')
    report = {'release': f'Freslest OS {OS_VERSION}', 'build_os': platform.platform(),
              'python': sys.version, 'sha256': hashes,
              'hardware_flash_test': False, 'hardware_viewer_test': False}
    (ROOT / 'dist/BUILD_REPORT.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print('Verified:', ', '.join(names))


if __name__ == '__main__':
    main()
