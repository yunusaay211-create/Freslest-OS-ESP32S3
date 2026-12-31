#include "fmui_paint.h"
#include "test_3d.h"
#include "manager.h"
#include "coreboost.h"
#include "apps.h"
#include "ui_layout.h"
#include "../../camera.h"
#include "../../gfx.h"
#include "../../battery.h"
#include "../../input.h"
#include "settings.h"
#include "fmui_controls.h"
#include "audio_manager.h"
#include "game.h"
#include "nes_library.h"
#include "app_doom.h"
#include "system_status.h"
#include "nes_usb.h"
#include "freslest_update_launcher.h"
#include "install_notice.h"
#include "task_hold.h"
#include "app_browser.h"
#include "desktop.h"
#include "terminal.h"
#include "frestore.h"
#include "network_update.h"
#include "text_entry.h"
#include "../../usb_input.h"
#include <freslest_hid.h>

#include <algorithm>
#include <esp_app_desc.h>
#include "flash_capacity.h"
#include "system_actions.h"
#include "party_storage.h"
AppId app = APP_MENU;

// ======================= MENU ITEMS =======================
static const char* MENU_ITEMS[] = { "Apps", "Settings", "System Info", "Manager", "Game", "Freslest Update", "Power" };
static constexpr int MENU_COUNT = sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0]);
static int menuIndex = 0;

// ======================= TASK SWITCHER =======================
static constexpr uint32_t OK_HOLD_MS = 650;
static constexpr int MAX_TASKS = 5;

static AppId tasks[MAX_TASKS];
static int taskCount = 0;
static int taskSel = 0;
static bool taskView = false;
static bool taskInputConsumed=false;
static TaskHold taskHold;

// ======================= FPS =======================
uint32_t fpsValue = 0;
static uint32_t fpsLast = 0;
static uint32_t fpsCount = 0;
static bool footerDirty = true;

void fpsInit() {
  fpsLast = millis();
  fpsCount = 0;
  fpsValue = 0;
  footerDirty = true;
}

void fpsTick(uint32_t now) {
  fpsCount++;
  if (now - fpsLast >= 1000) {
    fpsValue = fpsCount;
    fpsCount = 0;
    fpsLast = now;
    footerDirty = true;

    if (!desktopVisible() && !taskView && (app == APP_MENU || app == APP_APPS || app == APP_SETTINGS || app == APP_SYSINFO)) {
      if (app == APP_MENU)     drawFooter("UP/DOWN Move  OK Enter", "HOLD OK Tasks");
      if (app == APP_APPS)     drawFooter("UP/DOWN Move  OK Enter", "BACK Menu");
      if (app == APP_SETTINGS) drawFooter("L/R Bright(UI) OK Theme", "BACK Save+Menu");
      if (app == APP_SYSINFO)  drawFooter("OK Refresh", "BACK Menu");
    }
  }
}

// ======================= TASK HELPERS =======================
static bool isInTasksLocal(AppId a) {
  for (int i = 0; i < taskCount; i++) if (tasks[i] == a) return true;
  return false;
}
static void addTaskLocal(AppId a) {
  if (a == APP_MENU || a == APP_SYSTEM_ACTION || a == APP_SET_FLASHRESET) return;
  if (isInTasksLocal(a)) return;
  if (taskCount < MAX_TASKS) tasks[taskCount++] = a;
}
static void removeTaskAt(int idx) {
  if (idx < 0 || idx >= taskCount) return;
  for (int i = idx; i < taskCount - 1; i++) tasks[i] = tasks[i + 1];
  taskCount--;
  if (taskSel >= taskCount) taskSel = std::max(0, taskCount - 1);
}

