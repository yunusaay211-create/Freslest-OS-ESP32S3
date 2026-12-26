#include "apps.h"
#include "frestore.h"
#include "fmui_paint.h"
#include "../../usb_input.h"
#include "ui_layout.h"
#include "../../gfx.h"
#include "settings.h"
#include "fmui_controls.h"

// ===== Apps menu =====
static const char* APPS_ITEMS[] = { "Calculator", "Note", "Paint", "Clock", "Camera", "Files", "Browser", "Settings", "Fres3Party", "Installed Apps", "Wi-Fi Update", "Music Player", "Video Player" };
static constexpr int APPS_COUNT = sizeof(APPS_ITEMS)/sizeof(APPS_ITEMS[0]);
static int appsIndex = 0;
static int appsTop = 0;
static int appsVisible(){return (tft.height()-uiMenuTop(tft.width())-24)/uiMenuRowHeight(tft.width(),34);}
static void appsScroll(){if(appsIndex<appsTop)appsTop=appsIndex;if(appsIndex>=appsTop+appsVisible())appsTop=appsIndex-appsVisible()+1;}

static void drawAppsRow(int i,bool selected){
 if(i<appsTop||i>=appsTop+appsVisible())return;
 int w=tft.width(),row=uiMenuRowHeight(w,34),x=uiMenuLeft(w),y=uiMenuTop(w,54)+(i-appsTop)*row;
 using Icon=fmui::RowIcon;
 static constexpr Icon icons[]={Icon::Calculator,Icon::Note,Icon::Paint,Icon::Clock,Icon::Camera,
                                Icon::Files,Icon::Browser,Icon::Settings,Icon::Party,Icon::Apps,Icon::Update,Icon::Music,Icon::Video};
 static_assert(sizeof(icons)/sizeof(*icons)==APPS_COUNT);
 fmui::row({x,y,w-2*x,row-3},uiLabel(APPS_ITEMS[i]),selected,nullptr,icons[i]);
}

void drawAppsMenuFull() {
  appsScroll();
  tft.fillScreen(TH().bg);
  drawHeader("Apps");
  drawFooter("UP/DOWN Move  OK Enter", "BACK Menu");
  clearBody();
  for (int i=0;i<APPS_COUNT;i++) drawAppsRow(i, i==appsIndex);
}

void drawAppsMenuSelectionOnly(int oldIdx, int newIdx) {
  int oldTop=appsTop;appsScroll();if(oldTop!=appsTop){drawAppsMenuFull();return;}
  drawAppsRow(oldIdx,false);
  drawAppsRow(newIdx,true);
  drawFooter("UP/DOWN Move  OK Enter", "BACK Menu");
}

static AppId appsMenuToApp(int idx){
  switch(idx){
    case 0: return APP_CALC;
    case 1: return APP_NOTE;
    case 2: return APP_PAINT;
    case 3: return APP_CLOCK;
    case 4: return APP_CAMERA;
    case 5: return APP_FILES;
    case 6: return APP_BROWSER;
    case 7: return APP_SETTINGS;
    case 8: return APP_FRESTORE;
    case 9: return APP_FRESTORE_APPS;
    case 10: return APP_NETWORK_UPDATE;
    case 11: return APP_MUSIC;
    case 12: return APP_VIDEO;
  }
  return APP_APPS;
}

