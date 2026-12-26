"""Generate original test patterns with ffmpeg, run the firmware's decoder under sanitizers."""
from pathlib import Path
import argparse,tempfile,subprocess
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--example",type=Path,help="Generate and check the silent example AVI")
example=parser.parse_args().example
base=Path(__file__).resolve().parent
os=base.parent
app=os/'freslest/src/freslest'
tiny=os/'components/TJpgDecoder/src'
flags=['-O1','-g','-fno-omit-frame-pointer','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-I'+str(app),'-I'+str(tiny)]
with tempfile.TemporaryDirectory() as name:
    d=Path(name)
    def run(*cmd):subprocess.run(cmd,cwd=d,check=True)
    run('gcc','-std=c17',*flags,'-fwrapv','-c',tiny/'tjpgd.c','-o','tjpgd.o')
    run('g++','-std=c++17','-Wall','-Wextra','-Werror',*flags,app/'avi_mjpeg.cpp',base/'test_mjpeg.cpp','tjpgd.o','-o','video')
    run('g++','-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(base/'stubs'),
        app/'fmui_atlas.cpp',app/'file_browser.cpp',app/'avi_mjpeg.cpp',base/'test_video_player.cpp',
        'tjpgd.o','-lz','-o','player')
    if example is not None:
        example=example.resolve()
        run('ffmpeg','-loglevel','error','-nostdin','-f','lavfi','-i','testsrc2=s=192x128:r=15',
            '-frames:v','60','-c:v','mjpeg','-q:v','6','-pix_fmt','yuvj420p','-an','-n',example)
        run('g++','-std=c++17','-Wall','-Wextra','-Werror',*flags,app/'avi_mjpeg.cpp',
            base/'check_example.cpp','tjpgd.o','-o','example')
        run('./example',example)
    for w,h in [(192,128),(128,192),(160,160),(320,240),(640,480)]:
        run('ffmpeg','-loglevel','error','-nostdin','-f','lavfi','-i',f'testsrc2=s={w}x{h}:r=30',
            '-frames:v','18','-c:v','mjpeg','-pix_fmt','yuvj420p','-an','-y','clip.avi')
        run('./video',str(w),str(h))
        run('./player')
