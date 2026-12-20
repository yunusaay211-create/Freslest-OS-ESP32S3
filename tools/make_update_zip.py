"""Create the USB update ZIP and matching manifest from the built OS image.

No third-party Python modules are needed. The package intentionally updates
only the inactive OS slot; Doom, WAD, LittleFS, NVS settings and saves stay installed.
"""
from pathlib import Path
import argparse,hashlib,json,struct,zipfile

root=Path(__file__).resolve().parents[1]
def make_package(output=None):
 image=(root/'firmware/freslest_os_s3.bin').read_bytes()
 if not 288<=len(image)<=0x1b0000 or image[0]!=0xe9 or struct.unpack_from('<H',image,12)[0]!=9:
  raise ValueError('Expected an ESP32-S3 OS image fitting the 0x1b0000 A/B OS slot')
 if image[3]>>4!=4 or image[23]!=1 or struct.unpack_from('<I',image,32)[0]!=0xabcd5432:
  raise ValueError('Expected a 16 MB image with an app descriptor and SHA256 digest')
 version=image[48:80].split(b'\0',1)[0].decode('ascii')
 project=image[80:112].split(b'\0',1)[0].decode('ascii')
 if project!='freslest_os_s3' or not version or any(not(c.isalnum() or c in '._-') for c in version):
  raise ValueError('The binary is not a versioned Freslest OS image')
 offset=24;checksum=0xef
 for _ in range(image[1]):
  if offset+8>len(image):raise ValueError('Truncated ESP segment')
  length=struct.unpack_from('<I',image,offset+4)[0];offset+=8
  if length>len(image)-offset:raise ValueError('Truncated ESP segment')
  for b in image[offset:offset+length]:checksum^=b
  offset+=length
 aligned=(offset+16)&~15
 if aligned+32!=len(image) or image[aligned-1]!=checksum or hashlib.sha256(image[:aligned]).digest()!=image[aligned:]:
  raise ValueError('ESP image checksum/digest mismatch')
 manifest={'format':'freslest-usb-update','format_version':2,'updater_min':2,
  'board':'esp32s3-n16r8-ili9488-buttons','layout':'freslest-s3-ab-v2','version':version,
  'image':{'file':'firmware/freslest_os_s3.bin','size':len(image),'sha256':hashlib.sha256(image).hexdigest()}}
 encoded=(json.dumps(manifest,indent=2)+'\n').encode('utf-8')
 (root/'freslest-update.json').write_bytes(encoded)
 output=Path(output) if output else root/'updates'/('Freslest-Update-'+version+'.zip')
 output.parent.mkdir(parents=True,exist_ok=True)
 with zipfile.ZipFile(output,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as package:
  package.writestr('freslest-update.json',encoded)
  package.writestr('firmware/freslest_os_s3.bin',image)
  package.writestr('README.txt',
   'Freslest '+version+' - ESP32-S3 N16R8 / ILI9488 / physical buttons\n\n'
   'Use a matching A/B v2 installation. Back up files and saves before updating.\n'
   'For a new board use the full Windows installer first.\n'
   'Keep this ZIP intact at the root of a FAT16/FAT32 USB drive.\n'
   'In USB Update, check the OS version and display profile, then press OK.\n'
   'Keep power connected until the device has restarted.\n'
   'Only the inactive OS slot is updated. Doom, WAD, files and saves are retained.\n'
   'Verify the SHA-256 digest and use a package from a trusted publisher.\n')
 with zipfile.ZipFile(output) as package:
  if package.testzip() is not None:raise ValueError('ZIP verification failed')
 print(output)
 return output

if __name__=='__main__':
 parser=argparse.ArgumentParser(description='Make a compatible Freslest USB update ZIP from firmware/freslest_os_s3.bin')
 parser.add_argument('--output',type=Path)
 make_package(parser.parse_args().output)
