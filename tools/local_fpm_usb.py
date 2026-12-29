"""Create individual two-member USB ZIPs from validated local N16R8 releases."""
from pathlib import Path
from make_doom_update_zip import checked_image, _manifest, _write_package, OS_PROJECT, OS_SLOT_SIZE, DOOM_PROJECT, DOOM_SLOT_SIZE
from local_firmware_release import OS_VERSION, checksums
from release_version import DOOM_VERSION
import sys, subprocess, os, zipfile

def package(os_dir,doom_dir,dest):
    dest.mkdir(exist_ok=True,parents=True)
    outputs={}
    for profile, short in [('vga','VGA'),('ili9341','41'),('ili9488','88')]:
        for target in ['os','doom']:
            game=target=='doom'
            path=doom_dir/(profile+'.bin') if game else os_dir/('firmware'+('' if short=='VGA' else '-'+profile)+'.bin')
            project=DOOM_PROJECT if game else OS_PROJECT
            image=checked_image(path,project,DOOM_SLOT_SIZE if game else OS_SLOT_SIZE,profile)
            if image[48:80].split(b'\0')[0]!=(DOOM_VERSION if game else OS_VERSION).encode('ascii'):
                raise ValueError('Wrong firmware version: '+str(path))
            filename=dest/(target.upper()+short+'.ZIP')
            manifest='freslest-doom-update.json' if game else 'freslest-update.json'
            _write_package(filename,[(manifest,_manifest(target,image,profile,True)),
                ('firmware/'+project+'.bin',image)])
            with zipfile.ZipFile(filename) as z:
                if (len(z.namelist())!=2 or z.read('firmware/'+project+'.bin')!=image
                        or z.read(manifest)!=_manifest(target,image,profile,True)):
                    raise ValueError('Failed package readback: '+str(filename))
            outputs[filename.name]=filename.read_bytes()
            for model in [9341,9488]:
                for display in ['--lcd','--vga']:
                    # This legacy probe checks manifest board and active output.
                    # check_update_matrix.py also validates the installed OS profile.
                    expects=(model==(9488 if short=='88' else 9341))
                    if game:expects=display=='--vga' if short=='VGA' else display=='--lcd' and expects
                    probe=Path(__file__).resolve().parents[1]/'Doom/tests/host_build'/('update_output_probe_'+str(model))
                    res=subprocess.run([str(probe),str(filename),target,display],env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'),capture_output=True)
                    if res.returncode!=(0 if expects else 2):
                        raise RuntimeError((filename,model,display,res.stdout,res.stderr))
                    if expects:print(model,display,filename.name,res.stdout.decode().strip())
    (dest/'SHA256SUMS.txt').write_bytes(checksums(outputs))

if __name__=='__main__':
    package(*map(Path,sys.argv[1:]))
