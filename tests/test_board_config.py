"""Exercise Installer records with the actual OS/Doom flash reader on the host."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'installer'))
from board_config import Board, DEFAULT, GROUPS, numeric, PINS

HOST = r"""
#include <stdio.h>
#include <zlib.h>
#include <assert.h>
typedef struct {int flash_chip,address,size,erase_size;} esp_partition_t;
#define esp_flash_default_chip 1
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_OK 0
#define esp_rom_crc32_le crc32
static esp_partition_t part={1,0x12000,4096,4096};
static unsigned reads;
static const esp_partition_t *esp_partition_find_first(int t,int sub,const char *name){
 assert(t==1 && sub==0x41 && !strcmp(name,"fl_board"));return &part;
}
static int esp_partition_read(const esp_partition_t *p,int off,void *buf,size_t len){
 assert(p==&part && off==0 && len==48);++reads;
 return fread(buf,1,len,stdin)==len?0:-1;
}
#include "fl_board.c"
int main(int argc,char **argv){
 (void)argv;
 if(argc>1)part.address+=4096;
 fl_board_boot();fl_board_boot();
 assert(reads==(argc>1?0:1));
 return fwrite(fl_board(),1,48,stdout)==48?0:1;
}
"""


class Wiring(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp=tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        root=Path(temp.name)
        for name in ('esp_partition','esp_flash','esp_rom_crc'):
            (root/(name+'.h')).touch()
        (root/'reader.c').write_text('#include <string.h>\n'+HOST)
        cls.reader=root/'reader'
        subprocess.run(['gcc','-std=c11','-Wall','-Werror','-DFL_BOARD_TEST','-I'+str(root),
                        '-I'+str(ROOT/'common/board'),root/'reader.c','-lz','-o',cls.reader],check=True)

    def boot(self,record,*args):
        return subprocess.check_output([self.reader,*args],input=record)

    def test_all_profiles_and_modes(self):
        for display in ('ili9341','ili9488','vga'):
            board=Board(display)
            for mode in range(4):
                board.preset(mode)
                record=board.encode()
                self.assertEqual(self.boot(record),record)
                self.assertEqual(record[38],2 if display=='vga' else 0)
            board.restore()
            self.assertEqual(board.check()[2],list(DEFAULT.values()))
            board.enabled={board.primary}
            board.values['UP'],board.values['DOWN']='5','4'
            self.assertFalse(board.check()[0])
            record=board.encode()
            self.assertEqual(self.boot(record),record)
            self.assertEqual(record[8+PINS.index('MISO')],255)
            self.assertEqual(self.boot(record),record)
            board.enabled.clear()
            self.assertRaises(ValueError,board.encode)

    def test_entry_rules(self):
        for i in range(51):
            self.assertTrue(numeric(str(i)))
        for s in ('51','100','-1','+1','４','3.0',' 9','x'):
            self.assertFalse(numeric(s))
        board=Board('ili9341')
        self.assertEqual(len(GROUPS),9)
        self.assertEqual(board.values['SD_CS'],'0')
        for n in ['',*map(str,[19,20,*range(22,38),43,44,45,46,49,50])]:
            board.values['DC']=n
            self.assertRaises(ValueError,board.encode)
        board.restore('lcd')
        board.values['DC']='12'
        self.assertIn('SCK',board.check()[0][0])
        self.assertIn('DC',board.check()[0][0])
        board.restore('lcd')
        self.assertFalse(board.check()[0])
        board.values['OK'],board.values['HSYNC']='47','15'
        self.assertRaises(ValueError,board.encode)

    def test_corruption_and_unsupported_layout(self):
        board=Board('vga')
        board.preset(1)
        raw=board.encode()
        fallback=self.boot(b'')
        self.assertEqual(fallback[8:38],bytes(DEFAULT.values()))
        self.assertEqual(self.boot(raw,'wrong-offset'),fallback)
        for record in (raw[:-1],bytes(48),b'\xff'*48,raw[:42]+b'\xff\xff'+raw[44:]):
            self.assertEqual(self.boot(record),fallback)
        for idx,val in [(0,0),(4,2),(5,64),(6,0),(7,4),(8,12),(9,49),(38,3),(39,1)]:
            bad=bytearray(raw[:44])
            bad[idx]=val
            self.assertEqual(self.boot(bad+struct.pack('<I',zlib.crc32(bad))),fallback)


if __name__=='__main__':
    unittest.main()
