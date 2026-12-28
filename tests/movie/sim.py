"""Run on Linux with a five-second FSV1 fixture from storage.py."""
from pathlib import Path
import os,sys,tempfile,subprocess
test=Path(__file__).resolve().parent
root=test.parents[1]/'OS'
src=root/'freslest/src/freslest'
jpg=root/'components/TJpgDecoder/src'
cpp=(test/'sim.cpp.in').read_text()
for name,key in [('movie_audio.h','@AUDIO@'),('movie.cpp','@PLAYER@')]:
    cpp=cpp.replace(key,'\n'.join(line for line in (src/name).read_text().splitlines() if not line.startswith('#')))
with tempfile.TemporaryDirectory() as temp:
    p=Path(temp)
    (p/'test.cpp').write_text(cpp)
    flags=['-O1','-fno-pie','-fsanitize=address','-I'+str(jpg),'-I'+str(src)]
    subprocess.run(['gcc',*flags,'-c',jpg/'tjpgd.c','-o',p/'tj.o'],check=True)
    subprocess.run(['g++','-std=c++17','-pthread','-no-pie',*flags,p/'test.cpp',p/'tj.o','-o',p/'sim'],check=True)
    clip=Path(sys.argv[1]).resolve()
    data=clip.read_bytes()
    clips=[]
    for i,damaged in enumerate((data[:7],data[:40],data[:20]+b'\xff'*4+data[24:120],data[:24]+b'XXXX'+data[28:],data+b'EXTRA',data[:16]+b'\xff'*4+data[20:])):
        bad=p/f'bad{i}.fsv'
        bad.write_bytes(damaged)
        clips.append(bad)
    subprocess.run([p/'sim',clip,*clips],timeout=55,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0:abort_on_error=1'),check=True)