// ======================= DRAW HELPERS =======================
static char headerTitle[35]="Main Menu";
static bool useAppControls(){
  return app!=APP_DOOM && !(app==APP_USB_TRANSFER && usbInputDoomExportMode());
}
static void drawHeaderSubtitle() {
  const char* notice=installNoticeText();
  int y=uiCompact(tft.width())?22:24;
  tft.fillRect(0,y,232,uiCompact(tft.width())?14:20,TH().panel);
  if(useAppControls()){
    fmui::label({8,y,220,uiHeaderHeight(tft.width())-y},notice?notice:headerTitle,notice?TH().accent:TH().dim,TH().panel);
    return;
  }
  tft.setTextSize(1);tft.setTextColor(notice?TH().accent:TH().dim,TH().panel);
  tft.setCursor(uiCompact(tft.width())?8:10,uiCompact(tft.width())?24:28);tft.print(notice?notice:headerTitle);
}
void appInstallNoticeUpdate(uint32_t now,bool startupReady) {
  bool headerVisible=app!=APP_MANAGER&&app!=APP_TEST_3D&&app!=APP_TEST_BUTTONS&&app!=APP_CAMERA&&app!=APP_FRESLEST_UPDATE&&!(app==APP_NES_PLAYER&&nesPlayerFullscreen());
  if(installNoticeUpdate(now,startupReady,headerVisible)&&headerVisible&&!desktopVisible())drawHeaderSubtitle();
}
void drawHeader(const char* title) {
  title=uiLabel(title);
  if (desktopHasWindow()) {
    desktopWindowHeader(title);
    tft.fillRect(0,0,tft.width(),uiHeaderHeight(tft.width()),TH().bg);
    tft.setTextSize(1);
    return;
  }
  tft.fillRect(0,0,tft.width(),uiHeaderHeight(tft.width()),TH().panel);
  if(useAppControls())fmui::label({8,1,100,22},"Freslest",TH().text,TH().panel);
  else {
    tft.setTextColor(TH().text,TH().panel);
    tft.setTextSize(2);tft.setCursor(10,4);tft.print("FRESLEST");
  }
  snprintf(headerTitle,sizeof(headerTitle),"%.*s",int(uiPrefix(title,34,sizeof(headerTitle)-1)),title);
  drawHeaderSubtitle();
  systemStatusDraw(true);drawBatteryTopBar(true);
}

void drawFooter(const char* leftHint, const char* rightHint) {
  leftHint=uiLabel(leftHint); rightHint=uiLabel(rightHint);
  const int y=tft.height()-24,w=tft.width();
  if (desktopHasWindow()) {
    desktopWindowHints(leftHint,rightHint);
    tft.fillRect(0,y,w,24,TH().bg);
    tft.setTextSize(1);
    int right=std::min(w*2/5,fmui::textWidth(rightHint));
    fmui::text(tft,{8,y,w-right-24,24},leftHint,TH().dim,TH().bg);
    fmui::text(tft,{w-right-8,y,right,24},rightHint,TH().dim,TH().bg,fmui::Right);
    footerDirty=false;
    return;
  }
  tft.fillRect(0,y,w,24,TH().panel);tft.setTextColor(TH().text,TH().panel);tft.setTextSize(1);
  if(useAppControls()){
    const int right=std::min(w/3,fmui::textWidth(rightHint));
    fmui::mono({8,y,w-right-78,24},leftHint,TH().text,TH().panel);
    fmui::format({w-right-64,y,52,24},TH().dim,TH().panel,"%lu FPS",(unsigned long)fpsValue);
    fmui::label({w-right-8,y,right,24},rightHint,TH().text,TH().panel,fmui::Right);
  }else if(uiCompact(w)){
    tft.setCursor(8,y+2);tft.printf("%.*s",int(uiPrefix(leftHint,50)),leftHint);
    tft.setCursor(8,y+14);tft.printf("FPS:%lu",(unsigned long)fpsValue);
    int n=uiPrefix(rightHint,26),cells=0;for(int i=0;i<n;++i)cells+=(rightHint[i]&0xc0)!=0x80;
    tft.setCursor(w-8-cells*6,y+14);tft.printf("%.*s",n,rightHint);
  }else{
    tft.setCursor(10,y+6);tft.printf("%.*s",int(uiPrefix(leftHint,30)),leftHint);tft.setCursor(200,y+6);tft.print("FPS:");tft.print(fpsValue);
    tft.setCursor(330,y+6);tft.printf("%.*s",int(uiPrefix(rightHint,24)),rightHint);
  }
  footerDirty=false;
}
void clearBody(){int y=uiHeaderHeight(tft.width());tft.fillRect(0,y,tft.width(),tft.height()-y-24,TH().bg);}

// ======================= BOOT =======================
void bootScreen(){
  tft.fillScreen(0x19c9);
  tft.setTextColor(0xffff);
  tft.setTextSize(2);tft.setCursor((tft.width()-120)/2,tft.height()/2-18);tft.print("Freslest OS");
  tft.setTextSize(1);tft.setCursor((tft.width()-48)/2,tft.height()/2+9);tft.print("Freslest");
  gfxPresent();
}

// ======================= MENU (partial redraw) =======================

static void drawMenuRow(int i,bool selected){
 int w=tft.width(),row=uiMainRow(w),x=uiMenuLeft(w),y=uiMenuTop(w)+i*row;
 fmui::row({x,y,w-2*x,row-3},uiLabel(MENU_ITEMS[i]),selected);
}

