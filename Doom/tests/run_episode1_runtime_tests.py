"""Headless 32-bit PrBoom and flash-save integration. Requires an owner-supplied IWAD."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = Path(__file__).parent.resolve() / 'episode1_host'
sys.path.insert(0, str(ROOT / 'installer'))
from episode1 import read_owned, digest, OLD_SHA256


def run(root, wad, work, saves=None, legacy=False):
    doom = root / 'Doom'
    components = doom / 'components'
    pr = components / 'prboom'
    port = components / 'prboom-esp32-compat'
    shared = root / 'shared_components'
    includes = [HOST, doom/'tests/stubs', doom/'main', doom/'main/compat', pr/'include', port/'include',
                components/'prboom-wad-tables/include', shared/'freslest_hid/include',
                shared/'freslest_video/include', components/'freslest_video/include', pr]
    # The harness includes d_main.c to use its original static startup function.
    sources = [f for f in sorted(pr.glob('*.c')) if f.name != 'd_main.c']
    sources.extend([port/'freslest_save.c', *sorted((components/'prboom-wad-tables').glob('*.c')),
                    HOST/'headless.c'])
    exe = work / ('previous' if legacy else 'current')
    command = [*shlex.split(os.environ.get('CC32','gcc')), '-m32', '-std=gnu17', '-g', '-O0', '-fcommon',
               '-fwrapv', '-fno-strict-aliasing', '-fno-pie', '-no-pie', '-ffunction-sections',
               '-fdata-sections', '-Wl,--gc-sections', '-fsanitize=address', '-fno-omit-frame-pointer',
               '-include', 'compat.h', '-DHAVE_CONFIG_H', '-DESP_PLATFORM']
    if legacy:
        command.append('-DLEGACY_EXPORT')
    subprocess.run([*command, *('-I'+str(p) for p in includes), *sources, '-lm', '-o', exe],
                   cwd=work, check=True)
    subprocess.run([*shlex.split(os.environ.get('RUN32','')), exe, wad, *([saves] if saves else [])],
                   cwd=work, check=True, timeout=180, env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0:halt_on_error=1'})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='Private matching v2 or v3 flash WAD')
    parser.add_argument('--legacy-root', type=Path, help='Optional OS 1.6.5 source checkout for actual save interchange')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as name:
        work = Path(name)
        wad = work / 'episode1.wad'
        wad.write_bytes(read_owned(args.source))
        saves = None
        if args.legacy_root:
            if digest(args.source.read_bytes()) != OLD_SHA256:
                parser.error('A matching v2 WAD is required for the legacy test')
            saves = work / 'private-saves'
            run(args.legacy_root.resolve(), args.source.resolve(), work, saves, True)
        run(ROOT, wad, work, saves)
