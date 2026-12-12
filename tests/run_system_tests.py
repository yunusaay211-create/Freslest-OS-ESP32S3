"""Compile the real system UI against a simulated NVS, buttons and FMUI display."""
import os
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
ui=root/'OS/freslest/src/freslest'
source=(ui/'system_actions.cpp').read_text()
body=source[source.index('namespace {'):]
platform=r'''
#include <atomic>
#include <algorithm>
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include "system_actions.h"
#include "fmui_paint.h"
constexpr int ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_ERR_INVALID_STATE=2;
constexpr int NVS_READWRITE=1,NVS_READONLY=0,FRESLEST_DISPLAY_VGA=1;
using nvs_handle_t=std::string;
using Store=std::map<std::string,std::map<std::string,uint8_t>>;
Store persisted,staged;
bool commitOK=true;
int nvs_open(const char *ns,int mode,nvs_handle_t *h){
    *h=ns;staged=persisted;
    return mode || persisted.count(ns)?ESP_OK:ESP_ERR_NVS_NOT_FOUND;
}
int nvs_set_u8(nvs_handle_t ns,const char *k,uint8_t v){staged[ns][k]=v;return ESP_OK;}
int nvs_get_u8(nvs_handle_t ns,const char *k,uint8_t *v){
    if(!persisted[ns].count(k))return ESP_ERR_NVS_NOT_FOUND;
    *v=persisted[ns][k];return ESP_OK;
}
int nvs_commit(nvs_handle_t){if(!commitOK)return 5;persisted=staged;return ESP_OK;}
void nvs_close(nvs_handle_t){}
enum AppId{APP_MENU,APP_SYSTEM_ACTION,APP_SETTINGS,APP_SET_FLASHRESET};
AppId app=APP_MENU;
void enterApp(AppId a){app=a;}
void backToMenu(){app=APP_MENU;}
void desktopLocaleChanged(){}
bool desktopVisible(){return app==APP_MENU;}
bool desktopHasWindow(){return false;}
bool settingsSaveWifiForSetup(const char*,const char*){return true;}
void wifiManagerRequest(){}
bool canStop=true;
int requests=0,restarts=0,sleeps=0;
int factoryResetRequest(){++requests;return ESP_OK;}
bool freslestPowerCanStop(){return canStop;}
bool freslestPowerExecute(bool sleep,bool reset){if(reset)assert(requests);if(sleep)++sleeps;else ++restarts;return true;}
struct {void restart(){++restarts;}} ESP;
struct Button{bool edge=false;bool pressed(){return edge;}}bUp,bDown,bLeft,bRight,bOk,bBack;
bool usbInputHit(int,int,int,int){return false;}
enum class TextEntryResult{None,Accepted,Cancelled};
TextEntryResult textEntryTakeResult(char*,unsigned){return TextEntryResult::None;}
void textEntryBegin(const char*,const char*,int,bool=false){}
void gfxPresent(){}
int freslest_video_output(){return 0;}
#define FRESLEST_LCD_TAG "FRESLEST_LCD:ILI9341"
struct Screen{
    int w=320;
    int width(){return w;}
    int height(){return w==320?240:w==480?320:480;}
    void fillScreen(unsigned){}
    void fillRect(int x,int y,int width,int h,unsigned){assert(x>=0&&y>=0&&x+width<=w&&y+h<=height());}
    void fillRoundRect(int x,int y,int width,int h,int,unsigned c){fillRect(x,y,width,h,c);}
}tft;
'''
test=r'''
int main(){
    assert(fmui::prepareAtlas());
    for(int width:{320,480,640}){
        tft.w=width;persisted.clear();turkish=false;readError=false;setupActive=false;
        assert(systemSetupBegin()&&page==Page::Welcome);
        accept();assert(page==Page::Language);focus=1;accept();assert(page==Page::Device);
        assert(systemTurkish()&&!strcmp(uiLabel("Files"),"Dosyalar"));
        assert(persisted.empty()); // interrupted device setup
        assert(systemSetupBegin()&&page==Page::Welcome);
        accept();focus=1;accept();accept();assert(page==Page::Finish);
        commitOK=false;accept();assert(page==Page::Error&&persisted.empty());
        commitOK=true;show(Page::Finish);accept();assert(app==APP_MENU);
        assert(persisted["fl_setup"]["complete"]==1&&persisted["fl_setup"]["schema"]==1);
        turkish=false;assert(!systemSetupBegin()&&systemTurkish());
        commitOK=false;assert(!systemSetTurkish(false)&&systemTurkish());commitOK=true;
        assert(systemSetTurkish(false));assert(!systemSetupBegin()&&!systemTurkish());
        assert(!strcmp(uiLabel("Files"),"Files"));
        assert(uiPrefix("İıö",2)==4&&uiPrefix("İıö",3,3)==2);
        persisted["fl_setup"]["locale"]=7;assert(systemSetupBegin()&&readError&&page==Page::Error);
        persisted.clear();persisted["freslest"]["dark"]=1;assert(!systemSetupBegin());
        assert(persisted["fl_setup"]["complete"]==1);
        persisted["fl_setup"]["complete"]=0;assert(systemSetupBegin()&&page==Page::Welcome);
        setupActive=false;backToMenu();systemPowerMenu();
        assert(rows()==2&&!strcmp(option(0),"Deep Sleep")&&!strcmp(option(1),"Restart"));
        accept();assert(page==Page::Confirm&&!focus);accept();assert(app==APP_MENU);
        requests=restarts=sleeps=0;
        requestSystemAction(SystemAction::FactoryReset);
        focus=1;accept();assert(page==Page::FinalReset&&!focus&&!requests);
        accept();assert(!requests&&app==APP_MENU);
        canStop=false;requestSystemAction(SystemAction::FactoryReset);
        focus=1;accept();focus=1;accept();assert(page==Page::Error&&!requests);
        canStop=true;requestSystemAction(SystemAction::FactoryReset);
        focus=1;accept();focus=1;accept();assert(requests==1&&restarts==1&&!sleeps);
    }
}
'''
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    (tmp/'setup.cpp').write_text(platform+body+test)
    for name,sources in [('terminal',[root/'tests/test_terminal_io.cpp']),
                         ('setup',[tmp/'setup.cpp',ui/'system_labels.cpp',ui/'fmui_atlas.cpp'])]:
        exe=tmp/name
        subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DFRESLEST_LOCALE_TEST',
                        '-fsanitize=address,undefined','-fno-pie','-no-pie','-I',ui,*sources,'-lz','-o',exe],check=True)
        subprocess.run([exe],cwd=tmp,check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
        print('PASS',name)
