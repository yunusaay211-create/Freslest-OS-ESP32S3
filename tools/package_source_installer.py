"""Package an EXE-free installer from checked source and the same v3 profiles."""
import argparse
from pathlib import Path
import sys
import zipfile

from local_firmware_release import ROOT, OS_VERSION, checksums, require
from make_doom_update_zip import _write_package

sys.path.insert(0, str(ROOT))
from build_windows import verify_display_firmware

MODULES = ('board_config', 'board_page', 'episode1', 'flash_layout', 'installer',
           'migration', 'payload', 'release_version', 'sd_audio', 'translations')


def package(directory, output):
    expected = verify_display_firmware(directory)
    parts = {'firmware/'+Path(name).as_posix(): (directory/name).read_bytes() for name in expected}
    require(checksums(parts) == ''.join(
        f'{digest}  firmware/{Path(name).as_posix()}\n' for name, digest in sorted(expected.items())
    ).encode('ascii'), 'Staged firmware changed')
    for module in MODULES:
        path = 'installer/'+module+'.py'
        parts[path] = (ROOT/path).read_bytes()
    parts['Baslat.pyw'] = (ROOT/'installer/Baslat.pyw').read_bytes()
    parts['KURULUM.md'] = (ROOT/'docs'/(OS_VERSION.replace('.','_')+'_TR.md')).read_bytes()
    parts['COPYING'] = (ROOT/'Doom/components/prboom/COPYING').read_bytes()
    parts['THIRD_PARTY.md'] = (ROOT/'THIRD_PARTY.md').read_bytes()
    parts['SHA256SUMS.txt'] = checksums(parts)
    path = _write_package(output, parts.items())
    with zipfile.ZipFile(path) as archive:
        require(len(archive.namelist()) == len(parts) and
                all(archive.read(k) == v for k,v in parts.items()), 'Installer ZIP mismatch')
    return path


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--profiles', type=Path, default=ROOT/'build/installer/firmware')
    parser.add_argument('--output', type=Path, required=True)
    opts = parser.parse_args()
    print(package(opts.profiles, opts.output))
