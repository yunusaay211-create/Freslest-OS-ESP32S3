"""Source-only tests for the FSV1 converter. Uses generated geometric patterns."""
from fractions import Fraction
import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch
from urllib.error import HTTPError

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import video_donustur as video


class Profiles(unittest.TestCase):
    def test_all_layouts_match_movie_frame(self):
        for key in video.PROFILES:
            for ratio in map(Fraction,['9/16','16/9','1','4/3','1/100','100']):
                fps,(w,h,limit,x,y)=video.plan(ratio,key)
                with self.subTest(profile=key,ratio=ratio):
                    self.assertTrue(64<=w<=480 and 64<=h<=320 and w%16==h%16==0)
                    self.assertTrue(0<x<=w and 0<y<=h)
                    self.assertTrue(6<=fps<=60 and 24000%fps==0)
                    self.assertEqual(limit,32768 if w<=256 else 49152 if w<=320 else 98304)
                    self.assertLessEqual(abs(x/ratio-y) if ratio>=1 else abs(y*ratio-x),2)

    def test_overrides(self):
        for size in ((48,192),(500,320),(320,321),(128,100)):
            with self.assertRaises(ValueError):
                video.plan(Fraction(1),'vga',bounds=size)
        for fps in (0,5,29,61):
            with self.assertRaises(ValueError):
                video.plan(Fraction(1),'ortak',fps_override=fps)

    def test_missing_dependencies_and_bad_urls(self):
        with patch.object(video,'executable',return_value=None):
            with self.assertRaisesRegex(ValueError,'FFmpeg'):
                video.export_video(Path('video.mp4'),Path('test.fsv'))
        for url in ('http://','ftp://localhost/path','https://user:pw@localhost/a'):
            with self.assertRaises(ValueError):
                video._download(url,Path('.'),None)
        url='https://example.invalid/test?token=hidden'
        with patch.object(video,'urlopen',side_effect=HTTPError(url,403,'Forbidden',{},None)):
            with self.assertRaisesRegex(ValueError,'403') as ex:
                video._download(url,Path('.'),None)
            self.assertNotIn('hidden',str(ex.exception))


@unittest.skipUnless(video.executable('ffmpeg') and video.executable('ffprobe'),'requires FFmpeg')
class Conversion(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory=Path(temp.name)

    def source(self,shape='192x128',audio=False):
        path=self.directory/(shape+'.avi')
        cmd=[video.executable('ffmpeg'),'-v','error','-nostdin','-f','lavfi','-i','testsrc2=size='+shape+':rate=30']
        if audio:cmd+=['-f','lavfi','-i','sine=frequency=440:sample_rate=24000','-c:a','pcm_s16le']
        subprocess.run(cmd+['-t','0.5','-threads:v','1','-c:v','mjpeg','-pix_fmt','yuvj420p',str(path)],check=True)
        return path

    def test_portrait_square_landscape_and_pcm(self):
        for shape in ('192x128','128x192','160x160'):
            src=self.source(shape,shape=='160x160')
            target=src.with_suffix('.fsv')
            [(output,count,_)]=video.export_video(src,target,'hafif',fps=30)
            w,h=map(int,shape.split('x'))
            self.assertEqual((output,count),(target,15))
            self.assertEqual(video.inspect_fsv(output),(w,h,30,15))
            with output.open('rb') as f:
                f.seek(20)
                for _ in range(15):
                    n=struct.unpack('<I',f.read(4))[0]
                    jpeg=f.read(n)
                    self.assertEqual(jpeg[:2],b'\xff\xd8')
                    self.assertEqual(jpeg[-2:],b'\xff\xd9')
                    pcm=f.read(1600)
                    self.assertEqual(len(pcm),1600)
                    self.assertEqual(any(pcm),shape=='160x160')
                self.assertEqual(f.read(1),b'')

    def test_media_validation(self):
        src=self.source()
        out=src.with_suffix('.fsv')
        video.export_video(src,out,'ortak',bounds=(192,128),fps=30)
        raw=out.read_bytes()
        for data in (b'',raw[:19],b'FSV2'+raw[4:],raw[:-1],raw+b'x',raw[:8]+b'\0\0'+raw[10:],
                     raw[:4]+struct.pack('<H',176)+raw[6:],raw[:20]+b'\xff'*4+raw[24:],
                     raw[:24]+b'XX'+raw[26:]):
            out.write_bytes(data)
            with self.assertRaises(ValueError):video.inspect_fsv(out)

    def test_multi_output_rollback_and_cancel(self):
        src=self.source()
        target=src.with_suffix('.fsv')
        jobs=video.outputs(target,'ayri')
        for path,_ in jobs:path.write_bytes(b'preserve')
        event=threading.Event()
        with self.assertRaises(InterruptedError):
            video.export_video(src,target,'ayri',True,event,lambda text:event.set())
        original=Path.replace
        def fail_second(p,dest):
            if p.name==jobs[1][0].name and dest==jobs[1][0]:
                raise PermissionError('simulated locked destination')
            return original(p,dest)
        with patch.object(Path,'replace',fail_second),self.assertRaises(PermissionError):
            video.export_video(src,target,'ayri',True)
        for path,_ in jobs:self.assertEqual(path.read_bytes(),b'preserve')
        self.assertEqual(len(list(self.directory.iterdir())),4)

    def test_url_stream_and_three_outputs(self):
        from email.message import Message
        src=self.source()
        target=src.with_suffix('.fsv')
        address='https://example.invalid/video.avi'
        data=io.BytesIO(src.read_bytes())
        data.headers=Message()
        data.headers['Content-Type']='video/x-msvideo'
        data.headers['Content-Length']=str(data.getbuffer().nbytes)
        data.geturl=lambda:address
        with patch.object(video,'urlopen',return_value=data):
            results=video.export_video(address,target,'ayri')
        self.assertEqual([video.inspect_fsv(path)[2] for path,_,_ in results],[30,30,24])
        self.assertFalse(list(self.directory.glob('.fsv*')))

    @unittest.skipUnless(os.name=='nt' or os.getenv('DISPLAY'),'requires Tk display')
    def test_gui_conversion(self):
        import tkinter as tk
        from video_donustur_gui import ConverterWindow
        w=tk.Tk()
        self.addCleanup(w.destroy)
        self.src=self.source()
        app=ConverterWindow(w,str(self.src))
        sys.path.insert(0,str(ROOT/'installer'))
        from release_version import OS_VERSION
        self.assertIn(f'Freslest {OS_VERSION} ·',w.title())
        w.geometry('610x460')
        app.bounds.set('192x128')
        app.fps.set('30')
        w.update()
        app.start()
        deadline=time.monotonic()+15
        while app.busy and time.monotonic()<deadline:
            w.update()
        self.assertFalse(app.busy)
        self.assertIn('Tamamlandı',app.status.get())
        self.assertEqual(video.inspect_fsv(self.src.with_suffix('.fsv')),(192,128,30,15))
        self.assertFalse(app.cancel_button.instate(['!disabled']))


if __name__=='__main__':
    unittest.main()
