#!/usr/bin/env python3
"""Convert a local video or a direct media URL to a checked FSV1 file."""

import argparse
from urllib.parse import urlsplit
from urllib.request import Request, urlopen
from urllib.error import HTTPError, URLError
from http.client import HTTPException
from contextlib import ExitStack
import socket
import shutil
import struct
import subprocess
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path

import json
from fractions import Fraction

# Maximum landscape / portrait / square viewports, including their FPS.
PROFILES = {
    # All three common presets keep the padded image within both LCDs.
    'ortak': ((288,192,24),(176,240,24),(224,224,24), "Tüm ekranlar · Tek dosya · Dengeli / 24 FPS"),
    'ortak30': ((256,160,30),(160,240,30),(192,192,30), "Tüm ekranlar · Tek dosya · Akıcı / 30 FPS"),
    'ortak20': ((320,240,20),(240,240,20),(240,240,20), "Tüm ekranlar · Tek dosya · Ayrıntı / 20 FPS"),
    'akici': ((256,160,30),(160,256,30),(192,192,30), "ILI9488 · Akıcı   /   30 FPS"),
    'dengeli': ((320,208,20),(192,320,20),(256,256,20), "ILI9488 · Dengeli   /   20 FPS"),
    'detay': ((480,320,10),(320,320,16),(320,320,12), "ILI9488 · Ayrıntı   /   8–16 FPS"),
    '9341': ((256,176,30),(160,240,30),(192,192,30), "ILI9341 · Akıcı   /   30 FPS"),
    '9341detay': ((320,240,20),(240,240,20),(240,240,20), "ILI9341 · Ayrıntı   /   20 FPS"),
    'vga': ((320,240,24),(192,320,24),(256,256,24), "VGA · Akıcı   /   24 FPS"),
    'vgadetay': ((480,320,15),(320,320,15),(320,320,15), "VGA · Ayrıntı   /   15 FPS"),
    'hafif': ((192,128,20),(128,192,20),(160,160,20), "Tüm ekranlar · Yavaş kart   /   20 FPS"),
}
SETS = {
    "ayri": (("akici","9341","vga"), "Her ekrana ayrı dosya · Akıcı"),
    "ayridetay": (("detay","9341detay","vgadetay"), "Her ekrana ayrı dosya · Ayrıntı"),
}
MENU_PROFILES = ("ortak", "ortak30", "ortak20", *SETS, *tuple(PROFILES)[3:])

def menu_label(key):
    return SETS[key][-1] if key in SETS else PROFILES[key][-1]

def outputs(target, key):
    if key in SETS:
        return [(target.with_name(target.stem+"_"+suffix+".fsv"), profile)
                for suffix,profile in zip(("9488","9341","VGA"),SETS[key][0])]
    return [(target,key)]


def executable(name):
    local = Path(__file__).resolve().parents[1] / (name + ('.exe' if sys.platform=='win32' else ''))
    return str(local) if local.is_file() else shutil.which(name)

def probe(source):
    if not executable('ffprobe') or not executable('ffmpeg'):
        raise ValueError("FFmpeg ve ffprobe gerekiyor. İkisini de BAT dosyasının yanına koy veya PATH'e ekle.")
    if not source.is_file():
        raise ValueError(f"Video bulunamadı • {source}")
    result = subprocess.run([executable('ffprobe'),'-v','error','-select_streams','V:0',
         '-protocol_whitelist','file,pipe','-show_entries','stream=width,height,sample_aspect_ratio:stream_tags=rotate:stream_side_data=rotation',
         '-of','json',str(source)], check=True, capture_output=True, encoding='utf-8')
    streams = json.loads(result.stdout).get('streams',[])
    if not streams:
        raise ValueError('Video akışı bulunamadı.')
    v = streams[0]
    sar = v.get('sample_aspect_ratio','1:1')
    if sar in ('N/A','0:1','0:0'): sar='1:1'
    try:
        ratio=Fraction(v['width'],v['height'])*Fraction(sar.replace(':','/'))
    except (ZeroDivisionError, KeyError, ValueError) as exc:
        raise ValueError('Geçersiz video boyutu') from exc
    if ratio<=0: raise ValueError('Geçersiz en-boy oranı')
    r = next((s['rotation'] for s in v.get('side_data_list',[]) if 'rotation' in s),
             v.get('tags',{}).get('rotate',0))
    return 1/ratio if round(float(r)/90)%2 else ratio

