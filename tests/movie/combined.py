"""Host bridge test for Files on SD/USB using the real FPM2 and JPEG parsers.
Requires the released cardcraft.fpm and a working FSV1 file. Mock only device
actions, execution of Xtensa instructions, display and the storage mount.
"""
import os, sys, subprocess as sp, tempfile
from pathlib import Path
here=Path(__file__).resolve().parent
OS=here.parents[1]/'OS'
src=OS/'freslest/src/freslest'
jpg=OS/'components/TJpgDecoder/src'
ui=(src/'app_files.cpp').read_text()
# Use the normal host adapters but retain the production .fpm/.fsv paths.
cut=ui.index('enum class Op')
cut=ui.rindex('#ifndef FRESLEST_FILES_HOST_TEST',0,cut)
ui=ui[:cut]+ui[cut:].replace('#ifndef FRESLEST_FILES_HOST_TEST','#if 1')
panel=(src/'fpm_panel.cpp').read_text()
panel=panel[panel.index('namespace fpm {'):].replace('EXT_RAM_BSS_ATTR ','')
test=r'''
#define FRESLEST_FILES_HOST_TEST 1
#include "files_host_platform.h"
#include "movie_frame.h"
#include "movie.h"
#include "fpm_panel.h"
#include "fpm2_format.h"
#include <filesystem>
#include <vector>
#include <string>
static int films=0, games=0;
static bool expectedSD;
static unsigned millis(){return 100;}
static void gfxInvalidate(){}
static void partyRefreshRegistry(){}
namespace party {
struct Plan{unsigned enabled;int preferred;};
Plan currentPlan(unsigned,unsigned,unsigned mask){return {mask,1};}
const char *targetName(unsigned i){return i==1?"SD":"USB";}}
namespace fpm {
const char *install(unsigned,const Program&,const uint8_t*,uint64_t){assert(false);return "";}
}
namespace fpm2 {
bool start(fpm::Panel *p){
 Layout l;assert(l.parse(p->native,p->image.size));
 std::vector<uint8_t> mem(l.ram);
 assert(l.load(p->native,mem.data(),Dbus+0x175140));
 assert(!strcmp(p->image.id(),"cardcraft"));games++;return true;
}
}
namespace movie {
const char *play(const char*path,bool sd,bool usb,uint32_t rev,bool *complete){
 if(complete)*complete=false;
 assert(sd==expectedSD && usb!=sd && !fpm::files.native);
 assert(usb?usbLocks==1 && rev==hostUsb.revision:!usbLocks);
 FILE*f=fopen(path,"rb");assert(f); Header h{};
 if(fread(&h,sizeof h,1,f)!=1||!h.valid()){fclose(f);return "Invalid FSV";}
 Layout d;d.setup(h,desktopClient,tft.width(),tft.height());
 std::vector<uint8_t> jpeg(h.limit()),work(TJPGD_WORKSPACE_SIZE);
 std::vector<int16_t> pcm(h.samples());
 Packet pkt{jpeg.data(),pcm.data(),0};
 assert(pkt.read(f,h));fclose(f);
 std::vector<uint16_t> pixels(d.w*d.h);
 Picture pic{pixels.data(),0};
 assert(d.decode(h,pkt,pic,work.data()));films++;return nullptr;
}
}
bool videoFileName(const char *name){return movie::isMovie(name);}
bool videoFromFiles(const char *path,unsigned volume,uint64_t id){
 bool sd=volume==1;
 assert(id==(sd?testIdentity:hostUsb.revision));
 if(!sd)assert(usbStorageLock());
 const char *err=movie::play(path,sd,!sd,uint32_t(id));
 if(!sd)usbStorageUnlock();
 return !err;
}
''' + ui + '\n'+panel+r'''
void press(Button &b){b.pressedEdge=true;filesLoop(0);b.pressedEdge=false;}
void choose(const char *name){
 assert(view==LIST);
 for(unsigned i=0;i<browser.count();i++)if(!strcmp(browser.entry(i)->name,name)){
  selected=i;press(bOk);assert(!usbLocks);return;
 }
 assert(false);
}
void startDrive(bool sd){
 testSd=true;hostUsb.state=UsbStorageState::Ready;hostUsb.revision++;
 expectedSD=sd;filesEnter();disk=sd?2:1;press(bOk);
 assert(view==LIST&&onSd==sd&&onUsb!=sd);
}
int main(int argc,char **argv){
 assert(argc==3&&fmui::prepareAtlas());sdRoot=argv[1];hostUsbRoot=argv[2];
 for(int d=0;d<3;d++)for(int i=0;i<2;i++){
  desktopClient=d==2;tft.w=d==0?320:480;
  bool sd=i==0;
  startDrive(sd);
  choose("first.FSV");assert(view==LIST);
  choose("cardcraft.fpm");assert(view==APPLICATION&&fpm::files.native);
  press(bOk);press(bBack);assert(view==LIST&&!fpm::files.native);
  choose("other.fsv");assert(view==LIST);
  choose("cardcraft.fpm");assert(view==APPLICATION&&fpm::files.native);
  if(sd){testSd=false;sdPollAt=0;filesLoop(3000);}
  else{hostUsb.state=UsbStorageState::Absent;++hostUsb.revision;filesLoop(0);}
  assert(!fpm::files.native&&view==DISKS&&!usbLocks);
  startDrive(sd);
  choose("other.fsv");assert(view==LIST);
  choose("bad.fsv");assert(view==ERROR_VIEW&&!usbLocks);
  printf("PASS %s %s: movie -> game load -> movie -> removal -> remount -> movie -> invalid file\n",
         d==0?"ILI9341":d==1?"ILI9488":"VGA",sd?"SD":"USB");
 }
 assert(films==18&&games==6);
}
'''
with tempfile.TemporaryDirectory() as td:
    p=Path(td)
    for name in ('sd','usb'):
        root=p/name
        root.mkdir()
        (root/'cardcraft.fpm').write_bytes(Path(sys.argv[1]).read_bytes())
        for k in ('first.FSV','other.fsv'):
            (root/k).write_bytes(Path(sys.argv[2]).read_bytes())
        (root/'bad.fsv').write_bytes(b'FSV1')
    (p/'test.cpp').write_text(test)
    flags=['-fsanitize=address','-O1','-g','-fno-pie','-I'+str(jpg),'-I'+str(OS/'tests/stubs'),'-I'+str(src)]
    sp.run(['gcc',*flags,'-c',jpg/'tjpgd.c','-o',p/'jpg.o'],check=True)
    sp.run(['g++','-std=c++17',*flags,'-no-pie',p/'test.cpp',src/'fpm2_reader.cpp',src/'file_browser.cpp',src/'fmui_atlas.cpp',p/'jpg.o','-lz','-lcrypto','-o',p/'test'],check=True)
    sp.run([p/'test',p/'sd',p/'usb'],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0:abort_on_error=1'))
