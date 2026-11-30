#include "apps.h"
#include "frestore.h"
#include <freslest_video.h>
#include "../../usb_input.h"
#include "ui_layout.h"
#include "../../gfx.h"
#include "settings.h"

// ===== Apps menu =====
static const char* APPS_ITEMS[] = { "Calculator", "Note", "Paint", "Clock", "Camera", "Files", "Browser", "Settings", "Fres3Party", "Installed Apps", "Wi-Fi Update" };
static constexpr int APPS_COUNT = sizeof(APPS_ITEMS)/sizeof(APPS_ITEMS[0]);
static int appsIndex = 0;
static int appsTop = 0;
static int appsVisible(){return (tft.height()-uiMenuTop(tft.width())-24)/uiMenuRowHeight(tft.width(),34);}
static void appsScroll(){if(appsIndex<appsTop)appsTop=appsIndex;if(appsIndex>=appsTop+appsVisible())appsTop=appsIndex-appsVisible()+1;}

static void drawAppsRow(int i,bool selected){
 if(i<appsTop||i>=appsTop+appsVisible())return;
 int w=tft.width(),row=uiMenuRowHeight(w,34),x=uiMenuLeft(w),y=uiMenuTop(w,54)+(i-appsTop)*row;
 int box=uiCompact(w)?row-2:30;
 tft.fillRect(x-2,y-2,w-2*x+4,row,TH().bg);
 if(selected){tft.fillRoundRect(x,y,w-2*x,box,6,TH().selbg);tft.drawRoundRect(x,y,w-2*x,box,6,TH().accent);}
 tft.setTextColor(selected?TH().text:TH().dim,selected?TH().selbg:TH().bg);tft.setTextSize(2);
 tft.setCursor(uiMenuTextX(w),y+uiMenuTextY(w,8));tft.print(selected?"> ":"  ");tft.print(APPS_ITEMS[i]);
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
static int gameRow(){return (tft.height()-86)/PageSize;}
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
        int y=48+(i-gameTop)*gameRow(),slot=i-std::max(GAME_COUNT,gameTop);
        if(i>=GAME_COUNT && (slot>=PageSize || !gameIds[slot][0]))continue;
        bool doom=i==0;
        uint16_t bg=i==gameIndex?TH().selbg:TH().panel;
        tft.fillRoundRect(8,y,tft.width()-16,gameRow()-2,4,bg);
        tft.setTextSize(1);tft.setTextColor(TH().text,bg);tft.setCursor(16,y+5);
        tft.printf("%.*s",int((tft.width()-100)/6),i<GAME_COUNT?GAME_ITEMS[i]:gameNames[slot]);
        tft.setTextColor(TH().dim,bg);tft.setCursor(16,y+16);
        tft.print(doom?"VGA edition":i<GAME_COUNT?"Built-in":"Installed card");
        tft.setCursor(tft.width()-76,y+8);tft.print(doom&&freslest_video_output()!=FRESLEST_DISPLAY_VGA?"Needs VGA":"Launch");
    }
}
void drawGameMenuSelectionOnly(int,int){drawGameMenuFull();}
int gameHit(){
    for(int n=0;n<PageSize && n+gameTop<gameEnd;++n){
        if(usbInputHit(8,48+n*gameRow(),tft.width()-16,gameRow()-2))return gameTop+n;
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
    if(gameIndex<GAME_COUNT){if(gameIndex!=0||freslest_video_output()==FRESLEST_DISPLAY_VGA)enterApp(gameApps[gameIndex]);return;}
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
