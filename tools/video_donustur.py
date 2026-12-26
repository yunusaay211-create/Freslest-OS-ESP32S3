#!/usr/bin/env python3
"""Convert a local video to the ESP32-S3 player's FSV format."""

import argparse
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
         '-show_entries','stream=width,height,sample_aspect_ratio:stream_tags=rotate:stream_side_data=rotation',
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

def plan(ratio, key):
    shape = 0 if ratio>1 else 1 if ratio<1 else 2
    mw,mh,fps=PROFILES[key][shape]
    # FFmpeg autorotates the source before scaling. Only the outer MCU
    # dimensions are aligned to 16. Never squeeze the original frame.
    scale=min(mw/ratio,mh)
    x=max(2,2*round(scale*ratio/2))
    y=max(2,2*round(scale/2))
    w,h=[max(64,(a+15)//16*16) for a in (x,y)]
    if key=='detay' and w*h>480*272: fps=8
    if key=='detay' and shape==1 and w>224: fps=12
    return fps,(w,h,32768 if w<=256 else 49152 if w<=320 else 98304,x,y)

def describe(fps,profile):
    w,h,_,x,y=profile
    orientation = "Yatay" if x>y else "Dikey" if x<y else "Kare"
    return f"{orientation} · {x}×{y} · {fps} FPS · FSV {w}×{h}"

SAMPLE_RATE = 24000
HEADER = struct.Struct("<4sHHHHII")
BOUNDARY = b"--espframe\r\n"
QUALITY_LEVELS = (4, 6, 9, 13, 18, 24, 31)
MAX_FILE_SIZE = (1 << 31) - 1


class FrameTooLarge(ValueError):
    pass


@contextmanager
def ffmpeg_pipe(source, *arguments):
    command = [executable('ffmpeg'), "-nostdin", "-hide_banner", "-loglevel", "error",
               "-i", str(source), *arguments, "pipe:1"]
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
        [executable('ffprobe'), "-v", "error", "-select_streams", "a:0", "-show_entries",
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
            temporary.replace(target)
            return count
    raise ValueError("Bu kare çok büyük. Hafif profili dene.")


def export_video(source, target, key="ortak", overwrite=False, cancel=None, notify=None):
    source, target = source.resolve(), target.resolve()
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
            fps,profile = plan(ratio,profile_key)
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
        for out,_,_ in results:
            (Path(folder)/out.name).replace(out)
    return results


def main():
    parser = argparse.ArgumentParser(description="Freslest OS için sesli FSV1 oluşturur")
    parser.add_argument("source",type=Path,help="Video dosyası")
    parser.add_argument("-o","--output",type=Path)
    parser.add_argument("--profil",choices=MENU_PROFILES,default="ortak")
    parser.add_argument("--force",action="store_true",help="Mevcut FSV dosyasını değiştir")
    args=parser.parse_args()
    source=args.source.resolve()
    target=(args.output or source.with_suffix('.fsv')).resolve()
    try:
        results=export_video(source,target,args.profil,args.force,notify=print)
    except (OSError,ValueError,subprocess.SubprocessError) as err:
        parser.exit(1, f"Dönüştürme hatası • {err}\n")
    for out,count,info in results:
        print(f"{out} · {count} kare · {info}")


if __name__=="__main__":
    main()
