"""Bundle the locally built x64 v3 installer and the six matching USB packages."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import zipfile

from check_windows_archive import check_archive
from local_firmware_release import ROOT, PROFILES, OS_VERSION, checksums, require
from make_doom_update_zip import _write_package
from repack_doom_installer import read_archive, require_v3_template
from stage_release import usb_pair, write_usb

sys.path.insert(0, str(ROOT))
from build_windows import verify_display_firmware

INSTALLER = 'Freslest_Installer.exe'
VIEWER = 'Freslest USB Viewer.exe'


def checked_windows(source, profiles):
    build = json.loads((source/'BUILD_REPORT.json').read_text(encoding='utf-8'))
    require(build['release'] == f'Freslest OS {OS_VERSION}', 'Wrong Windows build')
    require(set(build['sha256']) in ({INSTALLER}, {INSTALLER, VIEWER}), 'Unexpected Windows files')
    files = {}
    for name, digest in build['sha256'].items():
        path = source/name
        files[name] = path.read_bytes()
        require(hashlib.sha256(files[name]).hexdigest() == digest, 'Windows build changed')
        paths = check_archive(path)
        require(not any(p.lower().endswith(('.wad', '.nes', '.mp3', '.fresbak')) or
                        p.lower().startswith('audio_pack\\') for p in paths), 'Private asset in EXE')
    expected = verify_display_firmware(profiles)
    entries = {item.name: item for item in read_archive(source/INSTALLER)[3]}
    require_v3_template(entries)
    received = {name[9:].replace('\\', '/'): hashlib.sha256(item.unpack()).hexdigest()
                for name, item in entries.items() if name.startswith('firmware\\')}
    require(received == {Path(k).as_posix(): v for k,v in expected.items()},
            'The installer does not contain these exact staged profiles')
    return files


def reuse_verified_doom(updates, previous):
    with zipfile.ZipFile(previous) as old:
        for name in updates:
            if not name.startswith('DOOM'):
                continue
            raw = old.read(name)
            with zipfile.ZipFile(io.BytesIO(raw)) as prior, zipfile.ZipFile(io.BytesIO(updates[name])) as fresh:
                require(sorted(prior.namelist()) == sorted(fresh.namelist()) and
                        all(prior.read(k) == fresh.read(k) for k in fresh.namelist()),
                        'Doom package differs from the verified v3 build: ' + name)
            updates[name] = raw


def pack(source, profiles, output, previous_usb=None):
    files = checked_windows(source, profiles)
    files['KURULUM.md'] = (ROOT/'docs'/(OS_VERSION.replace('.','_')+'_TR.md')).read_bytes()
    files['THIRD_PARTY.md'] = (ROOT/'THIRD_PARTY.md').read_bytes()
    files['COPYING'] = (ROOT/'Doom/components/prboom/COPYING').read_bytes()
    files['SHA256SUMS.txt'] = checksums(files)
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        root = Path(temp)
        updates = {}
        for profile in PROFILES:
            updates.update(usb_pair(profiles/profile, root, profile))
        if previous_usb:
            reuse_verified_doom(updates, previous_usb)
        usb = write_usb(root, updates)
        bundle = _write_package(root/f'Freslest_OS_{OS_VERSION}_Windows.zip', files.items())
        with zipfile.ZipFile(bundle) as archive:
            require(set(archive.namelist()) == set(files) and
                    all(archive.read(k) == v for k, v in files.items()), 'Windows bundle mismatch')
        for path in (usb, bundle):
            final = path.replace(output/path.name)
            print(final.name, final.stat().st_size, hashlib.sha256(final.read_bytes()).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT/'dist', help='Output of build_windows.py')
    parser.add_argument('--profiles', type=Path, default=ROOT/'build/installer/firmware')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--reuse-doom-updates', type=Path, metavar='USB_RELEASE.zip',
                        help='Reuse only identical, verified v3 Doom packages')
    args = parser.parse_args()
    pack(args.source, args.profiles, args.output, args.reuse_doom_updates)
