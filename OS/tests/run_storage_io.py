"""Use only fresh private temporary directories for the host benchmarks."""
import hashlib,subprocess,tempfile
from pathlib import Path
src=Path(__file__).resolve().parent
app=src.parent/'freslest/src/freslest'
with tempfile.TemporaryDirectory() as td:
    binary=Path(td)/'test'
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-g','-fsanitize=address,undefined','-I'+str(app),src/'test_storage_io.cpp',app/'file_browser.cpp','-Wl,--wrap=write,--wrap=fsync','-o',binary],check=True)
    failed=[]
    for case in ('lfn','faults','bench'):
        with tempfile.TemporaryDirectory(dir=td) as mount:
            r=subprocess.run([binary,case],cwd=mount)
            if r.returncode:
                failed.append(case)
                continue
            if case=='bench':
                for size in (1,16):
                    digests=[]
                    for folder in ('internal','usb'):
                        p=Path(mount)/folder/f'seq{size}.bin'
                        assert p.stat().st_size==size*1024*1024
                        with p.open('rb') as f:digests.append(hashlib.file_digest(f,'sha256').hexdigest())
                    assert digests[0]==digests[1]
                    print('PASS',size,'MiB SHA-256',digests[0])
    assert not failed,failed
