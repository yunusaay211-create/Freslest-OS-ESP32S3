"""Generate disposable FSV1 test packets. No user media or removable storage."""
from pathlib import Path
import tempfile,subprocess as sp,sys,struct
here=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as td:
    dest=Path(td)
    clips=[]
    for name,w,h in [('sd',128,192),('usb',320,160),('internal',160,160)]:
        path=dest/name
        path.mkdir()
        target=path/'test.FsV'
        jpeg=sp.check_output(['ffmpeg','-hide_banner','-loglevel','error','-f','lavfi','-i',f'testsrc2=size={w}x{h}',
            '-frames:v','1','-threads','1','-c:v','mjpeg','-q:v','5','-f','image2pipe','-'])
        # Non-musical test impulses for the simulated PWM and gain controls.
        samples=struct.pack('<h',12345)+bytes(1598)
        target.write_bytes(struct.pack('<4sHHHHII',b'FSV1',w,h,30,0,24000,150)+
            (struct.pack('<I',len(jpeg))+jpeg+samples)*150)
        clips.append(target)
    sp.run(['bash',here/'check.sh',*clips],check=True)
    sp.run([sys.executable,here/'sim.py',clips[0]],check=True)