void drawMenuFull() {
  gfxSetCompactUi(true);
  tft.fillScreen(TH().bg);
  drawHeader("Main Menu");
  drawFooter("UP/DOWN Move  OK Enter", "HOLD OK Tasks");
  for (int i = 0; i < MENU_COUNT; i++) drawMenuRow(i, i == menuIndex);
}

void drawMenuSelectionOnly(int oldIdx, int newIdx) {
  drawMenuRow(oldIdx, false);
  drawMenuRow(newIdx, true);
  if (footerDirty) drawFooter("UP/DOWN Move  OK Enter", "HOLD OK Tasks");
}


static const char* appName(AppId a) {
  switch(a){
    case APP_APPS: return "Apps";
    case APP_SETTINGS: return "Settings";
    case APP_SYSINFO: return "System";
    case APP_MANAGER: return "Manager";
    case APP_TEST_BUTTONS: return "Button Tester";
    case APP_TEST_3D: return "3D Testing";
    case APP_GAME_MENU: return "Game";
    case APP_CAMERA: return "Camera";
    case APP_CALC: return "Calc";
    case APP_NOTE: return "Note";
    case APP_FILES: return "Files";
    case APP_MUSIC: return "Music Player";
    case APP_VIDEO: return "Video Player";
    case APP_BROWSER: return "Browser";
    case APP_PAINT: return "Paint";
    case APP_CLOCK: return "Clock";
    case APP_SET_DISPLAY: return "Display";
    case APP_SET_BRIGHTNESS: return "Bright";
    case APP_SET_THEME: return "Theme";
    case APP_SET_WIFI: return "WiFi";
    case APP_SET_SOUND: return "Sound";
    case APP_NETWORK_UPDATE: return "Wi-Fi Update";
    case APP_USB_TRANSFER: return "USB Transfer";
    case APP_SET_BT: return "BT";
    case APP_SET_FLASHRESET: return "Reset";
    case APP_DINO: return "Dino";
    case APP_TETRIS: return "Tetris";
    case APP_SNAKE: return "Snake";
    case APP_MINES: return "Mines";
    case APP_2048: return "2048";
    case APP_DOOM: return "Doom";
    case APP_NES_LIBRARY: return "NES Lib";
    case APP_NES_PLAYER: return "NES";
    case APP_FRESLEST_UPDATE: return "Update";
    case APP_FRESTORE: return "Fres3Party";
    case APP_FRESTORE_APPS: return "Installed Apps";
    case APP_TERMINAL: return "Terminal";
    default: return "App";
  }
}

static fmui::Icon taskIcon(AppId id) {
  switch (id) {
    case APP_CALC: return fmui::Calculator;
    case APP_NOTE: return fmui::Note;
    case APP_PAINT: return fmui::Paint;
    case APP_CLOCK: return fmui::Clock;
    case APP_CAMERA: return fmui::Camera;
    case APP_FILES: return fmui::Files;
    case APP_MUSIC: return fmui::Music;
    case APP_VIDEO: return fmui::Video;
    case APP_BROWSER: return fmui::Browser;
    case APP_SETTINGS: return fmui::Settings;
    case APP_SET_WIFI: return fmui::Wifi;
    case APP_SYSINFO: return fmui::Info;
    case APP_MANAGER: return fmui::Manager;
    case APP_FRESTORE: return fmui::Party;
    case APP_TERMINAL: return fmui::Terminal;
    case APP_FRESLEST_UPDATE: case APP_NETWORK_UPDATE: return fmui::Update;
    default: return id>=APP_GAME_MENU && id<=APP_NES_PLAYER?fmui::Games:fmui::Apps;
  }
}