// Installed packages are verified declarative cards. The built-in launchers retain
// ownership of native game resources and their existing return paths.
static const char* GAME_ITEMS[]={"Doom","Dino","Tetris","Snake","Mines","2048","NES Library"};
static constexpr AppId gameApps[]={APP_DOOM,APP_DINO,APP_TETRIS,APP_SNAKE,APP_MINES,APP_2048,APP_NES_LIBRARY};
static constexpr int GAME_COUNT=sizeof(gameApps)/sizeof(*gameApps), PageSize=4;
static int gameIndex=0,gameTop=0,gameEnd=GAME_COUNT;
static char gameNames[PageSize][35],gameIds[PageSize][25];
static uint32_t gameScanAt=0;
static fmui::Rect gameRow(int slot){
    int top=uiHeaderHeight(tft.width())+4,end=tft.height()-28;
    int first=gameTop==0?(end-top)*36/100:(end-top)/PageSize;
    int x=tft.width()==320?8:12;
    int begin=slot?top+first+(slot-1)*(end-top-first)/(PageSize-1):top;
    int after=slot?top+first+slot*(end-top-first)/(PageSize-1):top+first;
    return {x,begin,tft.width()-2*x,after-begin-3};
}
static void readGames(){
    gameTop=gameIndex/PageSize*PageSize;
    int start=std::max(0,gameTop-GAME_COUNT);
    memset(gameIds,0,sizeof(gameIds));
    unsigned n=frestoreInstalledPage(true,start,gameNames,gameIds,PageSize);
    gameEnd=GAME_COUNT+start+n+(n==PageSize?1:0);
    if(gameIndex>=gameEnd){gameIndex=0;gameTop=0;gameEnd=GAME_COUNT;}
}
void drawGameMenuFull(){
    readGames();
    tft.fillScreen(TH().bg);drawHeader("Game Library");drawFooter("Up/Down select   OK launch","Back");
    for(int i=gameTop;i<gameTop+PageSize && i<gameEnd;++i){
        auto r=gameRow(i-gameTop);int slot=i-std::max(GAME_COUNT,gameTop);
        if(i>=GAME_COUNT && (slot>=PageSize || !gameIds[slot][0]))continue;
        bool doom=i==0,selected=i==gameIndex;
        uint16_t bg=doom?(selected?fmui::rgb(0x50343b):fmui::rgb(0x382b34)):selected?TH().selbg:TH().panel;
        uint16_t ink=doom?fmui::rgb(0xffe7bf):TH().text;
        tft.fillRoundRect(r.x,r.y,r.w,r.h,6,bg);
        if(selected)tft.fillRoundRect(r.x+2,r.y+5,3,r.h-10,1,doom?fmui::rgb(0xe7aa69):TH().accent);
        const char *name=i<GAME_COUNT?uiLabel(GAME_ITEMS[i]):gameNames[slot];
        int titleH=doom?r.h*3/5:r.h;
        fmui::Rect title{r.x+13,r.y+1,r.w-90,titleH};
        if(doom)fmui::wordmark(tft,title,fmui::DoomMark,ink,bg);
        else fmui::text(tft,title,name,ink,bg);
        if(doom)fmui::text(tft,{r.x+14,r.y+titleH-1,r.w-90,r.h-titleH},"PrBoom",fmui::rgb(0xe0c4af),bg);
        int x=r.x+r.w-59,y=r.y+(r.h-21)/2;
        uint16_t action=doom?fmui::rgb(0x75504c):bg;
        if(doom)tft.fillRoundRect(x,y,48,21,8,action);
        fmui::text(tft,{x,y,48,21},uiLabel(doom?"Play":"Open"),ink,action,fmui::Center);
    }
}
void drawGameMenuSelectionOnly(int,int){drawGameMenuFull();}
int gameHit(){
    for(int n=0;n<PageSize && n+gameTop<gameEnd;++n){
        auto row=gameRow(n);
        if(usbInputHit(row.x,row.y,row.w,row.h))return gameTop+n;
    }
    return -1;
}
void gamesRefresh(uint32_t now){
    if(now-gameScanAt<2000)return;
    gameScanAt=now;
    char ids[PageSize][25];memcpy(ids,gameIds,sizeof(ids));int end=gameEnd,idx=gameIndex;
    readGames();if(end!=gameEnd || idx!=gameIndex || memcmp(ids,gameIds,sizeof(ids)))drawGameMenuFull();
}
void launchSelectedGame(){
    if(gameIndex<GAME_COUNT){enterApp(gameApps[gameIndex]);return;}
    int slot=gameIndex-std::max(GAME_COUNT,gameTop);
    if(slot>=0&&slot<PageSize&&gameIds[slot][0]){char id[25];strcpy(id,gameIds[slot]);enterApp(APP_FRESTORE_APPS);frestoreOpenInstalled(id);}
}
// Expose indices to apps.cpp
int& __appsIndex(){ return appsIndex; }
int  __appsCount(){ return APPS_COUNT; }
int __appsMenuRowAt(int y){int top=uiMenuTop(tft.width()),n=(y-top)/uiMenuRowHeight(tft.width(),34);return y>=top&&n<appsVisible()&&n+appsTop<APPS_COUNT?n+appsTop:-1;}
AppId __appsMenuToApp(int idx){ return appsMenuToApp(idx); }

int& __gameIndex(){ return gameIndex; }
int  __gameCount(){ return gameEnd; }
