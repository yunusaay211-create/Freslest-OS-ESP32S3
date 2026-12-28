"""Run the pinned IDF FatFs sources on two isolated in-memory block fixtures."""
from pathlib import Path
import tempfile,subprocess,os
root=Path(__file__).resolve().parents[1]
src=Path(os.environ['IDF_PATH'])/'components/fatfs/src'
with tempfile.TemporaryDirectory() as out:
    work=Path(out)
    config=[]
    for line in (root/'sdkconfig').read_text().splitlines():
        if line.startswith(('CONFIG_FATFS_','CONFIG_WL_SECTOR_SIZE=')):
            name,val=line.split('=',1)
            config.append('#define '+name+' '+('1' if val=='y' else val))
    (work/'sdkconfig.h').write_text('\n'.join(config)+'\n')
    (work/'freertos').mkdir()
    for header in ['FreeRTOS.h','semphr.h']:
        (work/'freertos'/header).write_text('#pragma once\n')
    binary=work/'fatfs'
    subprocess.run(['gcc','-std=gnu17','-pthread','-fsanitize=address,undefined','-fno-sanitize-recover=all',
        '-I'+str(work),'-I'+str(src),src/'ff.c',src/'ffunicode.c',root/'tests/test_fatfs_memory.c','-o',binary],check=True)
    subprocess.run([binary],cwd=work,check=True)
