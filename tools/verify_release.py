"""Validate the packaged images/manifests. Optional --baseline checks retained files."""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import subprocess
import sys
import zipfile

root=Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'installer'))
from release_version import OS_VERSION, DOOM_VERSION
from flash_layout import V3, identify, validate_image
from make_update_zip import NAMES, profile_for_image, OS_PROJECT, OS_SLOT_SIZE, checked_image, _manifest
def image(name,version,limit):
    b=(root/'firmware'/name).read_bytes()
    validate_image(b,Path(name).stem,version)
    assert 288 <= len(b) <= limit and b[0] == 0xe9
    assert struct.unpack_from('<H',b,12)[0] == 9 and b[3]>>4 == 4 and b[23] == 1
    assert struct.unpack_from('<I',b,32)[0] == 0xabcd5432
    assert b[48:80].split(b'\0',1)[0].decode() == version
    assert b[80:112].split(b'\0',1)[0].decode() == name.removesuffix('.bin')
    offset,checksum=24,0xef
    for _ in range(b[1]):
        size=struct.unpack_from('<I',b,offset+4)[0];offset+=8
        assert offset+size<=len(b)
        for v in b[offset:offset+size]:checksum^=v
        offset+=size
    aligned=(offset+16)&~15
    assert aligned+32==len(b) and b[aligned-1]==checksum and hashlib.sha256(b[:aligned]).digest()==b[aligned:]
    return {'size':len(b),'spare':limit-len(b),'sha256':hashlib.sha256(b).hexdigest(),'version':version}

def verify(baseline=None):
    if not __debug__:raise RuntimeError("Run verification without python -O")
    assert identify((root/'firmware/partition-table.bin').read_bytes()) == V3
    validate_image((root/'firmware/bootloader.bin').read_bytes())
    apps={'OS':image('freslest_os_s3.bin',OS_VERSION,0x400000),'Doom':image('freslest_doom_s3.bin',DOOM_VERSION,0xe0000)}
    for name,expected in json.loads((root/'firmware/SHA256.json').read_text()).items():
        assert hashlib.sha256((root/name).read_bytes()).hexdigest()==expected,name
    path=root/'firmware'/(OS_PROJECT+'.bin')
    profile=profile_for_image(path.read_bytes())
    payload=checked_image(path, OS_PROJECT, OS_SLOT_SIZE, profile)
    expected=_manifest('os',payload,profile,explicit_display=True)
    with zipfile.ZipFile(root/'updates'/NAMES[profile]) as z:
        if (sorted(z.namelist())!=sorted(['freslest-update.json','firmware/'+path.name])
                or z.read('freslest-update.json')!=expected
                or (root/'freslest-update.json').read_bytes()!=expected
                or z.read('firmware/'+path.name)!=payload):
            raise ValueError('Update does not match the verified OS image or manifest')
        assert z.testzip() is None
        m=json.loads(z.read('freslest-update.json'))
        assert m['format_version']==2 and m['layout']=='freslest-s3-ab-v3' and m['version']==OS_VERSION
        assert z.read(m['image']['file'])==(root/m['image']['file']).read_bytes()
        assert m['image']['sha256']==apps['OS']['sha256'] and m['image']['size']==apps['OS']['size']
    for args in [[],['--os-only'],['--doom-only'],['--files-only'],['--with-files']]:
        subprocess.run([sys.executable,str(root/'tools/flash_freslest.py'),'COM5',*args,'--dry-run'],check=True,stdout=subprocess.DEVNULL)
    retained=0
    if baseline:
        with zipfile.ZipFile(baseline) as z:
            for name in z.namelist():
                if name.endswith('/'):continue
                rel=Path(name).relative_to(root.name)
                keep=rel.parts[0] in {'Doom','MP3','ADVERT','common','shared_components'} or str(rel) in {'partitions.csv','OS/partitions.csv','OS/freslest/settings.h','OS/freslest/settings.cpp','firmware/freslest_doom_s3.bin','firmware/doom_flash.wad','firmware/littlefs.bin','firmware/partition-table.bin','firmware/ota_data_initial.bin'} or str(rel).startswith('OS/freslest/data/')
                if keep:
                    assert (root/rel).read_bytes()==z.read(name),str(rel)
                    retained+=1
    print(f'PASS: OS {OS_VERSION} and Doom {DOOM_VERSION} descriptors/chip/flash/limits/XOR/SHA; all manifest entries; OS format 2 on layout v3; five flasher maps; retained baseline files:',retained)
    print(json.dumps(apps,indent=2))
    return apps,retained

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--baseline',type=Path)
    verify(parser.parse_args().baseline)