// ======================= TASK SWITCHER UI =======================
static void drawTaskSwitcherFull() {
  gfxSetCompactUi(true);
  tft.fillScreen(TH().bg);
  drawHeader("Task Switcher");
  drawFooter("L/R Select  OK Switch", "UP Close  BACK Exit");

  if (taskCount == 0) {
    fmui::label({12,112,tft.width()-24,24},uiLabel("No apps running"),TH().text,TH().bg,fmui::Center);
    fmui::label({12,140,tft.width()-24,24},uiLabel("Open an app from menu."),TH().dim,TH().bg,fmui::Center);
    return;
  }

  // 3 apps per page
  const int PER_PAGE = uiCompact(tft.width())?2:3;
  int totalPages = (taskCount + PER_PAGE - 1) / PER_PAGE;
  int page = taskSel / PER_PAGE;
  int start = page * PER_PAGE;
  int end = start + PER_PAGE;
  if (end > taskCount) end = taskCount;

  int cardW = 140, cardH = uiCompact(tft.width())?76:90;
  int gap = uiCompact(tft.width())?12:10;
  int shown = end - start;
  int totalW = shown * cardW + (shown - 1) * gap;
  int startX = (tft.width() - totalW) / 2;
  int y = uiCompact(tft.width())?92:110;

  for (int i = start; i < end; i++) {
    int local = i - start;
    int x = startX + local * (cardW + gap);
    bool sel = (i == taskSel);
    uint16_t fill = sel ? TH().selbg : TH().panel;

    fmui::panel({x,y,cardW,cardH},fill);
    fmui::symbol(x+cardW/2-12,y+6,taskIcon(tasks[i]),sel?TH().accent:TH().dim,fill);
    fmui::label({x+4,y+32,cardW-8,20},uiLabel(appName(tasks[i])),TH().text,fill,fmui::Center);
    if(sel)fmui::label({x+4,y+53,cardW-8,18},uiLabel("OK to switch"),TH().accent,fill,fmui::Center);
  }

  // page dots
  int dotsY = uiCompact(tft.width())?190:250;
  int dotsW = totalPages * 14;
  int dotsX = (tft.width() - dotsW) / 2;
  for (int p = 0; p < totalPages; p++) {
    uint16_t c = (p == page) ? TH().accent : TH().dim;
    tft.fillCircle(dotsX + p * 14, dotsY, 4, c);
  }

  fmui::label({12,tft.height()-43,tft.width()-24,18},uiLabel("Tip: UP closes selected task."),TH().dim,TH().bg,fmui::Center);
}

void taskSwitcherHandle(uint32_t now) {
  taskInputConsumed=false;
  if (!taskView && (app==APP_TEST_3D||app==APP_TEST_BUTTONS)) {taskHold.blockUntilRelease();return;}
  if (textEntryActive()||app==APP_NES_PLAYER||app==APP_USB_TRANSFER||app==APP_FRESLEST_UPDATE||app==APP_NETWORK_UPDATE) {taskHold.blockUntilRelease();return;}
  bool open=taskHold.update(bOk.down(),now,OK_HOLD_MS)||usbInputTasks()||(app==APP_MENU&&usbInputHit(tft.width()-150,tft.height()-24,150,24));
  if (!taskView && open) {
      if(app==APP_BROWSER)browserExit();
      gfxTrackChanges(false);
      taskView = true;
      taskSel = std::min(taskSel, std::max(0, taskCount - 1));
      drawTaskSwitcherFull(); audioClick();
      taskInputConsumed=true;
      return;
  }

  if (!taskView) return;

  bool changed = false;
  if(usbPointer.click&&taskCount>0){
    int count=uiCompact(tft.width())?2:3,gap=uiCompact(tft.width())?12:10;
    int first=(taskSel/count)*count,end=std::min(first+count,taskCount),shown=end-first;
    int x=(tft.width()-(shown*140+(shown-1)*gap))/2;
    for(int i=first;i<end;i++)if(usbInputHit(x+(i-first)*(140+gap),uiCompact(tft.width())?92:110,140,uiCompact(tft.width())?76:90)){taskSel=i;bOk.pressedEdge=true;taskHold.waitingRelease=false;break;}
  }
  if (bLeft.pressed() && taskCount > 0)  { taskSel = (taskSel - 1 + taskCount) % taskCount; changed = true; audioClick(); }
  if (bRight.pressed() && taskCount > 0) { taskSel = (taskSel + 1) % taskCount; changed = true; audioClick(); }

  if (bUp.pressed() && taskCount > 0) {
    AppId closing = tasks[taskSel];
    removeTaskAt(taskSel);
    if (closing==APP_NES_PLAYER)nesPlayerExit();
    if (closing==APP_NOTE)noteExit();
    if (closing==APP_BROWSER)browserExit();
    if (app == closing) enterApp(APP_MENU);
    changed = true; audioClick();
  }

  if (bOk.pressed() && !taskHold.waitingRelease && taskCount > 0) {
    AppId target = tasks[taskSel];
    audioClick();
    taskView = false;
    taskHold.blockUntilRelease();taskInputConsumed=true;
    if (target == APP_MENU) drawMenuFull();
    else enterApp(target);
    return;
  }

  if (bBack.pressed()) {
    audioClick();
    taskView = false;
    taskHold.blockUntilRelease();taskInputConsumed=true;
    if (app == APP_MENU) drawMenuFull();
    else enterApp(app);
    return;
  }

  if (changed) { drawTaskSwitcherFull(); audioClick(); }
}

// ======================= APPS =======================
void drawApps() {
  drawAppsMenuFull();
}

void drawSettings() {
  drawSettingsMenuFull();
}

