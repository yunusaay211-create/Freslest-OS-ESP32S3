"""Local Doom builds with Installer-configured drivers and a shared partition table."""
import json, os, re, subprocess, sys
from pathlib import Path
from local_firmware_release import PROFILES, ROOT, require, reference_table
from make_doom_update_zip import DOOM_PROJECT, DOOM_SLOT_SIZE, checked_image

def build(output):
    if os.environ.get('GITHUB_ACTIONS'):
        raise SystemExit('Local ESP-IDF builds only')
    idf = Path(os.environ['IDF_PATH'])
    table = reference_table(idf)
    folder = ROOT/'build/local-doom'
    folder.mkdir(parents=True,exist_ok=True)
    require(not output.exists(),'Choose an unused destination')
    complete = {}
    for profile,(video,lcd) in PROFILES.items():
        cmd=[sys.executable,str(idf/'tools/idf.py'),'-C',str(ROOT/'Doom'),'-B',str(folder),
             '-DFRESLEST_VGA_PROFILE='+video,'-DFRESLEST_LCD_MODEL='+str(lcd),'build']
        log=folder/(profile+'.log')
        with log.open('w') as f:
            result=subprocess.run(cmd,stdout=f,stderr=subprocess.STDOUT,
                                  env=dict(os.environ,IDF_COMPONENT_MANAGER='0',IDF_TARGET='esp32s3'))
        if result.returncode:
            errors=[s.strip() for s in log.read_text(errors='replace').splitlines()
                    if re.search(r'error:|CMake Error|FAILED:|undefined reference|overflowed|does not fit',s)]
            raise SystemExit('\n'.join(errors[:10]+[profile+' build failed']))
        sdk=json.loads((folder/'config/sdkconfig.json').read_text())
        require(sdk['IDF_TARGET']=='esp32s3' and sdk['SPIRAM_MODE_OCT'] and
                sdk['ESPTOOLPY_FLASHSIZE']=='16MB','Wrong Doom board')
        require((folder/'partition_table/partition-table.bin').read_bytes()==table,'Partition mismatch')
        binary=checked_image(folder/(DOOM_PROJECT+'.bin'),DOOM_PROJECT,DOOM_SLOT_SIZE,profile)
        require(b'fl_board\0' in binary and binary[144:176].split(b'\0')[0]==b'v5.4.4','Missing board loader or wrong SDK')
        complete[profile]=binary
        print(profile,'Doom OK',DOOM_SLOT_SIZE-len(binary),'bytes free')
    output.mkdir(parents=True)
    for profile,binary in complete.items():
        (output/(profile+'.bin')).write_bytes(binary)

if __name__=='__main__':
    build(Path(sys.argv[1]).resolve())
