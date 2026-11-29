#ifdef FRESLEST_FILES_HOST_TEST
#include "files_host_platform.h"
#else
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "apps.h"
#include "storage_init.h"
#include <LittleFS.h>
#include <esp_attr.h>
#include "coreboost.h"
#endif
#include "desktop.h"
#include "file_browser.h"
#include "usb_storage.h"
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
enum View { DISKS, LIST, ACTIONS, DETAILS, TEXT, DELETE_CONFIRM, ERROR_VIEW };
View view = DISKS;
unsigned selected = 0, top = 0, action = 0, page = 0;
bool confirmDelete = false, more = false, ready = false;
bool onUsb=false;
unsigned disk=0;
uint32_t diskRevision=0;
size_t used = 0, total = 0;
char preview[FileBrowser::TEXT_PAGE + 1], message[96];
constexpr unsigned ROWS = 6;
constexpr int SidebarX = 12, SidebarW = 128, DesktopListX = 156, ListRight = 464;
struct UsbAccess {
  bool held=false,ok=true;
  explicit UsbAccess(bool needed){if(needed)ok=held=usbStorageLock();}
  ~UsbAccess(){if(held)usbStorageUnlock();}
};
enum class Op { Root, Refresh, Parent, Directory, Preview, Remove };
struct FileRequest {
  Op op; unsigned index, page; bool usb; uint32_t revision;
} request;
bool pending=false, discard=false, resultOk=false, resultMore=false, mountAvailable=false;
std::atomic<bool> finished{false};
size_t resultUsed=0,resultTotal=0;
void work(void *) {
  {
    UsbAccess access(request.usb);
    mountAvailable=access.ok && (request.usb ? usbStorageInfo().revision==request.revision : freslestStorageEnsure());
    resultOk=mountAvailable;
    if(resultOk)switch(request.op){
    case Op::Root:
      browser.selectMount(request.usb?usbStorageRoot():FRESLEST_INTERNAL_ROOT);
      resultOk=browser.refresh(); break;
    case Op::Refresh: resultOk=browser.refresh();break;
    case Op::Directory: resultOk=browser.openDirectory(request.index);break;
    case Op::Parent: resultOk=browser.parent();break;
    case Op::Remove: resultOk=browser.removeEntry(request.index);break;
    case Op::Preview:
      if(request.page==0)browser.endPreview();
      resultOk=browser.textPage(request.index,request.page,preview,sizeof(preview),resultMore);break;
    }
    if(resultOk && !request.usb && request.op!=Op::Preview){
      resultTotal=LittleFS.totalBytes();resultUsed=LittleFS.usedBytes();
    }
  } // The requesting task never owns the worker's filesystem mutex.
  finished.store(true);
  vTaskDelete(nullptr);
}
void label(int x, int y, const char *text, unsigned size = 1) {
  uiCanvasTextSize(size);
  uiCanvasCursor(x, y);
  uiCanvasPrint(text);
}
void button(int x, int y, int w, const char *text, bool active) {
  uint16_t bg = active ? TH().selbg : TH().panel;
  uiCanvasRoundRect(x, y, w, 28, 6, bg);
  uiCanvasOutline(x, y, w, 28, 6, active ? TH().accent : TH().dim);
  tft.setTextColor(TH().text, bg);
  label(x + 10, y + 9, text);
}
void drawSidebar() {
  tft.fillRoundRect(SidebarX,52,SidebarW,236,5,desktop_color::Panel);
  tft.drawRoundRect(SidebarX,52,SidebarW,236,5,desktop_color::Border);
  tft.setTextColor(desktop_color::Ink,desktop_color::Panel);
  label(22,63,view==DISKS?"Other Places":"File Tasks");
  if (view == DISKS) {
    label(22,94,"My Computer");
    label(22,112,"Local and USB");
  } else {
    button(20,90,112,"My Computer",false);
    if (ready && browser.count()) button(20,130,112,"Actions",false);
  }
}
void draw() {
  const bool desktop=desktopHasWindow();
  const bool sidebar=desktop&&(view==DISKS||view==LIST);
  const int contentX=sidebar?DesktopListX:16;
  const int driveX=desktop?DesktopListX:20, driveW=460-driveX;
  tft.fillScreen(TH().bg);
  drawHeader(desktop?"Files and Folders":"Apps: Files");
  clearBody();
  drawFooter(view == DISKS ? "OK Open  FIRE Eject USB" : view == LIST ? "OK Open  FIRE Actions" : "OK Select",
             view == DISKS ? (desktop?"BACK Close":"BACK Apps") : view == LIST ? "BACK Parent / Disks" : "BACK Cancel");
  if (sidebar) drawSidebar();
  tft.setTextColor(TH().dim, TH().bg);
  char text[80];
  if(view==DISKS){
    UsbStorageInfo usb=usbStorageInfo();
    label(driveX,56,desktop?"Hard Disk Drives":"Disks",2);
    button(driveX,96,driveW,"C:  Internal flash",disk==0);
    tft.setTextColor(TH().dim,TH().bg);
    label(driveX+10,134,freslestStorageStatus());
    if(usb.present()){
      button(driveX,164,driveW,"D:  USB drive",disk==1);
      tft.setTextColor(TH().dim,TH().bg);
      if(usb.state==UsbStorageState::Ready){
        if(usb.bytes)snprintf(text,sizeof(text),"FAT16/FAT32 | Drive capacity: %llu MB",(unsigned long long)(usb.bytes/(1024*1024)));
        else snprintf(text,sizeof(text),"FAT USB drive ready");
        label(driveX+10,202,text);
      }
    }else label(driveX+4,180,"Connect a USB drive to USB/OTG.");
    snprintf(text,sizeof(text),"%.*s",desktop?49:72,usb.message);label(driveX+4,224,text);
    if(!usbInputHostMode())button(driveX,250,300,"FIRE: Switch to USB host",false);
    return;
  }
  if(onUsb)snprintf(text,sizeof(text),"D: USB drive | FAT16/FAT32");
  else snprintf(text, sizeof(text), "C: Internal flash | %u / %u KB used",
           (unsigned)(used / 1024), (unsigned)(total / 1024));
  label(contentX, 48, text);
  snprintf(text, sizeof(text), "%c:%.*s",onUsb?'D':'C',sidebar?49:70,browser.path());
  label(contentX, 64, text);
  if (!ready) {
    const int x=contentX+4;
    label(x, 112, "Storage unavailable", 2);
    snprintf(text,sizeof(text),"%.*s",sidebar?49:72,onUsb?usbStorageInfo().message:freslestStorageStatus());
    label(x, 152, text);
    snprintf(text,sizeof(text),"%.*s",sidebar?49:72,browser.error());
    label(x, 182, text);
    button(x, 230, 160, "OK: Retry", true);
    return;
  }
  if(view==ERROR_VIEW){
    tft.setTextColor(TFT_RED,TH().bg);label(20,140,message);label(20,186,"OK / BACK: return to files");return;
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
      uint16_t bg = sel ? TH().selbg : TH().bg;
      uiCanvasRoundRect(contentX, y, ListRight-contentX, 28, 6, bg);
      if (sel)
        uiCanvasOutline(contentX, y, ListRight-contentX, 28, 6, TH().accent);
      tft.setTextColor(sel ? TH().text : TH().dim, bg);
      snprintf(text, sizeof(text), "%s %.31s", e->directory ? "[+]" : "   ",
               e->name);
      label(contentX+8, y + (desktop?10:6), text, desktop?1:2);
    }
    tft.setTextColor(TH().dim, TH().bg);
    snprintf(text, sizeof(text), "%u items | L/R Page%s", browser.count(),
             browser.truncated() ? " | List limited" : "");
    label(contentX+4, 278, text);
    if (!desktop) button(358, 268, 106, "Actions", false);
    return;
  }
  const auto *e = browser.entry(selected);
  if (!e) {
    view = LIST;
    draw();
    return;
  }
  snprintf(text, sizeof(text), "%.36s", e->name);
  tft.setTextColor(TH().text, TH().bg);
  label(20, 86, text, 2);
  if (view == ACTIONS) {
    const char *actions[] = {"Open", "Details", "Delete"};
    for (unsigned i = 0; i < 3; i++)
      button(40, 126 + i * 42, 400, actions[i], action == i);
  } else if (view == DETAILS) {
    label(24, 124,
          e->directory               ? "Type: folder"
          : browser.isText(selected) ? "Type: text file"
                                     : "Type: binary file");
    snprintf(text, sizeof(text), "Size: %lu bytes", (unsigned long)e->bytes);
    label(24, 148, text);
    label(24, 178, onUsb?"Location: D: USB FAT":"Location: C: internal LittleFS");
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
      label(20, 112 + row * 13, line);
    }
    snprintf(text, sizeof(text), "Page %u | L/R Page%s", page + 1,
             more ? " | More" : " | End");
    label(20, 278, text);
  } else if (view == DELETE_CONFIRM) {
    label(24, 132,
          e->directory ? "Delete this empty folder?"
                       : "Permanently delete this file?",
          2);
    label(24, 168, "This cannot be undone. BACK cancels.");
    button(40, 218, 180, "Cancel", !confirmDelete);
    button(260, 218, 180, "Delete", confirmDelete);
  }
}
void finishRequest(){
  pending=false;
  if(discard || (request.usb && usbStorageInfo().revision!=request.revision)){
    discard=false;view=DISKS;browser.selectMount(FRESLEST_INTERNAL_ROOT);draw();return;
  }
  if(!mountAvailable){browser.selectMount(request.usb?usbStorageRoot():FRESLEST_INTERNAL_ROOT);view=DISKS;draw();return;}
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
      top=selected/ROWS*ROWS;
    }
  }
  draw();
}
void submit(Op op,unsigned targetPage=0){
  request={op,selected,targetPage,onUsb,diskRevision};
  finished.store(false);pending=true;
  if(!boost::ioHeadroom(4096) || xTaskCreatePinnedToCore(work,"files_io",4096,nullptr,2,nullptr,boost::ioCore())!=pdPASS){
    pending=false;ready=true;view=ERROR_VIEW;
    strcpy(message,"Not enough memory to start file operation.");draw();return;
  }
  if(finished.load()){finishRequest();return;}
  clearBody(); tft.setTextColor(TH().text,TH().bg);label(22,120,"Working...  BACK to leave");
}
void open(){
  const auto *e=browser.entry(selected);
  if(!e)return;
  if(e->directory)submit(Op::Directory);
  else if(browser.isText(selected))submit(Op::Preview);
  else {view=DETAILS;draw();}
}
} // namespace
void filesEnter() {
  discard=pending;
  usbStorageBegin(); // Allocate the MSC service only when Files is opened.
  view = DISKS;onUsb=false;disk=0;
  selected = top = 0;ready=!pending && freslestStorageEnsure();
  diskRevision=usbStorageInfo().revision;
  draw();
}
void filesLoop(uint32_t now) {
  (void)now;
  if(pending){
    if(finished.load())finishRequest();
    else if(bBack.pressed()){discard=true;enterApp(APP_APPS);}
    return;
  }
  const bool desktop=desktopHasWindow();
  const int driveX=desktop?DesktopListX:20, listX=desktop?DesktopListX:16;
  UsbStorageInfo usb=usbStorageInfo();
  if(usb.revision!=diskRevision){
    diskRevision=usb.revision;
    if(onUsb&&view!=DISKS){view=DISKS;browser.selectMount(usbStorageRoot());selected=top=0;}
    if(!usb.present()&&disk==1)disk=0;
    if(view==DISKS)draw();
  }
  if(view==DISKS){
    if(bBack.pressed()||usbPointer.rightClick){enterApp(APP_APPS);return;}
    if(!usbInputHostMode()&&(bFire.pressed()||uiCanvasHit(driveX,250,300,28))){usbInputSwitchMode(false);return;}
    bool ok=bOk.pressed(),changed=false;
    if((bUp.pressed()||bDown.pressed()||bLeft.pressed()||bRight.pressed())&&usb.present()){disk^=1;changed=true;}
    if(uiCanvasHit(driveX,96,460-driveX,28)){disk=0;ok=true;}
    if(usb.present()&&uiCanvasHit(driveX,164,460-driveX,28)){disk=1;ok=true;}
    if(bFire.pressed()&&usb.present()){usbStorageEject();return;}
    if(changed)draw();
    if(!ok)return;
    if(disk==1&&usb.state!=UsbStorageState::Ready){
      if(usb.state==UsbStorageState::Error||usb.state==UsbStorageState::Ejected)usbStorageRetry();
      return;
    }
    onUsb=disk==1;selected=top=0;submit(Op::Root);return;
  }
  if (desktop && view == LIST && uiCanvasHit(20,90,112,28)) {
    view=DISKS;disk=onUsb?1:0;draw();return;
  }
  if (usbPointer.rightClick) {
    if (view == LIST && uiCanvasPointerX() >= listX && uiCanvasPointerX() < ListRight &&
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
    view=DISKS;disk=onUsb?1:0;draw();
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
      if (ok) {
        submit(Op::Refresh);
      }
      return;
    }
    if (bUp.pressed() || usbPointer.wheel > 0) {
      selected = selected ? selected - 1 : count - 1;
      changed = true;
    }
    if (bDown.pressed() || usbPointer.wheel < 0) {
      selected = (selected + 1) % count;
      changed = true;
    }
    if (bLeft.pressed()) {
      selected = selected >= ROWS ? selected - ROWS : 0;
      changed = true;
    }
    if (bRight.pressed()) {
      selected = std::min(selected + ROWS, count - 1);
      changed = true;
    }
    if (uiCanvasHit(listX, 84, ListRight-listX, ROWS * 30)) {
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
    if (bUp.pressed()) {
      action = (action + 2) % 3;
      changed = true;
    }
    if (bDown.pressed()) {
      action = (action + 1) % 3;
      changed = true;
    }
    for (unsigned i = 0; i < 3; i++)
      if (uiCanvasHit(40, 126 + i * 42, 400, 28)) {
        action = i;
        ok = true;
      }
    if (changed)
      draw();
    if (ok) {
      if (action == 0)
        open();
      else {
        view = action == 1 ? DETAILS : DELETE_CONFIRM;
        confirmDelete = false;
        draw();
      }
    }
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
