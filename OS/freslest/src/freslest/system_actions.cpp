#include "system_actions.h"
#include "apps.h"
#include "desktop.h"
#include "factory_reset.h"
#include "fmui_paint.h"
#include "power_recovery.h"
#include "settings.h"
#include "text_entry.h"
#include "wifi_manager.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include <freslest_video.h>
#include <nvs.h>
#include <cstring>
#include <atomic>

namespace {
constexpr char Namespace[]="fl_setup";
constexpr uint8_t Schema=1;
constexpr uint16_t Background=0x0884,Panel=0x196a,Accent=0x2570,Ink=0xffff;
enum class Page { Power, Confirm, FinalReset, Welcome, Language, Device, Finish, Error };
Page page;
AppId previous=APP_MENU;
SystemAction pending;
unsigned focus=0, wifiEdit=0;
std::atomic<bool> turkish{false};
bool setupActive=false, readError=false;
char ssid[33]{}, password[65]{};
const char *error=nullptr;

bool save(bool finished){
    nvs_handle_t nvs;
    if(nvs_open(Namespace,NVS_READWRITE,&nvs)!=ESP_OK)return false;
    auto result=nvs_set_u8(nvs,"locale",turkish);
    if(finished && result==ESP_OK)result=nvs_set_u8(nvs,"schema",Schema);
    if(finished && result==ESP_OK)result=nvs_set_u8(nvs,"complete",1);
    if(result==ESP_OK)result=nvs_commit(nvs);
    nvs_close(nvs);
    return result==ESP_OK;
}

const char *actionName(SystemAction action){
    if(action==SystemAction::Sleep)return systemText("Deep Sleep","Derin Uyku");
    if(action==SystemAction::Restart)return systemText("Restart","Yeniden Başlat");
    return systemText("Factory Reset","Fabrika Ayarları");
}
const char *title(){
    switch(page){
        case Page::Power:return systemText("Power","Güç");
        case Page::Welcome:return systemText("Welcome to Freslest","Freslest'e hoş geldiniz");
        case Page::Language:return systemText("Choose your language","Dilinizi seçin");
        case Page::Device:return systemText("Device setup","Cihaz kurulumu");
        case Page::Finish:return systemText("Save and continue to the desktop","Kaydet ve masaüstüne geç");
        case Page::Error:return systemText("System message","Sistem mesajı");
        case Page::FinalReset:return systemText("Erase internal data now?","Dahili veriler silinsin mi?");
        default:return actionName(pending);
    }
}
unsigned rows(){return page==Page::Welcome||page==Page::Error?1:2;}
const char *option(unsigned row){
    switch(page){
        case Page::Power:return actionName(row?SystemAction::Restart:SystemAction::Sleep);
        case Page::Welcome:return systemText("Get started","Başla");
        case Page::Language:return row?"Türkçe":"English";
        case Page::Device:return row?systemText("Setup Wi-Fi","Wi-Fi ayarla"):systemText("Continue","İlerle");
        case Page::Finish:return row?systemText("Back","Geri"):systemText("Finish setup","Kurulumu bitir");
        case Page::Error:return readError?systemText("Restart","Yeniden Başlat"):systemText("Back","Geri");
        default:return row?systemText("Confirm","Onayla"):systemText("Cancel","Vazgeç");
    }
}
void text(int x,int y,int w,int h,const char *label,uint16_t bg=Background){
    fmui::text(tft,{x,y,w,h},label,Ink,bg);
}
int rowsAt(){return tft.height()<300?142:155;}
void draw(){
    const int x=24,w=tft.width()-2*x;
    tft.fillScreen(Background);
    tft.fillRect(0,0,tft.width(),4,0x5dff);
    text(x,12,w,24,"FRESLEST OS");
    tft.fillRoundRect(x,44,w,30,7,Panel);
    text(x+10,44,w-20,30,title(),Panel);
    if(page==Page::Device){
        text(x,80,w,18,freslest_video_output()==FRESLEST_DISPLAY_VGA?"VGA 640 x 480":FRESLEST_LCD_TAG+sizeof("FRESLEST_LCD:")-1);
        char flash[56];
        if(uint32_t bytes=systemFlashBytes()){
            snprintf(flash,sizeof(flash),uiLabel("Physical flash: %u MiB"),unsigned(bytes>>20));
            text(x,118,w,18,flash);
        }
        text(x,99,w,18,ssid[0]?systemText("Wi-Fi settings entered","Wi-Fi ayarları girildi"):systemText("Wi-Fi is optional","Wi-Fi isteğe bağlı"));
    }
    if(page==Page::Confirm && pending==SystemAction::Sleep)
        text(x,80,w,20,systemText("Wake with physical OK or BACK.","Fiziksel OK veya BACK ile uyanır."));
    if(page==Page::FinalReset || (page==Page::Confirm && pending==SystemAction::FactoryReset)){
        text(x,79,w,18,systemText("Deletes files, apps and settings","Dosyalar, uygulamalar, ayarlar"));
        text(x,98,w,18,systemText("and internal Doom saves.","ve dahili Doom kayıtları silinir."));
        text(x,117,w,18,systemText("Keeps firmware, SD and USB.","Sistem, SD ve USB korunur."));
    }
    if(page==Page::Finish)text(x,86,w,20,systemText("Ready to save your settings.","Ayarlar kaydedilmeye hazır."));
    if(page==Page::Error)text(x,82,w,22,error);
    for(unsigned i=0;i<rows();++i){
        int y=rowsAt()+int(i)*32;
        uint16_t background=i==focus?Accent:Panel;
        tft.fillRoundRect(x,y,w,27,6,background);
        text(x+12,y,w-24,27,option(i),background);
    }
    text(x,tft.height()-25,w,20,systemText("UP/DOWN   OK Select   BACK","YUKARI/AŞAĞI   OK Seç   BACK"));
}
void show(Page next,unsigned selected=0){page=next;focus=selected;draw();}
void close(){
    if(previous==APP_MENU)backToMenu();
    else enterApp(previous);
}
void fail(const char *reason){error=reason;show(Page::Error);}
void execute(){
    if(!freslestPowerCanStop()){
        fail(systemText("Wait for startup and eject USB.","Açılışı bekleyin ve USB'yi çıkarın."));
        return;
    }
    const bool reset=pending==SystemAction::FactoryReset;
    if(reset && factoryResetRequest()!=ESP_OK){
        fail(systemText("Unable to schedule reset.","Sıfırlama isteği kaydedilemedi."));
        return;
    }
    if(!freslestPowerExecute(pending==SystemAction::Sleep,reset))
        fail(systemText("Cannot stop safely now.","Sistem şu an güvenle durdurulamıyor."));
}
void accept(){
    switch(page){
        case Page::Power:pending=focus?SystemAction::Restart:SystemAction::Sleep;show(Page::Confirm);break;
        case Page::Confirm:
            if(!focus)close();
            else if(pending==SystemAction::FactoryReset)show(Page::FinalReset);
            else execute();
            break;
        case Page::FinalReset:if(focus)execute();else close();break;
        case Page::Welcome:show(Page::Language,turkish);break;
        case Page::Language:
            if(setupActive){turkish=focus==1;show(Page::Device);}
            else if(systemSetTurkish(focus==1))close();
            else fail(systemText("Cannot store language.","Dil kaydedilemedi."));
            break;
        case Page::Device:
            if(focus){wifiEdit=1;textEntryBegin(systemText("Wi-Fi network","Wi-Fi ağı"),ssid,32);}
            else show(Page::Finish);
            break;
        case Page::Finish:
            if(focus){show(Page::Device);break;}
            text(24,111,tft.width()-48,18,systemText("Saving settings...","Ayarlar kaydediliyor..."));
            gfxPresent();
            if((ssid[0]&&!settingsSaveWifiForSetup(ssid,password)) || !save(true)){
                fail(systemText("Cannot store setup settings.","Kurulum ayarları kaydedilemedi."));break;
            }
            if(ssid[0])wifiManagerRequest();
            memset(password,0,sizeof(password));
            setupActive=false;desktopLocaleChanged();backToMenu();break;
        case Page::Error:
            if(readError)ESP.restart();
            else if(setupActive)show(Page::Welcome);
            else close();
            break;
    }
}
void open(Page initial,unsigned selected=0){
    previous=app==APP_SET_FLASHRESET?APP_SETTINGS:app;
    if(initial==Page::Power && desktopVisible() && !desktopHasWindow())previous=APP_MENU;
    enterApp(APP_SYSTEM_ACTION);
    show(initial,selected);
}
}