void drawSysInfo() {
  tft.fillScreen(TH().bg);
  drawHeader("System Info");
  drawFooter("OK Refresh", "BACK Menu");
  clearBody();

  const int w=tft.width()-24,top=uiHeaderHeight(tft.width())+5;
  const int step=(tft.height()-top-27)/11;
  int y=top;
  auto detail=[&](const char *key,const char *value){
    fmui::row({12,y,w,step-1},uiLabel(key),false,value);y+=step;
  };
  char buf[68];
  auto number=[&](const char *key,unsigned n,const char *unit){
    snprintf(buf,sizeof(buf),"%u %s",n,unit);detail(key,buf);
  };
  detail("Freslest OS",esp_app_get_description()->version);
  number("CPU",getCpuFrequencyMhz(),"MHz");
  if(uint32_t bytes=systemFlashBytes())number("Physical flash",bytes>>20,"MiB");
  else detail("Physical flash","--");
  const auto files=fres3Volume(0);
  if(files.mounted)snprintf(buf,sizeof(buf),"%u / %u KiB",unsigned(files.free>>10),unsigned(files.total>>10));
  else strcpy(buf,"--");
  detail("Internal files free",buf);
  number("Heap free",ESP.getFreeHeap()>>10,"KiB");
  detail("PSRAM",uiLabel(psramFound()?"YES":"NO"));
  number("PSRAM free",ESP.getFreePsram()>>10,"KiB");
  detail("Theme",uiLabel(darkMode?"Dark":"Light"));
  number("Brightness",brightnessUI,"/ 255");
  freslest_hid_snapshot_t usb{};freslest_hid_peek(&usb);
  snprintf(buf,sizeof(buf),"%u keyboard   %u mouse",usb.keyboards,usb.mice);
  detail("USB",buf);
  fmui::mono({12,y,w,step},freslest_hid_status(),TH().dim,TH().bg);
}

// ======================= NAV =======================
AppId menuToApp(int idx) {
  switch (idx) {
    case 0: return APP_APPS;
    case 1: return APP_SETTINGS;
    case 2: return APP_SYSINFO;
    case 3: return APP_MANAGER;
    case 4: return APP_GAME_MENU;
    case 5: return APP_FRESLEST_UPDATE;
    default: return APP_MENU;
  }
}

static bool suspendingWindow=false,restoringWindow=false;
void appWindowTransition(AppId next,bool suspend,bool resume){
  suspendingWindow=suspend;restoringWindow=resume;
  enterApp(next);
  suspendingWindow=restoringWindow=false;
}
static void prepareApp(AppId next) {
  if(app==APP_SET_DISPLAY)setDisplayExit();
  if(app==APP_MUSIC)musicExit();
  if(app==APP_VIDEO)videoExit();
  if(app==APP_MANAGER&&!suspendingWindow)managerExit();
  if(app==APP_TEST_3D)test3dExit();
  const bool managed=next==APP_MANAGER||next==APP_TEST_3D||next==APP_TEST_BUTTONS;
  gfxTrackChanges(managed||next==APP_VIDEO);
  const bool game=(next>=APP_DINO&&next<=APP_DOOM)||next==APP_NES_PLAYER||next==APP_TEST_3D;
  const bool storage=next==APP_VIDEO||next==APP_FILES||next==APP_FRESTORE||next==APP_FRESTORE_APPS||
                     next==APP_NETWORK_UPDATE||next==APP_USB_TRANSFER||next==APP_FRESLEST_UPDATE;
  const auto work=game?boost::Work::Game:storage?boost::Work::Storage:
                  next==APP_MENU||next==APP_MANAGER?boost::Work::Idle:boost::Work::App;
  boost::context(work,next==APP_MANAGER||next==APP_TEST_3D);
  if(work!=boost::Work::Idle)boost::applyClock(false);
}

static bool measureApp(AppId id) {
  return id!=APP_MENU && id!=APP_APPS && id!=APP_MANAGER && id!=APP_GAME_MENU;
}

