"""Build a local release-mode timing harness without proprietary game data."""
from pathlib import Path
import argparse
import subprocess
import hashlib
from nes_fixture import build

base = Path(__file__).resolve().parent
out = base/'host_build'/'bench'
out.mkdir(parents=True,exist_ok=True)
core = base.parent/'components/nofrendo/src'
app = base.parent/'freslest/src/freslest'
common = ['-O2','-fwrapv','-fcommon','-fno-strict-aliasing','-w','-I'+str(core)]
objects = []
for i, p in enumerate(sorted(core.rglob('*.c'))):
    obj = out/f'{i}.o'
    subprocess.run(['gcc','-std=gnu17',*common,'-c',p,'-o',obj],check=True)
    objects.append(obj)
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--baseline', help='Git revision of the 1.5.5 NES port to compare')
args = parser.parse_args()
rom = build(out/'diag.nes')
print("ROM SHA256", hashlib.sha256(Path(rom).read_bytes()).hexdigest(), flush=True)

def bench(name, src, widths):
    binary = out/name
    subprocess.run(['g++','-std=c++17',*common,'-I'+str(base/'stubs'),'-I'+str(app),
                    src/'nes_core.cpp',src/'nes_audio.cpp',base/'mock_audio.cpp',
                    base/'bench_nes.cpp',*objects,'-lm','-pthread','-o',binary],check=True)
    for width in widths:
        print(name, flush=True)
        subprocess.run([binary,rom,str(width)],check=True)

if args.baseline:
    root = base.parents[1]
    revision = subprocess.check_output(['git','rev-parse','--verify','--end-of-options',
            args.baseline+'^{commit}'],cwd=root,text=True).strip()
    print('Base revision',revision,flush=True)
    before = out/'source'
    before.mkdir(exist_ok=True)
    for name in ('nes_core.cpp','nes_audio.cpp'):
        data = subprocess.check_output(['git','show',revision+':'+(app/name).relative_to(root).as_posix()],cwd=root)
        (before/name).write_bytes(data)
    # 1.5.5 used the 480x320 client for all profiles.
    bench('baseline', before, [480])
bench('current', app, [480,320])
