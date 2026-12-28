#ifdef FRESLEST_FILES_HOST_TEST
#include "files_host_platform.h"
#else
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "apps.h"
#include "storage_init.h"
#include <LittleFS.h>
#include "frestore.h"
#include "party_storage.h"
#include "fpm_panel.h"
#include "party_link.h"
#include <esp_attr.h>
#include "coreboost.h"
#endif
#include "desktop.h"
#include "flash_capacity.h"
#include "file_browser.h"
#include "usb_storage.h"
#include "storage_io.h"
#include "text_entry.h"
#include <algorithm>
#include <atomic>
#include <new>
#include <cstring>
#include "ui_canvas.h"
#ifndef FRESLEST_INTERNAL_ROOT
#define FRESLEST_INTERNAL_ROOT "/littlefs"
#endif
namespace {
// Directory entries and the two-page read-ahead cache never feed DMA.
#ifndef FRESLEST_FILES_HOST_TEST
alignas(FileBrowser) EXT_RAM_BSS_ATTR unsigned char browserMemory[sizeof(FileBrowser)];
FileBrowser &browser = *new (browserMemory) FileBrowser;
#else
FileBrowser browser;
#endif
enum View { DISKS, LIST, ACTIONS, DETAILS, TEXT, DELETE_CONFIRM, ERROR_VIEW, APPLICATION };
View view = DISKS;
unsigned selected = 0, top = 0, action = 0, page = 0;
bool confirmDelete = false, more = false, ready = false;
bool onUsb=false,onSd=false,sdPresent=false;
uint64_t sdIdentity=0;
SdState sdState=SdState::Disabled;
unsigned disk=0;
uint32_t diskRevision=0;
size_t used = 0, total = 0;
char preview[FileBrowser::TEXT_PAGE + 1], message[96];
constexpr unsigned ROWS = 6;
constexpr int SidebarX = 12, SidebarW = 128, DesktopListX = 156, ListRight = 464;
struct StorageAccess {
  bool usb,sd,ok;
  StorageAccess(bool useUsb,bool useSd):usb(useUsb),sd(useSd),
    ok(usb ? usbStorageLock() : !sd || freslestSdAcquire()) {}
  ~StorageAccess(){
    if(ok && usb)usbStorageUnlock();
    if(ok && sd)freslestSdRelease();
  }
};
#ifndef FRESLEST_FILES_HOST_TEST
uint64_t installMedia[3]={1,0,0};
#endif
enum Action { OpenFile, Info, Delete, Copy, Move, Paste, Rename, NewFolder, Refresh, ActionCount };
constexpr const char *actions[]={"Open","Details","Delete","Copy","Move","Paste here","Rename","New folder","Refresh"};
int ax(unsigned i){return 14+int(i/3)*153;}
int ay(unsigned i){return 121+int(i%3)*42;}
struct Clipboard {
  char source[termfs::Path]{};
  uint64_t generation=0;
  bool move=false;
} clip;
termfs::Request transfer;
std::atomic<bool> cancelIo{false};
int transferError=0;
bool editing=false;
enum class Op { Transfer, Root, Refresh, Parent, Directory, Preview, Remove, NextBatch, PreviousBatch
#ifndef FRESLEST_FILES_HOST_TEST
, AppRead, AppInstall
#endif
 };
struct FileRequest {
  Op op; unsigned index, page; bool usb; uint32_t revision;bool sd;uint64_t identity;
} request;
bool pending=false, discard=false, resultOk=false, resultMore=false, mountAvailable=false;
std::atomic<bool> finished{false};
size_t resultUsed=0,resultTotal=0;
void work(void *) {
  if(request.op==Op::Transfer){
    transferError=storage::run(transfer,cancelIo);
    resultOk=!transferError;
    mountAvailable=true;
  }else{
#ifndef FRESLEST_FILES_HOST_TEST
    if(request.op==Op::AppInstall){
      const auto target=installMedia[request.page];
      fpm::files.status=target?fpm::install(request.page,fpm::files.image,fpm::files.native,target):"Storage changed";
      mountAvailable=resultOk=true;
    }else
#endif
    {
    StorageAccess access(request.usb,request.sd);
    mountAvailable=access.ok && (request.usb ? usbStorageInfo().revision==request.revision : request.sd ? freslestSdVerify(request.identity) : freslestStorageEnsure());
    resultOk=mountAvailable;
    if(resultOk)switch(request.op){
    case Op::Transfer:break;
    case Op::Root:
      browser.selectMount(request.usb?usbStorageRoot():request.sd?freslestSdRoot():FRESLEST_INTERNAL_ROOT);
      resultOk=browser.refresh(); break;
    case Op::Refresh: resultOk=browser.refresh();break;
    case Op::NextBatch:case Op::PreviousBatch:resultOk=browser.changeBatch(request.op==Op::NextBatch);break;
    case Op::Directory: resultOk=browser.openDirectory(request.index);break;
    case Op::Parent: resultOk=browser.parent();break;
    case Op::Remove:
      resultOk=(!request.sd || !freslestSdReadOnly()) && (!request.usb || !usbStorageInfo().readOnly)
               && browser.removeEntry(request.index);
      break;
#ifndef FRESLEST_FILES_HOST_TEST
    case Op::AppRead:{
      char path[FileBrowser::PATH_SIZE+64];
      resultOk=browser.entryPath(request.index,path,sizeof path) && fpm::files.read(path);
      break;
    }
    case Op::AppInstall:break;
#endif
    case Op::Preview:
      if(request.page==0)browser.endPreview();
      resultOk=browser.textPage(request.index,request.page,preview,sizeof(preview),resultMore);break;
    }
    if(resultOk && !request.usb && !request.sd && request.op!=Op::Preview){
      resultTotal=LittleFS.totalBytes();resultUsed=LittleFS.usedBytes();
    }
    }
  } // The requesting task never owns the worker's filesystem mutex.
#ifndef FRESLEST_FILES_HOST_TEST
  if(resultOk && request.op==Op::AppRead){
    // The native loader only installs to SD and USB. Keep the same mask for
    // keyboard, pointer and the destination validation in fpm::install.
    installMedia[1]=party::mediaIdentity(1,false);
    installMedia[2]=usbStorageInfo().revision;
    auto plan=party::currentPlan(fpm::files.image.size,0,fpm::files.native?6:7);
    fpm::files.installMask=plan.enabled;
    fpm::files.volume=plan.preferred<0?0:unsigned(plan.preferred);
  }
#endif
  finished.store(true);
  vTaskDelete(nullptr);
}
void label(int x, int y, const char *text, unsigned size = 1) {
  int px=uiCanvasX(x),py=uiCanvasY(y);
  int width=tft.width()-px-8;
  if(y==274)width=uiCanvasX(140)-px;
  if(y==278&&view==LIST)width=uiCanvasX(350)-px;
  if(size>1)fmui::label({px,py,width,16},text,TH().text,TH().bg);
  else fmui::mono({px,py,width,10},text,TH().dim,TH().bg);
}
void button(int x,int y,int w,const char *text,bool active) {
  auto r=uiBox(x,y,w,28);
  if(w>200)fmui::row(r,uiLabel(text),active);
  else fmui::button(r,uiLabel(text),active);
}
const char *volumeName(unsigned v){return uiLabel(v==0?"Internal":v==1?"USB":"SD Card");}
bool available(unsigned v){return v==0?true:v==1?usbStorageInfo().state==UsbStorageState::Ready:sdPresent;}
int tabX(unsigned v){return v==0?12:v==1?204:108;}
void tabs(){
    for(unsigned v=0;v<3;++v)button(tabX(v),48,90,volumeName(v),v==disk);
}
void drawFolderGrid(){
    char text[72];
    tabs();
    snprintf(text,sizeof(text),"%s %.45s",volumeName(disk),view==LIST?browser.path():"/");label(16,84,text);
    if(view==DISKS){
        fmui::label(uiBox(16,115,448,27),uiLabel("Select a storage volume"),TH().text,TH().bg);
        if(disk==0){
            const uint32_t bytes=systemFlashBytes();
            if(bytes)snprintf(text,sizeof(text),uiLabel("Physical flash: %u MiB"),unsigned(bytes>>20));
            else snprintf(text,sizeof(text),"%s",uiLabel("Physical flash: unavailable"));
            fmui::row(uiBox(16,148,448,34),text,false);
            const auto files=fres3Snapshot(0);
            if(files.mounted && !files.total)snprintf(text,sizeof(text),"%s",uiLabel("Space unknown"));
            else if(files.mounted)snprintf(text,sizeof(text),uiLabel("Files: %u / %u KiB free"),unsigned(files.free>>10),unsigned(files.total>>10));
            else snprintf(text,sizeof(text),"%s",uiLabel("Internal files: unavailable"));
            fmui::row(uiBox(16,186,448,34),text,false);
        } else {
            fmui::row(uiBox(16,148,448,34),disk==1?usbStorageInfo().message:uiLabel(freslestSdInfo().message),false);
            if(disk==1 && !usbInputHostMode())button(16,230,300,"Switch to USB host",false);
            else button(16,196,202,"Rescan",false);
        }
        return;
    }
    if(!browser.count())label(16,130,uiLabel("This folder is empty"));
    for(unsigned row=0;row<ROWS && top+row<browser.count();++row){
        const auto *entry=browser.entry(top+row);int x=12+(row%3)*154,y=109+(row/3)*71;
        uint16_t bg=selected==top+row?TH().selbg:TH().panel;
        auto r=uiBox(x,y,146,66);
        fmui::panel(r,bg);
        fmui::symbol(r.x+(r.w-24)/2,r.y+(r.h-40)/2,entry->directory?fmui::Files:
#ifndef FRESLEST_FILES_HOST_TEST
                     videoFileName(entry->name)?fmui::Video:
                     fpm::packageName(entry->name)?fmui::Party:
#endif
                     fmui::Note,
                     entry->directory?TH().accent:TH().dim,bg);
        fmui::label({r.x+4,r.y+(r.h-40)/2+25,r.w-8,15},entry->name,TH().text,bg,fmui::Center);
    }
    snprintf(text,sizeof(text),"%u-%u  %s",browser.count()?browser.offset()+top+1:0,browser.offset()+std::min(top+ROWS,browser.count()),browser.hasNextBatch()?"More":"");
    label(14,274,text);button(145,263,76,uiLabel("Prev"),false);button(229,263,76,uiLabel("Next"),false);button(355,263,108,uiLabel("Actions"),false);
}
void draw() {
#ifndef FRESLEST_FILES_HOST_TEST
  if(view==APPLICATION){fpm::files.paint(true);return;}
  // A removed drive or cancelled preview can skip BACK. Recover the native
  // package buffer before allocating movie frames, once file I/O has stopped.
  if(!pending && fpm::files.native)fpm::files.release();
#endif
  const bool desktop=desktopHasWindow();
  const bool sidebar=false;
  const int contentX=sidebar?DesktopListX:16;
  const int driveX=desktop?DesktopListX:20, driveW=460-driveX;
  tft.fillScreen(TH().bg);
  drawHeader("Files");
  clearBody();
  drawFooter(view == DISKS ? "OK Open/Retry  FIRE Eject" : view == LIST ? "OK Open  FIRE Actions" : "OK Select",
             view == DISKS ? (desktop?"BACK Close":"BACK Apps") : view == LIST ? "BACK Parent / Disks" : "BACK Cancel");
  if(desktop && (view==DISKS || (view==LIST && ready))){drawFolderGrid();return;}

  char text[80];
  if(view==DISKS){
    UsbStorageInfo usb=usbStorageInfo();
    label(driveX,56,desktop?"Hard Disk Drives":"Disks",2);
    button(driveX,96,driveW,"C:  Internal flash",disk==0);

    label(driveX+10,134,freslestStorageStatus());
    button(driveX,164,driveW,"D:  USB drive",disk==1);
    if(usb.present()){

      if(usb.state==UsbStorageState::Ready){
        if(usb.readOnly)snprintf(text,sizeof(text),"%s",uiLabel("USB read only"));
        else if(usb.bytes)snprintf(text,sizeof(text),"FAT16/FAT32 | Drive capacity: %llu MB",(unsigned long long)(usb.bytes/(1024*1024)));
        else snprintf(text,sizeof(text),"FAT USB drive ready");
        label(driveX+10,202,text);
      }else label(driveX+4,202,uiLabel(usb.message));
    }else label(driveX+4,202,uiLabel(usb.message));
    button(driveX,224,driveW,sdPresent?(freslestSdReadOnly()?"E:  SD Card read only":"E:  SD Card ready"):"E:  SD Card offline",disk==2);
    if(!usbInputHostMode() && disk==1)label(driveX,260,"FIRE: Switch to USB host");
    else label(driveX,260,uiLabel(freslestSdInfo().message));
    return;
  }
  if(onUsb)snprintf(text,sizeof(text),"D: USB drive | FAT16/FAT32");
  else if(onSd)snprintf(text, sizeof(text), "SD Card");
  else snprintf(text, sizeof(text), "Internal files | %u / %u KiB used",
           (unsigned)(used / 1024), (unsigned)(total / 1024));
  label(contentX, 48, text);
  snprintf(text, sizeof(text), "%c:%.*s",onUsb?'D':onSd?'E':'C',sidebar?49:70,browser.path());
  label(contentX, 64, text);
  if (!ready) {
    const int x=contentX+4;
    label(x, 112, "Storage unavailable", 2);
    snprintf(text,sizeof(text),"%.*s",sidebar?49:72,onUsb?usbStorageInfo().message:onSd?freslestSdInfo().message:freslestStorageStatus());
    label(x, 152, text);
    snprintf(text,sizeof(text),"%.*s",sidebar?49:72,browser.error());
    label(x, 182, text);
    button(x, 230, 160, "OK: Retry", true);
    return;
  }
  if(view==ERROR_VIEW){
    fmui::label(uiBox(20,140,440,26),message,TFT_RED,TH().bg);label(20,186,"OK / BACK: return to files");return;
  }
  if (view == LIST) {
    if (!browser.count()) {
      label(contentX+14, 120, "This folder is empty", 2);
      label(contentX+14, 156, "BACK opens the parent folder.");
    }
    for (unsigned row = 0; row < ROWS && top + row < browser.count(); row++) {
      unsigned i = top + row;
      const auto *e = browser.entry(i);
      bool sel = i == selected;
      int y = 84 + row * 30;
      fmui::row(uiBox(contentX,y,ListRight-contentX,28),e->name,sel,e->directory?"Folder":nullptr);
    }

    snprintf(text, sizeof(text), "%u items | L/R Page%s", browser.count(),
             browser.truncated() ? " | List limited" : "");
    label(contentX+4, 278, text);
    if (!desktop) button(358, 268, 106, "Actions", false);
    return;
  }
  const auto *e = browser.entry(selected);
  if(view==ACTIONS){
    label(20,88,e?e->name:browser.path(),2);
    for(unsigned i=0;i<ActionCount;++i)button(ax(i),ay(i),143,actions[i],action==i);
    if(clip.source[0])label(20,252,clip.source);
    return;
  }
  if(!e){view=LIST;draw();return;}
  snprintf(text, sizeof(text), "%.36s", e->name);
  label(20,84,text,2);
  if(view==DETAILS){

    label(24, 124,
          e->directory               ? "Type: folder"
          : browser.isText(selected) ? "Type: text file"
                                     : "Type: binary file");
    snprintf(text, sizeof(text), uiLabel("Size: %lu bytes"), (unsigned long)e->bytes);
    label(24, 148, text);
    label(24, 178, onUsb?"Location: USB FAT":onSd?"Location: SD Card":"Location: internal LittleFS");
    label(24, 202, onUsb?"USB drive files are separate from internal storage.":"Note: C:/note.txt | NES: C:/games/nes");
    label(24, 232, "DFPlayer microSD is managed separately.");
  } else if (view == TEXT) {
    // Fixed byte pages show every byte, even when a file has many short lines.
    size_t n = strlen(preview);
    for (unsigned row = 0; row < 12 && row * (uiCanvasCompact()?46u:64u) < n; row++) {
      char line[65] = {};
      size_t columns=uiCanvasCompact()?46:64;
      size_t offset=row*columns,length=std::min<size_t>(columns,n-offset);
      memcpy(line, preview + offset, length);
      for (size_t i = 0; i < length; i++)
        if (line[i] == '\n' || line[i] == '\r' || line[i] == '\t')
          line[i] = ' ';
      fmui::mono({uiCanvasX(20),uiCanvasY(109)+int(row)*(uiCanvasCompact()?10:13),tft.width()-2*uiCanvasX(20),10},line,TH().text,TH().bg);
    }
    snprintf(text, sizeof(text), "Page %u | L/R Page%s", page + 1,
             more ? " | More" : " | End");
    label(20, 278, text);
  } else if (view == DELETE_CONFIRM) {
    label(24, 132,
          uiLabel(e->directory ? "Delete this empty folder?"
                       : "Permanently delete this file?"),
          2);
    fmui::label(uiBox(24,151,432,19),e->name,TH().accent,TH().bg);
    label(24, 176, uiLabel("This cannot be undone. BACK cancels."));
    button(40, 218, 180, "Cancel", !confirmDelete);
    button(260, 218, 180, "Delete", confirmDelete);
  }
}
void submit(Op op,unsigned targetPage=0);
void showError(const char *msg){
  snprintf(message,sizeof(message),"%.95s",uiLabel(msg));view=ERROR_VIEW;ready=true;draw();
}
void finishRequest(){
  pending=false;
  if(discard || (request.usb && usbStorageInfo().revision!=request.revision) || (request.sd && (!freslestSdMounted() || party::mediaIdentity(1,false)!=request.identity))){
    discard=false;view=DISKS;browser.selectMount(FRESLEST_INTERNAL_ROOT);draw();return;
  }
  if(!mountAvailable){
    // A held USB lease or a brief CID check is not a removal.
    if(request.op==Op::Root){view=DISKS;draw();}
    else showError("Storage busy. Retry.");
    return;
  }
  if(request.op==Op::Transfer){
    if(transferError){
      showError(transferError==ENOSPC?"Not enough space":transferError==EEXIST?"Name already exists":
                transferError==EROFS?"Read only":transferError==ENODEV?"Storage changed":
                transferError==EACCES?"Protected path":"File operation failed");
    }else{
      if(action==Paste)clip.source[0]=0;
      submit(Op::Refresh);
    }
    return;
  }
#ifndef FRESLEST_FILES_HOST_TEST
  if(request.op==Op::AppRead || request.op==Op::AppInstall){
    if(!resultOk){
      snprintf(message,sizeof(message),"%s",uiLabel("Invalid or incompatible FPM package."));
      view=ERROR_VIEW;
    }
    else {
      if(request.op==Op::AppRead)fpm::files.open(false);
      else partyRefreshRegistry();
      view=APPLICATION;
    }
    ready=true;draw();return;
  }
#endif
  if(!resultOk){
    snprintf(message,sizeof(message),"%.95s",*browser.error()?browser.error():"Storage busy or unavailable. Retry.");
    view=ERROR_VIEW;ready=true;
  }else{
    ready=true;
    total=resultTotal;used=resultUsed;
    if(request.op==Op::Preview){view=TEXT;page=request.page;more=resultMore;}
    else{
      view=LIST;
      selected=request.op==Op::Remove && browser.count()?std::min(selected,browser.count()-1):0;
      if(request.op==Op::PreviousBatch && browser.count())selected=browser.count()-1;
      top=selected/ROWS*ROWS;
    }
  }
  draw();
}
void submit(Op op,unsigned targetPage){
  request={op,selected,targetPage,onUsb,diskRevision,onSd,sdIdentity};
  finished.store(false);cancelIo=false;pending=true;
  unsigned stack=op==Op::Transfer?8192:6144;
#ifndef FRESLEST_FILES_HOST_TEST
  if(op==Op::AppRead || op==Op::AppInstall)stack=8192;
#endif
  if(!boost::ioHeadroom(stack) || xTaskCreatePinnedToCore(work,"files_io",stack,nullptr,2,nullptr,boost::ioCore())!=pdPASS){
    pending=false;ready=true;view=ERROR_VIEW;
    strcpy(message,"Not enough memory to start file operation.");draw();return;
  }
  if(finished.load()){finishRequest();return;}
  clearBody(); label(22,120,uiLabel("Working...  BACK to leave"));
}
void open(){
  const auto *e=browser.entry(selected);
  if(!e)return;
  if(e->directory)submit(Op::Directory);
#ifndef FRESLEST_FILES_HOST_TEST
  else if(videoFileName(e->name)){
    char file[FileBrowser::PATH_SIZE+64];
    if(!browser.entryPath(selected,file,sizeof(file)) ||
       !videoFromFiles(file,onSd?1:onUsb?2:0,onSd?sdIdentity:onUsb?diskRevision:1)){
      strcpy(message,"Cannot open video. Check drive and windows.");view=ERROR_VIEW;draw();
    }
  }
  else if(const char *dot=strrchr(e->name,'.');dot && !strcasecmp(dot,".wav")){
    char file[FileBrowser::PATH_SIZE+64];
    if(!browser.entryPath(selected,file,sizeof(file)) ||
       !musicFromFiles(file,onSd?1:onUsb?2:0,onSd?sdIdentity:onUsb?diskRevision:1))
        showError("Cannot read PCM WAV");
  }
  else if(fpm::packageName(e->name))submit(Op::AppRead);
#endif
  else if(browser.isText(selected))submit(Op::Preview);
  else {view=DETAILS;draw();}
}
int currentVolume(){return onSd?1:onUsb?2:0;}
uint64_t currentToken(){return onSd?sdIdentity:onUsb?diskRevision:1;}
bool makePath(const char *name,char (&path)[termfs::Path]){
  if(!name||!*name||strpbrk(name,"/\\"))return false;
  char cwd[termfs::Path];
  int n=snprintf(cwd,sizeof(cwd),"%s%s",termfs::alias(currentVolume()),
                 strcmp(browser.path(),"/")?browser.path():"");
  return n>0 && n<int(sizeof(cwd)) && termfs::resolve(cwd,name,path);
}
void fileAction(){
  auto *e=browser.entry(selected);
  if(action==Refresh){submit(Op::Refresh);return;}
  if(action==Paste){
    if(!clip.source[0]){showError("Select Copy or Move first");return;}
    int src=termfs::volume(clip.source);
    if(src<0 || storage::generation(src)!=clip.generation){showError("Storage changed");return;}
    transfer={};transfer.op=clip.move?termfs::Move:termfs::Copy;
    strcpy(transfer.from,clip.source);
    if(!makePath(strrchr(clip.source,'/')+1,transfer.to)){showError("Invalid path");return;}
    transfer.media[src]=clip.generation;
    transfer.media[currentVolume()]=currentToken();
    submit(Op::Transfer);return;
  }
  if(!e && action!=NewFolder){showError("Select a file");return;}
  if(action==Rename||action==NewFolder){
    textEntryBegin(uiLabel(actions[action]),action==Rename?e->name:"",FileBrowser::NAME_SIZE-1);
    editing=true;return;
  }
  if(action==Copy||action==Move){
    if(e->directory && action==Copy){showError("Select a file");return;}
    if(!makePath(e->name,clip.source)){clip.source[0]=0;showError("Invalid path");return;}
    clip.generation=currentToken();clip.move=action==Move;view=LIST;draw();return;
  }
  if(action==OpenFile)open();
  else{view=action==Info?DETAILS:DELETE_CONFIRM;confirmDelete=false;draw();}
}
void finishName(){
  char name[FileBrowser::NAME_SIZE];
  auto result=textEntryTakeResult(name,sizeof(name));
  if(result==TextEntryResult::None)return;
  editing=false;
  if(result!=TextEntryResult::Accepted){view=LIST;draw();return;}
  transfer={};transfer.media[currentVolume()]=currentToken();
  auto *e=browser.entry(selected);
  transfer.op=action==Rename?termfs::Move:termfs::Make;
  if(action==Rename?(!e || !makePath(e->name,transfer.from) || !makePath(name,transfer.to)):
        !makePath(name,transfer.from)){showError("Invalid path");return;}
  submit(Op::Transfer);
}
} // namespace
void filesEnter() {
  discard=pending;editing=false;clip.source[0]=0;sdState=freslestSdInfo().state;
  if(usbInputHostMode())usbStorageBegin();
  view=DISKS;onUsb=onSd=false;disk=0;sdPresent=freslestSdMounted();sdIdentity=sdPresent?party::mediaIdentity(1,false):0;
  selected = top = 0;ready=!pending && freslestStorageEnsure();
  diskRevision=usbStorageInfo().revision;
  draw();
}
void filesLoop(uint32_t) {

  if(pending){
    if(finished.load())finishRequest();
    else if(bBack.pressed()){cancelIo=true;discard=true;enterApp(APP_APPS);}
    return;
  }
  const bool desktop=desktopHasWindow();
  const int driveX=desktop?DesktopListX:20, listX=desktop?DesktopListX:16;
  UsbStorageInfo usb=usbStorageInfo();
  if(usb.revision!=diskRevision){
    diskRevision=usb.revision;
    if(onUsb&&view!=DISKS){onUsb=false;view=DISKS;browser.selectMount(usbStorageRoot());selected=top=0;}
    
    if(view==DISKS)draw();
  }
  const auto currentSd=freslestSdInfo().state;
  uint64_t identity=freslestSdIdentity();
  if(currentSd!=sdState || identity!=sdIdentity){
    sdState=currentSd;sdPresent=identity!=0;sdIdentity=identity;
    if(onSd && view!=DISKS){
      onSd=false;disk=2;view=DISKS;browser.selectMount(freslestSdRoot());
    }
    if(view==DISKS)draw();
  }
  if(editing){
    if(view==ACTIONS)finishName();
    else{char old[FileBrowser::NAME_SIZE];textEntryTakeResult(old,sizeof(old));editing=false;}
    return;
  }
#ifndef FRESLEST_FILES_HOST_TEST
  if(view==APPLICATION){
    if(bBack.pressed() || usbPointer.rightClick){fpm::files.release();view=LIST;draw();}
    else if(fpm::files.input(true))submit(Op::AppInstall,fpm::files.volume);
    return;
  }
#endif
  if(desktop && (view==DISKS||view==LIST)){
    for(unsigned v=0;v<3;++v)if(uiCanvasHit(tabX(v),48,90,28)){
      if(!available(v)){disk=v;onSd=onUsb=false;view=DISKS;draw();return;}
      disk=v;onSd=v==2;onUsb=v==1;selected=top=0;submit(Op::Root);return;
    }
    if(view==LIST){
      for(unsigned i=0;i<ROWS && top+i<browser.count();++i){
        int x=12+(i%3)*154,y=109+(i/3)*71;
        if(uiCanvasHit(x,y,146,66)){selected=top+i;open();return;}
        if(usbPointer.rightClick && uiCanvasPointerX()>=x&&uiCanvasPointerX()<x+146&&uiCanvasPointerY()>=y&&uiCanvasPointerY()<y+66){
          selected=top+i;view=ACTIONS;action=0;draw();return;
        }
      }
      if(uiCanvasHit(355,263,108,28)){view=ACTIONS;action=0;draw();return;}
    }
  }
  if(view==DISKS){
    if(bBack.pressed()||usbPointer.rightClick){enterApp(APP_APPS);return;}
    if(disk==1&&!usbInputHostMode()&&(bFire.pressed()||uiCanvasHit(driveX,250,300,28))){usbInputSwitchMode(false);return;}
    bool ok=bOk.pressed(),changed=false;
    if((bUp.pressed()||bDown.pressed()||bLeft.pressed()||bRight.pressed()) ){
      disk=(disk+1)%3;changed=true;}
    if(!desktop&&uiCanvasHit(driveX,96,460-driveX,28)){disk=0;ok=true;}
    if(!desktop&&uiCanvasHit(driveX,164,460-driveX,28)){disk=1;ok=true;}
    if(!desktop&&uiCanvasHit(driveX,224,460-driveX,28)){disk=2;ok=true;}
    if(bFire.pressed()){
      if(disk==1 && usb.present())usbStorageEject();
      if(disk==2 && sdPresent)freslestSdEject();
      return;
    }
    if(changed)draw();
    if(desktop && disk==1 && !usbInputHostMode() && uiCanvasHit(16,230,300,28)){usbInputSwitchMode(false);return;}
    if(desktop && disk && uiCanvasHit(16,196,202,28))ok=true;
    if(!ok)return;
    if(disk==2 && !sdPresent){freslestSdRetry();draw();return;}
    if(disk==1&&usb.state!=UsbStorageState::Ready){
      if(usbInputHostMode())usbStorageRetry();
      return;
    }
    onUsb=disk==1;onSd=disk==2;selected=top=0;submit(Op::Root);return;
  }
  if (desktop && view == LIST && uiCanvasHit(12,80,140,22)) {
    view=DISKS;disk=onSd?2:onUsb?1:0;draw();return;
  }
  if (usbPointer.rightClick) {
    if (!desktop && view == LIST && uiCanvasPointerX() >= listX && uiCanvasPointerX() < ListRight &&
        uiCanvasPointerY() >= 84 && uiCanvasPointerY() < 264) {
      unsigned i = top + (uiCanvasPointerY() - 84) / 30;
      if (i < browser.count()) {
        selected = i;
        view = ACTIONS;
        action = 0;
        draw();
        return;
      }
    }
    bBack.pressedEdge = true;
  }
  if (bBack.pressed()) {
    if (view != LIST) {
      view = LIST;
      draw();
      return;
    }
    if (strcmp(browser.path(), "/")) {
      submit(Op::Parent);
      return;
    }
    view=DISKS;disk=onSd?2:onUsb?1:0;draw();
    return;
  }
  if (!ready) {
    if (bOk.pressed() || uiCanvasHit(view==LIST?listX+4:20, 230, 160, 28)) {
      submit(Op::Refresh);
    }
    return;
  }
  bool ok = bOk.pressed(), changed = false;
  if (view == LIST) {
    unsigned count = browser.count();
    if (!count) {
      if(bFire.pressed()||uiCanvasHit(358,268,106,28)){
        view=ACTIONS;action=clip.source[0]?Paste:NewFolder;draw();return;
      }
      if (ok) {
        submit(Op::Refresh);
      }
      return;
    }
    if (bUp.pressed() || usbPointer.wheel > 0) {
      if(!selected && browser.offset()){submit(Op::PreviousBatch);return;}
      selected = selected ? selected - 1 : count - 1;
      changed = true;
    }
    if (bDown.pressed() || usbPointer.wheel < 0) {
      if(selected+1>=count && browser.hasNextBatch()){submit(Op::NextBatch);return;}
      selected = (selected + 1) % count;
      changed = true;
    }
    if (bLeft.pressed() || (desktop && uiCanvasHit(145,263,76,28))) {
      if(selected<ROWS && browser.offset()){submit(Op::PreviousBatch);return;}
      selected = selected >= ROWS ? selected - ROWS : 0;
      changed = true;
    }
    if (bRight.pressed() || (desktop && uiCanvasHit(229,263,76,28))) {
      if(selected+ROWS>=count && browser.hasNextBatch()){submit(Op::NextBatch);return;}
      selected = std::min(selected + ROWS, count - 1);
      changed = true;
    }
    if (!desktop && uiCanvasHit(listX, 84, ListRight-listX, ROWS * 30)) {
      unsigned i = top + (uiCanvasPointerY() - 84) / 30;
      if (i < count) {
        selected = i;
        ok = true;
      }
    }
    if (changed) {
      top = selected / ROWS * ROWS;
      draw();
    }
    if (bFire.pressed() || (desktop?uiCanvasHit(20,130,112,28):uiCanvasHit(358,268,106,28))) {
      view = ACTIONS;
      action = 0;
      draw();
      return;
    }
    if (ok)
      open();
  } else if (view == ACTIONS) {
    unsigned previous=action;
    if(bUp.pressed())action=(action+ActionCount-1)%ActionCount;
    if(bDown.pressed())action=(action+1)%ActionCount;
    if(bLeft.pressed())action=(action+ActionCount-3)%ActionCount;
    if(bRight.pressed())action=(action+3)%ActionCount;
    for(unsigned i=0;i<ActionCount;++i)if(uiCanvasHit(ax(i),ay(i),143,28)){action=i;ok=true;}
    if(ok)fileAction();
    else if(previous!=action)draw();
  } else if (view == DELETE_CONFIRM) {
    if (bLeft.pressed() || bRight.pressed()) {
      confirmDelete = !confirmDelete;
      draw();
    }
    if (uiCanvasHit(40, 218, 180, 28)) {
      confirmDelete = false;
      ok = true;
    }
    if (uiCanvasHit(260, 218, 180, 28)) {
      confirmDelete = true;
      ok = true;
    }
    if (ok) {
      if(confirmDelete)submit(Op::Remove);
      else {view=LIST;draw();}
    }
  } else if (view == TEXT) {
    bool next = bRight.pressed() && more, prev = bLeft.pressed() && page;
    if (next || prev) {
      submit(Op::Preview,next?page+1:page-1);return;
    }
    if (ok) {
      view = ACTIONS;
      action = 0;
      draw();
    }
  } else if (ok) {
    view = LIST;
    draw();
  }
}

bool filesBusy(){return pending&&!finished.load();}