void enterApp(AppId next) {
  // Normalize: main Settings opens settings menu; main Game opens game menu
  if (next == APP_SETTINGS) next = APP_SETTINGS;
  if (next == APP_GAME) next = APP_GAME_MENU;

  const bool closing=!suspendingWindow && app!=next && measureApp(app);
  const bool opening=!restoringWindow && app!=next && measureApp(next);
  AppHeap before=closing?managerFreeHeap():AppHeap{};
  prepareApp(next);
  if(!suspendingWindow){
  if(app==APP_NES_PLAYER && next!=APP_NES_PLAYER)nesPlayerExit();
  if((app==APP_USB_TRANSFER||app==APP_NES_LIBRARY)&&next!=APP_USB_TRANSFER&&next!=APP_NES_LIBRARY)nesUsbExit();
  if(app==APP_NOTE && next!=APP_NOTE)noteExit();
  if(app==APP_BROWSER && next!=APP_BROWSER)browserExit();
  if(app==APP_CAMERA && next!=APP_CAMERA)cameraExit();
  if(app==APP_SET_WIFI && next!=APP_SET_WIFI)setWifiExit();
  if(app==APP_SET_BT && next!=APP_SET_BT)setBtExit();
  if(app==APP_TERMINAL && next!=APP_TERMINAL)desktopTerminalExit();
  if((app==APP_FRESTORE||app==APP_FRESTORE_APPS)&&next!=app)frestoreExit();
  }else usbInputTextMode(false);
  if(closing)managerRecordHeap(appName(app),false,before);
  if(opening)before=managerFreeHeap();
  gfxSetCompactUi((next==APP_NES_PLAYER&&nesFullscreen)||next==APP_NES_LIBRARY||next==APP_FRESLEST_UPDATE||next==APP_TERMINAL||next==APP_SYSTEM_ACTION||next==APP_NETWORK_UPDATE||next==APP_FRESTORE||next==APP_FRESTORE_APPS||next==APP_MENU||next==APP_APPS||next==APP_CALC||next==APP_NOTE||next==APP_CLOCK||next==APP_MUSIC||next==APP_VIDEO||next==APP_PAINT||next==APP_CAMERA||next==APP_FILES||next==APP_BROWSER||next==APP_SETTINGS||next==APP_GAME_MENU||next==APP_SYSINFO||next==APP_MANAGER||next==APP_TEST_BUTTONS||next==APP_SET_BRIGHTNESS||next==APP_SET_THEME||next==APP_SET_WIFI||next==APP_SET_BT||next==APP_SET_SOUND||next==APP_SET_FLASHRESET||next==APP_SET_DISPLAY);
  app = next;
  addTaskLocal(app==APP_TEST_3D||app==APP_TEST_BUTTONS?APP_MANAGER:app);
  footerDirty = true;

  if(restoringWindow){usbInputTextMode(app==APP_TERMINAL || app==APP_NOTE);return;}
  switch (app) {
    case APP_APPS:        drawAppsMenuFull(); break;
    case APP_SETTINGS:    drawSettingsMenuFull(); break;
    case APP_SYSINFO:     drawSysInfo(); break;
    case APP_CAMERA:
      cameraEnter();
      break;
    case APP_MANAGER:     managerEnter(); break;

    case APP_TEST_BUTTONS:buttonTesterEnter(); break;
    case APP_TEST_3D:     test3dEnter(); break;

    case APP_GAME_MENU:   drawGameMenuFull(); break;

    case APP_CALC:        calcEnter(); break;
    case APP_NOTE:        noteEnter(); break;
    case APP_FILES:       filesEnter(); break;
    case APP_MUSIC:       musicEnter(); break;
    case APP_VIDEO:       videoEnter(); break;
    case APP_FRESTORE:    frestoreEnter(false); break;
    case APP_FRESTORE_APPS:frestoreEnter(true); break;
    case APP_TERMINAL:    desktopTerminalEnter(); break;
    case APP_BROWSER:     browserEnter(); break;
    case APP_PAINT:       paintEnter(); break;
    case APP_CLOCK:       clockEnter(); break;

    case APP_SET_DISPLAY: setDisplayEnter(); break;
    case APP_SET_BRIGHTNESS: setBrightnessEnter(); break;
    case APP_SET_THEME:      setThemeEnter(); break;
    case APP_SET_WIFI:       setWifiEnter(); break;
    case APP_SET_BT:         setBtEnter(); break;
    case APP_SET_SOUND:      setSoundEnter(); break;
    case APP_SET_FLASHRESET: requestSystemAction(SystemAction::FactoryReset); break;

    case APP_DINO:        dinoEnter(); break;
    case APP_DOOM: doomEnter(); break;
    case APP_TETRIS:      tetrisEnter(); break;
    case APP_SNAKE:       snakeEnter(); break;
    case APP_MINES:       minesEnter(); break;
    case APP_2048:        g2048Enter(); break;
    case APP_NES_LIBRARY: nesLibraryEnter(); break;
    case APP_NES_PLAYER:  nesPlayerEnter(); break;
    case APP_USB_TRANSFER: nesUsbEnter(); break;
    case APP_FRESLEST_UPDATE: freslestUpdateEnter(); break;
    case APP_NETWORK_UPDATE: networkUpdateEnter(); break;

    default: break;
  }
  // An app may redirect during entry. Do not overwrite the inner transition.
  if(opening && app==next)managerRecordHeap(appName(next),true,before);
}