bool systemTurkish(){return turkish;}
const char *systemText(const char *english,const char *translated){return turkish?translated:english;}
bool systemSetTurkish(bool enabled){
    const bool old=turkish.load();
    turkish=enabled;
    if(save(false)){desktopLocaleChanged();return true;}
    turkish=old;
    return false;
}
bool systemSetupBegin(){
    nvs_handle_t nvs;
    auto result=nvs_open(Namespace,NVS_READONLY,&nvs);
    const bool legacyCandidate=result==ESP_ERR_NVS_NOT_FOUND;
    uint8_t complete=0, locale=0, schema=0;
    if(result==ESP_OK){
        result=nvs_get_u8(nvs,"complete",&complete);
        if(result==ESP_OK && complete)result=nvs_get_u8(nvs,"schema",&schema);
        auto lang=nvs_get_u8(nvs,"locale",&locale);
        if(lang!=ESP_OK && lang!=ESP_ERR_NVS_NOT_FOUND)result=lang;
        if(lang==ESP_OK && locale<=1)turkish=locale==1;
        else if(complete || lang==ESP_OK)result=ESP_ERR_INVALID_STATE;
        nvs_close(nvs);
    }
    if(result==ESP_OK && complete==1 && schema==Schema)return false;
    readError=(result!=ESP_OK && result!=ESP_ERR_NVS_NOT_FOUND)||complete>0;
    if(legacyCandidate){
        auto old=nvs_open("freslest",NVS_READONLY,&nvs);
        if(old==ESP_OK){
            uint8_t oldTheme=0;
            old=nvs_get_u8(nvs,"dark",&oldTheme);
            nvs_close(nvs);
            if(old==ESP_OK){
                if(save(true))return false;
                readError=true;
            }
        }
        if(old!=ESP_OK && old!=ESP_ERR_NVS_NOT_FOUND)readError=true;
    }
    setupActive=true;
    error=systemText("Setup data could not be read.","Kurulum verisi okunamadı.");
    open(readError?Page::Error:Page::Welcome);
    return true;
}
void systemPowerMenu(){open(Page::Power);}
void systemLanguageMenu(){open(Page::Language,turkish);}
void requestSystemAction(SystemAction action){
    pending=action;open(Page::Confirm);
}
void systemActionLoop(){
    if(wifiEdit){
        auto result=textEntryTakeResult(wifiEdit==1?ssid:password,wifiEdit==1?sizeof(ssid):sizeof(password));
        if(result==TextEntryResult::None)return;
        if(result==TextEntryResult::Accepted && wifiEdit==1 && ssid[0]){
            wifiEdit=2;textEntryBegin(systemText("Wi-Fi password","Wi-Fi parolası"),"",64,true);return;
        }
        if(result==TextEntryResult::Cancelled){ssid[0]=0;memset(password,0,sizeof(password));}
        wifiEdit=0;draw();return;
    }
    if(bBack.pressed()){
        if(readError||page==Page::Welcome)return;
        if(!setupActive)close();
        else if(page==Page::Finish)show(Page::Device);
        else if(page==Page::Device)show(Page::Language,turkish);
        else show(Page::Welcome);
        return;
    }
    if(rows()==2 && (bUp.pressed()||bDown.pressed()||bLeft.pressed()||bRight.pressed())){focus^=1;draw();}
    for(unsigned i=0;i<rows();++i)if(usbInputHit(24,rowsAt()+int(i)*32,tft.width()-48,27)){
        focus=i;accept();return;
    }
    if(bOk.pressed())accept();
}
