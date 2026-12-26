#include "terminal.h"
#include "terminal_io.h"
#include "system_labels.h"
#include "apps.h"
#include "coreboost.h"
#include "desktop.h"
#include "frestore.h"
#include "storage_init.h"
#include "system_actions.h"
#include "text_entry.h"
#include "usb_storage.h"
#include "../../gfx.h"
#include "fmui_controls.h"
#include "../../input.h"
#include "../../usb_input.h"
#include <WiFi.h>
#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freslest_hid.h>
#include <freslest_video.h>
#include <atomic>
#include <cstdarg>

namespace {
enum Cmd{Help,Ver,Sys,Cpu,Tasks,Mem,Storage,Uptime,Pwd,Ls,Cd,Cat,Mkdir,Touch,Cp,Mv,Rm,Wifi,Lang,Boost,Restart,Reboot,Sleep,Reset,Clear,Exit,Info,Usb,Vga};
struct Command{const char* name,*args;int min,max;};
constexpr Command registry[]={
 {"help","[command]",0,1},{"ver","",0,0},{"sysinfo","",0,0},{"cpu","",0,0},{"tasks","",0,0},
 {"mem","",0,0},{"storage","",0,0},{"uptime","",0,0},{"pwd","",0,0},{"ls","[path]",0,1},
 {"cd","[path]",0,1},{"cat","<file>",1,1},{"mkdir","<path>",1,1},{"touch","<file>",1,1},
 {"cp","<source> <dest>",2,2},{"mv","<source> <dest>",2,2},{"rm","<path>",1,1},{"wifi","status",1,1},
 {"lang","[tr|en]",0,1},{"coreboost","status|on|off",1,1},{"restart","",0,0},{"reboot","",0,0},
 {"sleep","",0,0},{"factory-reset","",0,0},{"clear","",0,0},{"exit","",0,0},{"info","",0,0},{"usb","",0,0},{"vga","",0,0}};
constexpr unsigned Line=78,Rows=64,Hist=8;
struct State{char rows[Rows][Line],history[Hist][termfs::Command],cmd[termfs::Command],cwd[termfs::Path];termfs::Request req;};
EXT_RAM_BSS_ATTR State state;
portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
unsigned sequence=0,kept=0,drawn=0,scroll=0,history=0,historyPos=0;
bool confirm=false,eraseSelected=false,editing=false,discard=false,tooLong=false;
std::atomic<bool> busy{false},cancel{false},finished{false};
int error;Cmd job;
const char *tr(const char *en,const char *tur){return systemText(en,tur);}
void emit(const char *msg){
    portENTER_CRITICAL(&lock);
    strlcpy(state.rows[sequence%Rows],msg,Line);++sequence;if(kept<Rows)++kept;
    portEXIT_CRITICAL(&lock);
}
void say(const char *fmt,...){char s[Line];va_list ap;va_start(ap,fmt);vsnprintf(s,sizeof(s),fmt,ap);va_end(ap);emit(s);}
int lookup(const char *s){for(unsigned i=0;i<sizeof(registry)/sizeof(*registry);++i)if(!strcmp(registry[i].name,s))return i;return -1;}
uint64_t identity(int v){return v==1?freslestSdIdentity():v==2?usbStorageInfo().revision:1;}
struct Mounts{
 bool held[3]{};
 bool mounted(int v){return fres3Volume(v).mounted;}
 bool acquire(int v){
    if(v<0||held[v])return true;
    return held[v]=v==0?mounted(0):v==1?freslestSdAcquire():usbStorageLock();
 }
 bool valid(int v){return v<0 || (held[v]&&(v==0||(v==1?freslestSdVerify(state.req.media[1]):usbStorageInfo().state==UsbStorageState::Ready&&identity(2)==state.req.media[2])));}
 int poll(int a,int b){vTaskDelay(1);return cancel.load()?ECANCELED:!valid(a)||!valid(b)?ENODEV:0;}
 const char *root(int v){return v==0?"/littlefs":v==1?freslestSdRoot():usbStorageRoot();}
 unsigned nonce(){return esp_random();}
 void emit(const char *s){::emit(s);}
 ~Mounts(){if(held[2])usbStorageUnlock();if(held[1])freslestSdRelease();}
};
void reportTasks(){
    unsigned cap=uxTaskGetNumberOfTasks()+8;
    auto *list=static_cast<TaskStatus_t*>(heap_caps_calloc(cap,sizeof(TaskStatus_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!list){error=ENOMEM;return;}
    const char *known[]={"CoreBoost","Terminal","loopTask","main","tiT","wifi","Tmr Svc","esp_timer","IDLE0","IDLE1","ipc0","ipc1"};
    TaskHandle_t handles[sizeof(known)/sizeof(*known)];
    for(unsigned i=0;i<sizeof(known)/sizeof(*known);++i)handles[i]=xTaskGetHandle(known[i]);
    unsigned n=uxTaskGetSystemState(list,cap,nullptr);
    const char *states[]={"Running","Ready","Blocked","Suspended","Deleted","N/A"};
    for(unsigned i=0;i<n&&!cancel.load();++i){
        const auto &t=list[i];const char *name="N/A";
        // pcTaskName is a pointer into a potentially deleted TCB after the snapshot.
        for(unsigned k=0;k<sizeof(known)/sizeof(*known);++k)if(t.xHandle==handles[k]){name=known[k];break;}
        say("#%u %s %s core %s",unsigned(t.xTaskNumber),name,uiLabel(states[std::min(unsigned(t.eCurrentState),5u)]),t.xCoreID==0?"0":t.xCoreID==1?"1":"any");
    }
    heap_caps_free(list);if(!n)error=EAGAIN;
}
void worker(void*){
    if(job==Tasks)reportTasks();
    else if(job==Storage){for(int v=0;v<3;++v){auto s=fres3Volume(v);
        if(s.mounted&&(!s.total||s.readOnly))say("%s %s",termfs::alias(v),uiLabel(s.readOnly?"Read only":"Space unknown"));
        else if(s.mounted)say("%s %llu / %llu KiB",termfs::alias(v),(unsigned long long)(s.free/1024),(unsigned long long)(s.total/1024));
        else say("%s --",termfs::alias(v));}}
    else{
        Mounts mounts;
        const auto &r=state.req;
        bool writesSd=(termfs::volume(r.from)==1 && (r.op==termfs::Make || r.op==termfs::Touch || r.op==termfs::Delete || r.op==termfs::Move)) ||
                      (termfs::volume(r.to)==1 && (r.op==termfs::Move || r.op==termfs::Copy));
        error=writesSd && freslestSdReadOnly()?EROFS:termfs::execute(state.req,mounts);
    }
    finished.store(true);busy.store(false);vTaskDelete(nullptr);
}
void start(Cmd c){
    job=c;error=0;discard=false;cancel.store(false);finished.store(false);busy.store(true);
    if(!boost::ioHeadroom(6144)||xTaskCreatePinnedToCore(worker,"Terminal",6144,nullptr,1,nullptr,0)!=pdPASS){busy.store(false);emit(tr("Worker unavailable","Görev başlatılamadı"));}
}
void complete(){
    if(busy.load()||!finished.exchange(false)||discard)return;
    if(error){say("%s %d: %s",tr("Error","Hata"),error,error==ECANCELED?tr("Cancelled","İptal edildi"):error==ENODEV?tr("Media changed or missing","Birim değişti veya yok"):strerror(error));return;}
    if(job==Cd){strcpy(state.cwd,state.req.from);emit(state.cwd);}
    else if(job==Rm&&!state.req.approved){confirm=true;eraseSelected=false;emit(state.req.from);}
    else if(job>=Mkdir&&job<=Rm)emit(tr("Done","Tamamlandı"));
}
void usage(int i){say("%s %s",registry[i].name,uiLabel(registry[i].args));}
void execute(){
    if(!*state.cmd)return;
    if(tooLong){emit(tr("Command too long; erase and retry","Komut çok uzun; silip tekrar deneyin"));return;}
    say("> %s",state.cmd);scroll=0;
    if(history==Hist){memmove(state.history,state.history+1,(Hist-1)*sizeof(state.history[0]));--history;}
    strcpy(state.history[history++],state.cmd);historyPos=history;
    char buf[termfs::Command];strcpy(buf,state.cmd);state.cmd[0]=0;
    termfs::Args a;if(!termfs::parse(buf,a)||!a.count){emit(tr("Invalid quoting or arguments","Geçersiz tırnak veya parametre"));return;}
    int i=lookup(a.v[0]);if(i<0){emit(tr("Unknown command. Type help.","Bilinmeyen komut. help yazın."));return;}
    int n=a.count-1;if(n<registry[i].min||n>registry[i].max){usage(i);return;}
    auto c=Cmd(i);const char *p=n?a.v[1]:"";
    if(c==Help){
        if(n){int idx=lookup(p);if(idx>=0)usage(idx);else emit(tr("Unknown command","Bilinmeyen komut"));return;}
        emit("help ver sysinfo cpu tasks mem storage uptime");emit("pwd ls cd cat mkdir touch cp mv rm");
        emit("wifi lang coreboost reboot restart sleep factory-reset");emit("clear exit info usb vga");
        emit(tr("Quote paths with spaces. help <command> shows usage.","Boşluklu yolu tırnaklayın. help <komut> kullanımı gösterir."));return;
    }
    if(c==Ver||c==Sys||c==Info){auto *d=esp_app_get_description();say("%s %s IDF %s",d->project_name,d->version,d->idf_ver);say("%s %s",d->date,d->time);
        if(c!=Ver){say("%s rev %u / %u MHz",ESP.getChipModel(),unsigned(ESP.getChipRevision()),unsigned(getCpuFrequencyMhz()));
            if(uint32_t bytes=systemFlashBytes())say(uiLabel("Physical flash: %u MiB"),unsigned(bytes>>20));
            else emit(uiLabel("Physical flash: unavailable"));
            say("PSRAM %u KiB",unsigned(ESP.getPsramSize()/1024));
            say("%s %dx%d",freslest_video_output()==FRESLEST_DISPLAY_VGA?"VGA":"LCD",desktopWidth(),desktopHeight());}return;}
    if(c==Cpu){say("%s %u MHz",tr("Shared clock","Ortak saat"),unsigned(getCpuFrequencyMhz()));auto s=boost::sample();
        for(int k=0;k<2;++k){if(!s.sequence||millis()-s.at>22000||s.cpu[k]<0)say("Core %d: N/A",k);else say("Core %d: %d%%",k,s.cpu[k]);}return;}
    if(c==Mem){emit(tr("KiB: total / free / largest block","KiB: toplam / boş / en büyük blok"));for(int k=0;k<2;++k){
        unsigned caps=MALLOC_CAP_8BIT|(k?MALLOC_CAP_SPIRAM:MALLOC_CAP_INTERNAL);say("%s %u / %u / %u",k?"PSRAM":uiLabel("Internal"),unsigned(heap_caps_get_total_size(caps)/1024),unsigned(heap_caps_get_free_size(caps)/1024),unsigned(heap_caps_get_largest_free_block(caps)/1024));}return;}
    if(c==Uptime){say("%llu s",(unsigned long long)(esp_timer_get_time()/1000000));return;}
    if(c==Pwd){emit(state.cwd);return;}
    if(c==Wifi){if(strcmp(p,"status"))usage(i);else if(WiFi.status()!=WL_CONNECTED)emit(tr("Disconnected","Bağlantı yok"));else say("%.32s %s %ld dBm",WiFi.SSID().c_str(),WiFi.localIP().toString().c_str(),long(WiFi.RSSI()));return;}
    if(c==Lang){if(n&&strcmp(p,"tr")&&strcmp(p,"en"))usage(i);else if(n&&!systemSetTurkish(!strcmp(p,"tr")))emit(tr("Save failed","Kaydedilemedi"));else emit(systemTurkish()?"tr":"en");return;}
    if(c==Boost){if(strcmp(p,"off")&&strcmp(p,"on")&&strcmp(p,"status"))usage(i);else if(strcmp(p,"status")&&!settingsSetBoostEnabled(!strcmp(p,"on")))emit(tr("Save failed","Kaydedilemedi"));else say("CoreBoost %s / %s",boost::active()?"on":"off",boost::name(boost::effective()));return;}
    if(c==Clear){portENTER_CRITICAL(&lock);kept=0;++sequence;portEXIT_CRITICAL(&lock);return;}
    if(c==Exit){backToMenu();return;}
    if(c==Reset||c==Restart||c==Reboot||c==Sleep){requestSystemAction(c==Sleep?SystemAction::Sleep:c==Reset?SystemAction::FactoryReset:SystemAction::Restart);return;}
    if(c==Usb){emit(freslest_hid_status());return;}
    if(c==Vga){freslest_video_diagnostics();emit(tr("Diagnostics sent to UART","Tanılama UART'a gönderildi"));return;}
    if(c==Tasks||c==Storage){if(c==Storage){
        if(uint32_t bytes=systemFlashBytes())say(uiLabel("Physical flash: %u MiB"),unsigned(bytes>>20));
        else emit(uiLabel("Physical flash: unavailable"));
        emit(tr("File volumes: free / total","Dosya alanı: boş / toplam"));
    }start(c);return;}
    auto &r=state.req;r={};r.op=termfs::Operation(c-Ls);
    if(c==Cd&&!strcmp(p,"..")){strcpy(r.from,state.cwd);char *s=strrchr(r.from,'/');if(s==r.from)r.from[1]=0;else if(s)*s=0;}
    else if(!termfs::resolve(state.cwd,n?p:c==Cd?"/":state.cwd,r.from)){emit(tr("Invalid path","Geçersiz yol"));return;}
    if(n==2&&!termfs::resolve(state.cwd,a.v[2],r.to)){emit(tr("Invalid destination","Geçersiz hedef"));return;}
    for(int k=0;k<3;++k)r.media[k]=identity(k);
    start(c);
}
void draw(){
    int w=tft.width(),h=tft.height(),cols=(w-18)/6,capacity=std::max(1,(h-120)/12);
    tft.fillScreen(TH().bg);drawHeader("Terminal");
    fmui::panel({5,44,w-10,h-116},TH().panel);
    unsigned end,count;
    portENTER_CRITICAL(&lock);end=sequence;count=kept;portEXIT_CRITICAL(&lock);
    drawn=end;scroll=std::min(scroll,count?count-1:0);
    int y=46+(capacity-1)*12;
    for(unsigned k=scroll;k<count&&y>=46;++k){
        char row[Line];portENTER_CRITICAL(&lock);memcpy(row,state.rows[(end-1-k)%Rows],Line);portEXIT_CRITICAL(&lock);
        size_t split=uiPrefix(row,cols);
        // A 77-byte line fits into at most two rows at 320 px.
        if(row[split]){fmui::mono({9,y,w-18,12},row+split,TH().text,TH().panel);y-=12;row[split]=0;}
        if(y>=46){fmui::mono({9,y,w-18,12},row,TH().text,TH().panel);y-=12;}
    }
    fmui::Rect prompt{6,h-65,w-84,30};
    fmui::panel(prompt,TH().selbg);
    auto field=fmui::inset(prompt,6);
    if(confirm || busy.load())
        fmui::label(field,confirm?tr("Delete this entry?","Bu öğe silinsin mi?"):tr("Working...","Çalışıyor..."),TH().text,TH().selbg);
    else
        fmui::format(field,TH().text,TH().selbg,"> %s_",state.cmd+std::max(0,int(strlen(state.cmd))+3-field.w/6));
    fmui::button({w-72,h-65,66,30},confirm?(eraseSelected?tr("Delete","Sil"):tr("Cancel","İptal")):busy.load()?tr("Cancel","İptal"):tr("Run","Çalıştır"),true);
    drawFooter(confirm?tr("L/R choose  OK confirm","L/R seç  OK onayla"):tr("Up/down history  Fire edit","Geçmiş: U/D  Yaz: Fire"),tr("L/R scroll  Back","L/R kaydır  Geri"));
}
}
bool terminalBusy(){return busy.load();}
void terminalCancel(){cancel.store(true);}
void desktopTerminalExit(){terminalCancel();discard=true;confirm=editing=false;textEntryCancel();usbInputTextMode(false);}
void desktopTerminalEnter(){
    if(!*state.cwd)strcpy(state.cwd,"/");
    scroll=0;tooLong=false;state.cmd[0]=0;historyPos=history;
    emit(tr("Freslest Terminal. Type help.","Freslest Terminal. help yazın."));usbInputTextMode(true);draw();
}
void desktopTerminalLoop(){
    if(!busy.load()&&finished.load()){complete();draw();}
    unsigned latest;portENTER_CRITICAL(&lock);latest=sequence;portEXIT_CRITICAL(&lock);
    bool changed=latest!=drawn;
    bool run=bOk.pressed()||usbInputHit(tft.width()-72,tft.height()-65,66,30);
    if(editing){auto result=textEntryTakeResult(state.cmd,sizeof(state.cmd));if(result==TextEntryResult::None)return;
        editing=false;tooLong=false;usbInputTextMode(true);draw();return;}
    if(confirm){
        if(bBack.pressed())confirm=false;
        else if(bLeft.pressed()||bRight.pressed()||usbInputHit(6,tft.height()-65,tft.width()-84,30))eraseSelected=!eraseSelected;
        else if(run){confirm=false;if(eraseSelected){state.req.approved=true;start(Rm);}}
        else return;
        draw();return;
    }
    if(busy.load()){if(run||bBack.pressed()){terminalCancel();emit(tr("Cancelling...","İptal ediliyor..."));changed=true;}}
    else{
        if(bBack.pressed()){backToMenu();return;}
        if(bFire.pressed()||usbInputHit(6,tft.height()-65,tft.width()-84,30)){editing=true;textEntryBegin(tr("Command","Komut"),state.cmd,sizeof(state.cmd)-1);return;}
        if(bUp.pressed()||bDown.pressed()){if(bUp.pressed()&&historyPos)--historyPos;if(bDown.pressed()&&historyPos<history)++historyPos;
            strcpy(state.cmd,historyPos<history?state.history[historyPos]:"");tooLong=false;changed=true;}
        for(int c;(c=usbInputCharacter())>=0;){size_t n=strlen(state.cmd);
            if(c==8||c==127){if(tooLong){state.cmd[0]=0;tooLong=false;}else if(n)state.cmd[n-1]=0;}
            else if(c>=32&&c<127){if(n+1<sizeof(state.cmd)){state.cmd[n]=char(c);state.cmd[n+1]=0;}else tooLong=true;}
            changed=true;}
        if(run){execute();if(app!=APP_TERMINAL)return;changed=true;}
    }
    if(bLeft.pressed()||usbPointer.wheel>0){if(scroll+1<Rows)++scroll;changed=true;}
    if(bRight.pressed()||usbPointer.wheel<0){if(scroll)--scroll;changed=true;}
    if(changed)draw();
}