void backToMenu() {
  const bool closing=measureApp(app);
  const AppHeap before=closing?managerFreeHeap():AppHeap{};
  prepareApp(APP_MENU);
  if(app==APP_BROWSER)browserExit();
  if(app==APP_CAMERA)cameraExit();
  if(app==APP_USB_TRANSFER||app==APP_NES_LIBRARY)nesUsbExit();
  // cleanup for pages that keep services running
  if (app == APP_SET_WIFI) setWifiExit();
  if (app == APP_SET_BT)   setBtExit();

  if(app==APP_TERMINAL)desktopTerminalExit();
  if(closing)managerRecordHeap(appName(app),false,before);
  app = APP_MENU;
  footerDirty = true;
  drawMenuFull();
}

// ======================= MAIN APP LOOP =======================
void appLoop(uint32_t now) {
  if(taskView||taskInputConsumed)return;
  if(textEntryActive()){textEntryLoop();return;}
  if(app==APP_SYSTEM_ACTION){systemActionLoop();return;}
  if(app==APP_MANAGER){managerLoop(now);return;}
  if(app==APP_TEST_BUTTONS){buttonTesterLoop(now);return;}
  if(app==APP_TEST_3D){
    test3dLoop(now);
    if(test3dWantsExit())enterApp(APP_MANAGER);
    return;
  }
  if(!desktopHasWindow()&&app!=APP_CAMERA&&!(app==APP_NES_PLAYER&&nesPlayerFullscreen())) {systemStatusDraw();drawBatteryTopBar();}
  if(app==APP_USB_TRANSFER) {nesUsbLoop(now);return;}
  if(app==APP_FRESLEST_UPDATE) {freslestUpdateLoop(now);return;}
  if(usbInputHit(tft.width()-150,tft.height()-24,150,24))bBack.pressedEdge=true;
  if(app==APP_NETWORK_UPDATE) {networkUpdateLoop();return;}
  if(app==APP_FRESTORE||app==APP_FRESTORE_APPS){frestoreLoop();return;}
  if(app==APP_TERMINAL){desktopTerminalLoop();return;}
  if(app==APP_MUSIC){musicLoop(now);return;}
  if(app==APP_VIDEO){videoLoop(now);return;}
  if(app==APP_FILES){filesLoop(now);return;}
  if(app==APP_SET_WIFI){setWifiLoop(now);return;}
  if(app==APP_BROWSER){browserLoop(now);return;}
  int mouseRow=-1;
  if(app==APP_MENU&&usbInputHit(uiMenuLeft(tft.width()),uiMenuTop(tft.width()),tft.width()-2*uiMenuLeft(tft.width()),MENU_COUNT*uiMainRow(tft.width())))mouseRow=(usbPointer.y-uiMenuTop(tft.width()))/uiMainRow(tft.width());
  if(app==APP_APPS&&usbInputHit(uiMenuLeft(tft.width()),uiMenuTop(tft.width()),tft.width()-2*uiMenuLeft(tft.width()),tft.height()-uiMenuTop(tft.width())-24))mouseRow=__appsMenuRowAt(usbPointer.y);
  if(app==APP_SETTINGS)mouseRow=__settingsMenuHit();
  if(app==APP_GAME_MENU){gamesRefresh(now);mouseRow=gameHit();}
  if(mouseRow>=0){
    if(app==APP_MENU)menuIndex=mouseRow;
    if(app==APP_APPS)__appsIndex()=mouseRow;
    if(app==APP_SETTINGS)__settingsIndex()=mouseRow;
    if(app==APP_GAME_MENU)__gameIndex()=mouseRow;
    bOk.pressedEdge=true;
  }

  // BACK navigation tree:
  if (bBack.pressed()) {
    if(app==APP_CLOCK && clockCancelEdit())return;
    if(app==APP_NES_PLAYER)nesPlayerExit();
    // exit services if needed
    if (app == APP_SET_WIFI) setWifiExit();
    if (app == APP_SET_BT)   setBtExit();

    // From sub-apps -> parent menu
    if (app == APP_CALC || app == APP_NOTE || app == APP_PAINT || app == APP_CLOCK) {
      enterApp(APP_APPS);
      return;
    }
    if (app == APP_SET_BRIGHTNESS || app == APP_SET_THEME || app == APP_SET_WIFI || app == APP_SET_BT || app == APP_SET_SOUND || app == APP_SET_FLASHRESET || app == APP_SET_DISPLAY) {
      settingsSave();
      enterApp(APP_SETTINGS);
      return;
    }
    if (app == APP_NES_PLAYER) {
      enterApp(APP_NES_LIBRARY);
      return;
    }
    if (app == APP_DINO || app == APP_TETRIS || app == APP_SNAKE || app == APP_MINES || app == APP_2048 || app == APP_DOOM || app == APP_NES_LIBRARY) {
      enterApp(APP_GAME_MENU);
      return;
    }

    if (app == APP_CAMERA) {
      enterApp(APP_MENU);
      return;
    }

    // Parent pages -> main menu
    backToMenu();
    return;
  }

  // MAIN MENU
  if (app == APP_MENU) {
    
    if (bUp.pressed()) {
      int old = menuIndex;
      menuIndex = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT;
      drawMenuSelectionOnly(old, menuIndex);
    }
    if (bDown.pressed()) {
      int old = menuIndex;
      menuIndex = (menuIndex + 1) % MENU_COUNT;
      drawMenuSelectionOnly(old, menuIndex);
    }
    if (bOk.pressed()) {
      if(menuIndex==6)systemPowerMenu();else enterApp(menuToApp(menuIndex));
    }
    return;
  }

  // APPS MENU
  if (app == APP_APPS) {
    int& idx = __appsIndex();
        if (bUp.pressed()) {
      int old = idx;
      idx--; if (idx < 0) idx = 0;
      drawAppsMenuSelectionOnly(old, idx);
    }
    if (bDown.pressed()) {
      int old = idx;
      idx = (idx+1)%__appsCount();
      drawAppsMenuSelectionOnly(old, idx);
    }
    if (bOk.pressed()) {
      enterApp(__appsMenuToApp(idx));
    }



    return;
  }

  // SETTINGS MENU
  if (app == APP_SETTINGS) {
    int& idx = __settingsIndex();
    if (bUp.pressed()) {
      int old = idx;
      idx--; if (idx < 0) idx = 0;
      drawSettingsMenuSelectionOnly(old, idx);
    }
    if (bDown.pressed()) {
      int old = idx;
      idx = (idx+1)%__settingsCount();
      drawSettingsMenuSelectionOnly(old, idx);
    }
    if (bOk.pressed()) {
      if(settingsMenuToApp(idx)==APP_SYSTEM_ACTION)systemLanguageMenu();else enterApp(settingsMenuToApp(idx));
    }



    return;
  }

  // GAME MENU
  if (app == APP_GAME_MENU) {
    int& idx = __gameIndex();
        if (bUp.pressed()) {
      int old = idx;
      idx--; if (idx < 0) idx = __gameCount() - 1;
      drawGameMenuSelectionOnly(old, idx);
    }
    if (bDown.pressed()) {
      int old = idx;
      idx = (idx + 1) % __gameCount();
      drawGameMenuSelectionOnly(old, idx);
    }
    if (bOk.pressed()) {
      launchSelectedGame();
    }



    return;
  }

  // SYSINFO
  if (app == APP_SYSINFO) {
    if(usbInputHit(20,60,440,220))bOk.pressedEdge=true;
    if (bOk.pressed()) drawSysInfo();
    return;
  }

  // Sub-apps
  if (app == APP_CALC)  { calcLoop(now); return; }
  if (app == APP_NOTE)  { noteLoop(now); return; }
  if (app == APP_PAINT) { paintLoop(now); return; }
  if (app == APP_CLOCK) { clockLoop(now); return; }

  if(app==APP_SET_DISPLAY) {setDisplayLoop(now);return;}
  if(app==APP_SET_SOUND) {setSoundLoop(now);return;}
  // Settings pages
  if (app == APP_SET_BRIGHTNESS) { setBrightnessLoop(now); return; }
  if (app == APP_SET_THEME)      { setThemeLoop(now); return; }
  if (app == APP_SET_WIFI)       { setWifiLoop(now); return; }
  if (app == APP_SET_BT)         { setBtLoop(now); return; }


  if (app == APP_CAMERA) { cameraLoop(now); return; }

  // Games
  if (app == APP_DINO)   { dinoLoop(now); return; }
  if (app == APP_TETRIS) { tetrisLoop(now); return; }
  if (app == APP_SNAKE)  { snakeLoop(now); return; }
  if (app == APP_MINES)  { minesLoop(now); return; }
  if (app == APP_2048)   { g2048Loop(now); return; }
  if (app == APP_DOOM) { doomLoop(now); return; }
  if (app == APP_NES_LIBRARY) { nesLibraryLoop(now); return; }
  if (app == APP_NES_PLAYER)  { nesPlayerLoop(now); return; }
}
