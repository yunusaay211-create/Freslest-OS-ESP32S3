"""Validate all installed display profiles against the actual OS/Doom archives.

Optional --gateway accepts a local checkout of the OTA service. No network calls.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import struct
import subprocess
import tempfile
import zipfile

ROOT=Path(__file__).resolve().parents[1]
PROFILES={'ili9341':'41','ili9488':'88','vga':'VGA'}
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('updates',type=Path)
parser.add_argument('--gateway',type=Path)
parser.add_argument('--previous-source',type=Path,help='Local 1.6.5 source tree for two-way rejection checks')
parser.add_argument('--previous-usb',type=Path,help='Original 1.6.5 per-profile USB collection')
opts=parser.parse_args()


def build_probe(temp,profile,root=ROOT):
    cjson=Path(os.environ['IDF_PATH'])/'components/json/cJSON'
    common=root/'common/usb_update'
    probe=temp/profile
    flags=['-DFRESLEST_UPDATE_HOST_TEST','-DCHECK_OS_PROFILE',
           '-DFRESLEST_LCD_MODEL='+('9488' if profile=='ili9488' else '9341')]
    if profile=='vga':
        flags.append('-DFRESLEST_UPDATE_VGA_PROFILE=1')
    subprocess.run(['gcc','-std=gnu17','-Wall','-Wextra','-Werror','-g',
        '-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-pie','-no-pie',*flags,
        '-I'+str(common),'-I'+str(cjson),common/'freslest_update_package.c',
        root/'Doom/tests/update_target_probe.c',cjson/'cJSON.c','-lcrypto','-lz','-lm','-o',probe],check=True)
    return probe


def damaged(temp,base):
    with zipfile.ZipFile(base) as archive:
        manifest=json.loads(archive.read('freslest-update.json'))
        payload=archive.read(manifest['image']['file'])
    for fault in ['sha','size','missing','version','oversized','layout','crc','chip','truncated']:
        data=payload
        obj=json.loads(json.dumps(manifest))
        image=obj['image']
        if fault=='sha':image['sha256']='0'*64
        if fault=='size':image['size']-=1
        if fault=='oversized':
            data=payload.ljust(0x400001,b'\0')
            image.update(size=len(data),sha256=hashlib.sha256(data).hexdigest())
        if fault=='version':obj['version']='9.9.9'
        if fault=='layout':obj['layout']='unsupported'
        if fault=='chip':
            data=data[:12]+b'\0\0'+data[14:]
            image.update(sha256=hashlib.sha256(data).hexdigest())
        path=temp/(base.stem+'-'+fault+'.zip')
        with zipfile.ZipFile(path,'w',compression=zipfile.ZIP_DEFLATED) as out:
            if fault!='missing':out.writestr('freslest-update.json',json.dumps(obj))
            out.writestr(image['file'],data)
        if fault=='crc':
            raw=bytearray(path.read_bytes())
            with zipfile.ZipFile(path) as out:
                info=out.getinfo(image['file'])
            p=info.header_offset
            a,b=struct.unpack_from('<HH',raw,p+26)
            raw[p+30+a+b+info.compress_size//2]^=1
            path.write_bytes(raw)
        if fault=='truncated':path.write_bytes(path.read_bytes()[:-12])
        yield path


def verify(temp):
    probes={p:build_probe(temp,p) for p in PROFILES}
    cases=[]
    for kind in ['os','doom']:
        for selected,suffix in PROFILES.items():
            src=opts.updates/(kind.upper()+suffix+'.ZIP')
            for profile in PROFILES:
                cases.append([str(src.resolve()),profile,kind,profile==selected])
            if kind=='os':
                cases.extend([str(path),selected,kind,False] for path in damaged(temp,src))
    for file,profile,kind,ok in cases:
        out=subprocess.run([probes[profile],file,kind,'--vga' if profile=='vga' else '--lcd'],
                           capture_output=True,text=True)
        if (out.returncode not in ([0] if ok else [2,3]) or
            (ok and not out.stdout.startswith('VERIFIED ')) or
            (not ok and 'REJECT' not in out.stderr)):
            raise RuntimeError(f'{file} {profile}: {out.returncode} {out.stderr} {out.stdout}')
        print('device',profile,Path(file).name,'ACCEPT' if ok else 'reject',
              (out.stdout or out.stderr).strip())
    print('PASS device matrix',len(cases),'checks')
    if opts.previous_source or opts.previous_usb:
        if not (opts.previous_source and opts.previous_usb):
            parser.error('Pass both previous source and previous USB collection')
        old = temp/'v2'
        old.mkdir()
        with zipfile.ZipFile(opts.previous_usb) as packages:
            for profile,suffix in PROFILES.items():
                previous = build_probe(old,profile,opts.previous_source.resolve())
                output = '--vga' if profile=='vga' else '--lcd'
                for kind in ('os','doom'):
                    name = kind.upper()+suffix+'.ZIP'
                    v2 = old/name
                    v2.write_bytes(packages.read(profile+'/'+name))
                    v3 = opts.updates/name
                    # Positive controls prove both readers understand the target and board.
                    for binary,path,expected in [(previous,v2,0),(previous,v3,2),
                                                 (probes[profile],v2,2),(probes[profile],v3,0)]:
                        out = subprocess.run([binary,path,kind,output],capture_output=True,text=True)
                        if out.returncode!=expected or (expected and 'REJECT' not in out.stderr):
                            raise RuntimeError(f'{binary} / {path}: {out.stdout} {out.stderr}')
        print('PASS 24 real v2/v3 combinations, two firmware targets and three boards')
    if not opts.gateway:return
    (temp/'cases.json').write_text(json.dumps(cases))
    script=temp/'validate.mjs'
    code='\n'.join((opts.gateway/name).read_text() for name in ('zip-format.js','release.mjs','private-ota.mjs'))
    script.write_text(code+'''
import fs from 'node:fs';
import {basename} from 'node:path';
const cases=JSON.parse(fs.readFileSync(process.argv[2]));
for(const [file,profile,kind,expected] of cases){
    let result=null,reason='';
    const data=new Uint8Array(fs.readFileSync(file));
    try {result=await decodeRelease(data,profile,kind==='doom');}
    catch(e){if(e.status!==400)throw e;reason=e.message;}
    console.log("web",profile,basename(file),result?"ACCEPT":"reject",result?.version||reason);
    if(Boolean(result)!==expected)throw new Error('Gateway mismatch: '+file+' / '+profile);
}
console.log("PASS gateway matrix",cases.length,"checks");
''')
    subprocess.run(['node',script,temp/'cases.json'],check=True)

with tempfile.TemporaryDirectory() as name:
    verify(Path(name))