def plan(ratio, key, *, fps_override=None, bounds=None):
    shape = 0 if ratio>1 else 1 if ratio<1 else 2
    mw,mh,fps=PROFILES[key][shape]
    if bounds is not None:
        mw,mh=bounds
        if not (64<=mw<=480 and 64<=mh<=320 and mw%16==mh%16==0):
            raise ValueError("Boyut 64×64 ile 480×320 arasında ve 16’nın katı olmalı.")
    # FFmpeg autorotates the source before scaling. Only the outer MCU
    # dimensions are aligned to 16. Never squeeze the original frame.
    scale=min(mw/ratio,mh)
    x=max(2,2*round(scale*ratio/2))
    y=max(2,2*round(scale/2))
    w,h=[max(64,(a+15)//16*16) for a in (x,y)]
    if key=='detay' and w*h>480*272: fps=8
    if key=='detay' and shape==1 and w>224: fps=12
    if fps_override is not None:
        if fps_override not in RATES:
            raise ValueError("Kare hızı 6–60 arasında olmalı ve 24000’i tam bölmeli.")
        fps=fps_override
    return fps,(w,h,jpeg_limit(w),x,y)

def describe(fps,profile):
    w,h,_,x,y=profile
    orientation = "Yatay" if x>y else "Dikey" if x<y else "Kare"
    return f"{orientation} · {x}×{y} · {fps} FPS · FSV {w}×{h}"

SAMPLE_RATE = 24000
HEADER = struct.Struct("<4sHHHHII")
BOUNDARY = b"--espframe\r\n"
QUALITY_LEVELS = (4, 6, 9, 13, 18, 24, 31)
MAX_FILE_SIZE = (1 << 31) - 1


RATES = tuple(n for n in range(6,61) if SAMPLE_RATE % n == 0)


def jpeg_limit(width):
    return 32768 if width<=256 else 49152 if width<=320 else 98304


def _cancelled(cancel):
    if cancel is not None and cancel.is_set():
        raise InterruptedError("Dönüştürme iptal edildi.")


def _jpeg_shape(data):
    # Locate the baseline SOF before the entropy stream. Never parse payload
    # bytes as marker lengths or trust the container dimensions alone.
    if data[:2] != b'\xff\xd8' or data[-2:] != b'\xff\xd9':
        raise ValueError('FSV1 JPEG kare sınırı bozuk.')
    at=2
    while at+4 < len(data) and data[at]==255:
        tag=data[at+1]
        if tag==255:
            at+=1
            continue
        length=int.from_bytes(data[at+2:at+4],'big')
        if length<2 or at+length+2>len(data) or tag in (0xda,0xd9):
            break
        if tag==0xc0:
            if length<8 or data[at+4]!=8:
                break
            height,width=struct.unpack_from('>HH',data,at+5)
            return width,height
        at+=length+2
    raise ValueError('FSV1 için 8 bit baseline JPEG gerekli.')


def inspect_fsv(path, cancel=None):
    """Read the same little-endian header and packet limits as movie_frame.h."""
    path=Path(path)
    size=path.stat().st_size
    if not HEADER.size<=size<=MAX_FILE_SIZE:
        raise ValueError('FSV1 dosya boyutu geçersiz.')
    with path.open('rb') as f:
        magic,w,h,fps,flags,rate,count=HEADER.unpack(f.read(HEADER.size))
        if (magic!=b'FSV1' or flags or rate!=SAMPLE_RATE or fps not in RATES or
            not (64<=w<=480 and 64<=h<=320) or w%16 or h%16 or
            not 0<count<=0xffffffff//(rate//fps)):
            raise ValueError('FSV1 başlığı desteklenmiyor.')
        pcm=2*(rate//fps)
        if count*(pcm+8)>size-HEADER.size:
            raise ValueError('FSV1 paketleri eksik.')
        for _ in range(count):
            _cancelled(cancel)
            field=f.read(4)
            if len(field)!=4:
                raise ValueError('FSV1 kare uzunluğu eksik.')
            n=struct.unpack('<I',field)[0]
            if not 4<=n<=jpeg_limit(w):
                raise ValueError('FSV1 JPEG kare boyutu geçersiz.')
            jpeg=f.read(n)
            if len(jpeg)!=n or _jpeg_shape(jpeg)!=(w,h) or len(f.read(pcm))!=pcm:
                raise ValueError('FSV1 kare veya ses verisi eksik ya da uyumsuz.')
        if f.read(1):
            raise ValueError('FSV1 sonunda beklenmeyen veri var.')
    return w,h,fps,count


def _download(url,directory,cancel):
    # Direct video downloads only. Keep addresses and query tokens out of errors.
    parts=urlsplit(url)
    if (parts.scheme not in ('http','https') or not parts.hostname or
            parts.username is not None or parts.password is not None):
        raise ValueError('Doğrudan bir HTTP veya HTTPS video bağlantısı gir.')
    path=directory/'source.video'
    _cancelled(cancel)
    try:
        with urlopen(Request(url,headers={'Accept':'video/*, application/octet-stream'}),timeout=15) as response:
            final=urlsplit(response.geturl())
            if final.scheme not in ('http','https') or (parts.scheme=='https' and final.scheme!='https'):
                raise ValueError('Video yönlendirmesi desteklenmiyor.')
            kind=response.headers.get_content_type()
            if not (kind.startswith('video/') or kind=='application/octet-stream'):
                raise ValueError('Bağlantı bir video dosyası döndürmedi.')
            expected=response.headers.get('Content-Length')
            expected=int(expected) if expected is not None else None
            limit=min(MAX_FILE_SIZE,max(0,shutil.disk_usage(directory).free-1048576))
            if expected is not None and not 0<expected<=limit:
                raise ValueError('Dosya boyutu geçersiz veya diskte yeterli alan yok.')
            with path.open('xb') as stream:
                while True:
                    _cancelled(cancel)
                    buf=response.read(128*1024)
                    if not buf:break
                    if stream.tell()+len(buf)>limit:
                        raise ValueError('İndirme için yeterli alan yok veya boyut sınırı aşıldı.')
                    stream.write(buf)
                if not stream.tell() or (expected is not None and stream.tell()!=expected):
                    raise ValueError('Video eksik indirildi.')
    except HTTPError as exc:
        raise ValueError(f'Video indirilemedi (HTTP {exc.code}). Dosyadan dönüştürmeyi deneyebilirsin.') from None
    except (URLError,socket.timeout,HTTPException) as exc:
        raise ValueError('Video bağlantısına erişilemedi veya süre doldu.') from None
    return path


class FrameTooLarge(ValueError):
    pass


@contextmanager
def ffmpeg_pipe(source, *arguments):
    command = [executable('ffmpeg'), "-nostdin", "-hide_banner", "-loglevel", "error",
               "-protocol_whitelist", "file,pipe", "-i", str(source), *arguments, "pipe:1"]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    process.kill()
            process.stdout.close()


def jpeg_frames(stream):
    while True:
        boundary = stream.readline()
        if not boundary:
            return
        if boundary != BOUNDARY:
            raise ValueError("FFmpeg MJPEG veri ayırıcı hatası")
        header = stream.readline()
        if not header:
            return  # FFmpeg emits a final boundary with no following part.
        headers = {}
        while header not in (b"\r\n", b"\n"):
            name, separator, value = header.partition(b":")
            if not separator:
                raise ValueError("FFmpeg MJPEG başlığı eksik")
            headers[name.strip().lower()] = value.strip()
            header = stream.readline()
        size = int(headers.get(b"content-length", b"0"))
        if size < 4 or size > 1024 * 1024:
            raise ValueError("FFmpeg JPEG boyutu geçersiz")
        data = stream.read(size)
        if (len(data) != size or not data.startswith(b"\xff\xd8") or
                not data.endswith(b"\xff\xd9") or stream.read(2) != b"\r\n"):
            raise ValueError("FFmpeg JPEG verisi eksik")
        yield data


def write_frames(source, output, fps, profile, quality, audio, cancel):
    width, height, jpeg_limit, active_w, active_h = profile
    video_filter = (
        f"fps={fps}:start_time=0,scale={active_w}:{active_h}:flags=lanczos,"
        f"setsar=1,pad={width}:{height}:(ow-iw)/2:(oh-ih)/2:color=black"
    )
    video_args = ("-map", "0:V:0", "-an", "-vf", video_filter,
                  "-c:v", "mjpeg", "-threads:v", "1", "-q:v", str(quality),
                  "-huffman", "default", "-pix_fmt", "yuvj420p",
                  "-f", "mpjpeg", "-boundary_tag", "espframe")
    pcm_size = (SAMPLE_RATE // fps) * 2
    silence = bytes(pcm_size)
    with ffmpeg_pipe(source, *video_args) as video, output.open("wb") as file:
        file.write(bytes(HEADER.size))
        count = 0
        audio_ended = False
        for jpeg in jpeg_frames(video.stdout):
            if cancel is not None and cancel.is_set():
                raise InterruptedError("Dönüştürme iptal edildi.")
            if len(jpeg) > jpeg_limit:
                raise FrameTooLarge(f"{len(jpeg)} bayt > {jpeg_limit} bayt")
            if file.tell() + 4 + len(jpeg) + pcm_size > MAX_FILE_SIZE:
                raise ValueError("Oynatıcı için 2 GiB dosya boyutu sınırı aşıldı. Videoyu böl.")
            pcm = silence
            if audio and not audio_ended:
                pcm = audio.stdout.read(pcm_size)
                if len(pcm) < pcm_size:
                    if audio.wait() != 0:
                        raise ValueError("FFmpeg ses akışını okuyamadı")
                    audio_ended = True
                    pcm = pcm.ljust(pcm_size, b"\0")
            file.write(struct.pack("<I", len(jpeg)))
            file.write(jpeg)
            file.write(pcm)
            count += 1
        if video.wait() != 0 or count == 0:
            raise ValueError("FFmpeg okunabilir video karesi üretemedi")
        file.seek(0)
        file.write(HEADER.pack(b"FSV1", width, height, fps, 0, SAMPLE_RATE, count))
    return count


def has_audio(source):
    result = subprocess.run(
        [executable('ffprobe'), "-v", "error", "-select_streams", "a:0", "-protocol_whitelist", "file,pipe", "-show_entries",
         "stream=index", "-of", "csv=p=0", str(source)],
        check=True, capture_output=True, text=True,
    )
    return bool(result.stdout.strip())


def convert(source, target, fps, profile, overwrite, cancel=None):
    if not executable("ffmpeg") or not executable("ffprobe"):
        raise ValueError("FFmpeg ve ffprobe PATH içinde olmalı. PowerShell komutu\n"
                         "winget install -e --id Gyan.FFmpeg")
    if not source.is_file():
        raise ValueError(f"Video bulunamadı: {source}")
    if target == source:
        raise ValueError("Girdi ve çıktı farklı dosyalar olmalı")
    if target.exists() and not overwrite:
        raise ValueError(f"Çıktı zaten var: {target} (üzerine yazmak için --force)")
    if target.suffix.lower() != ".fsv":
        raise ValueError("Çıktı dosyası .fsv uzantılı olmalı")

    if len(target.name.encode("utf-8"))>64:
        raise ValueError("Çıktı adını kısalt. Dosya adı uzantıyla birlikte en çok 64 bayt olmalı.")
    audio_present = has_audio(source)
    audio_args = ("-map", "0:a:0", "-vn", "-ac", "1", "-ar", str(SAMPLE_RATE),
                  "-af", f"aresample={SAMPLE_RATE}:async=1:first_pts=0,volume=0.65",
                  "-c:a", "pcm_s16le", "-f", "s16le")
    with tempfile.TemporaryDirectory(prefix=".espvideo-", dir=target.parent) as folder:
        temporary = Path(folder) / "video.fsv"
        for quality in QUALITY_LEVELS:
            try:
                if audio_present:
                    with ffmpeg_pipe(source, *audio_args) as audio:
                        count = write_frames(source, temporary, fps, profile, quality, audio, cancel)
                else:
                    count = write_frames(source, temporary, fps, profile, quality, None, cancel)
            except FrameTooLarge:
                print(f"JPEG boyutu aşıldı (q={quality}). Kalite kademesi düşürülüyor.",
                      file=sys.stderr)
                continue
            if cancel is not None and cancel.is_set():
                raise InterruptedError("Dönüştürme iptal edildi.")
            if target.exists() and not overwrite:
                raise ValueError(f"Çıktı zaten var: {target}")
            if inspect_fsv(temporary,cancel)!=(profile[0],profile[1],fps,count):
                raise ValueError('FSV1 başlığı seçilen profille uyuşmuyor.')
            _cancelled(cancel)
            temporary.replace(target)
            return count
    raise ValueError("Bu kare çok büyük. Hafif profili dene.")


def export_video(source, target, key="ortak", overwrite=False, cancel=None, notify=None,
                 *, fps=None, bounds=None):
    target=Path(target).resolve()
    _cancelled(cancel)
    if key not in MENU_PROFILES:
        raise ValueError("Bilinmeyen video profili.")
    if bounds is not None and key in SETS:
        raise ValueError("Özel boyut için tek çıktı profilini seç.")
    if not executable('ffmpeg') or not executable('ffprobe'):
        raise ValueError("FFmpeg ve ffprobe gerekiyor.")
    if not target.parent.is_dir():
        raise ValueError("Çıktı klasörü bulunamadı.")
    if isinstance(source,str) and '://' in source:
        if notify:notify("Video indiriliyor…")
        with tempfile.TemporaryDirectory(prefix=".fsvsrc-",dir=target.parent) as d:
            source=_download(source,Path(d),cancel)
            return _export(source,target,key,overwrite,cancel,notify,fps,bounds)
    return _export(Path(source).resolve(),target,key,overwrite,cancel,notify,fps,bounds)


def _export(source,target,key,overwrite,cancel,notify,requested_fps,bounds):
    if target.suffix.lower() != ".fsv":
        raise ValueError("Çıktı dosyası .fsv uzantılı olmalı")
    jobs = outputs(target, key)
    for path,_ in jobs:
        if path == source or path.is_dir():
            raise ValueError(f"Çıktı konumunu değiştir • {path}")
        if path.exists() and not overwrite:
            raise ValueError(f"Çıktı zaten var • {path}")
        if len(path.name.encode('utf-8'))>64:
            raise ValueError("Uzantı ve ekran koduyla birlikte dosya adı en çok 64 bayt olmalı.")
    ratio = probe(source)
    results = []
    # Stage the full group first. Cancelling a multi-profile job does not leave
    # partial outputs alongside previously converted clips.
    with tempfile.TemporaryDirectory(prefix=".fsvset-",dir=target.parent) as folder:
        for i,(out,profile_key) in enumerate(jobs,1):
            if cancel is not None and cancel.is_set():
                raise InterruptedError("Dönüştürme iptal edildi.")
            fps,profile = plan(ratio,profile_key,fps_override=requested_fps,bounds=bounds)
            if notify:
                notify(f"{i}/{len(jobs)} · {out.name} · {describe(fps,profile)}")
            staged=Path(folder)/out.name
            count=convert(source,staged,fps,profile,False,cancel=cancel)
            results.append((out,count,describe(fps,profile)))
        if cancel is not None and cancel.is_set():
            raise InterruptedError("Dönüştürme iptal edildi.")
        if not overwrite:
            for out,_,_ in results:
                if out.exists():raise ValueError(f"Çıktı zaten var • {out}")
        # Keep earlier outputs until all replacements succeed. Restore them
        # even if a later file is locked by another Windows application.
        with ExitStack() as rollback:
            for i,(out,_,_) in enumerate(results):
                _cancelled(cancel)
                if out.exists():
                    if not overwrite:
                        raise ValueError(f"Çıktı zaten var • {out}")
                    saved=Path(folder)/f'backup-{i}'
                    out.replace(saved)
                    rollback.callback(saved.replace,out)
                (Path(folder)/out.name).replace(out)
                rollback.callback(out.unlink,missing_ok=True)
            rollback.pop_all()
    return results


def main():
    parser = argparse.ArgumentParser(description="Freslest OS için sesli FSV1 oluşturur")
    parser.add_argument("source",help="Video dosyası veya doğrudan HTTP(S) video bağlantısı")
    parser.add_argument("-o","--output",type=Path)
    parser.add_argument("--profil",choices=MENU_PROFILES,default="ortak")
    parser.add_argument("--force",action="store_true",help="Mevcut FSV dosyasını değiştir")
    parser.add_argument("--fps",type=int,choices=RATES,help="Kaynak kare hızı hedefi")
    parser.add_argument("--boyut",metavar="WxH",help="En büyük görüntü alanı, örneğin 192x128")
    args=parser.parse_args()
    source=args.source if '://' in args.source else Path(args.source).resolve()
    if isinstance(source,str) and not args.output:
        parser.error("Bağlantı için -o ile çıktı dosyası belirt.")
    target=(args.output or source.with_suffix('.fsv')).resolve()
    try:
        bounds=None
        if args.boyut:
            parts=args.boyut.lower().split('x')
            if len(parts)!=2 or not all(s.isdecimal() for s in parts):
                raise ValueError('Geçersiz boyut. Örnek 192x128')
            bounds=tuple(map(int,parts))
        results=export_video(source,target,args.profil,args.force,notify=print,
                             fps=args.fps,bounds=bounds)
    except (OSError,ValueError,subprocess.SubprocessError) as err:
        parser.exit(1, f"Dönüştürme hatası • {err}\n")
    for out,count,info in results:
        print(f"{out} · {count} kare · {info}")


if __name__=="__main__":
    main()
