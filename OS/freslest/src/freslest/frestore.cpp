#include "frestore.h"
#include "party_link.h"
#include "party_origin.h"
#include "party_storage.h"
#include "fpm_panel.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "apps.h"
#include "fmui_controls.h"
#include "coreboost.h"
#include "system_status.h"
#include "storage_init.h"
#include "storage_io.h"
#include "text_entry.h"
#include "usb_storage.h"
#include <WiFi.h>
#include <atomic>
#include <cstring>
#include <esp_app_desc.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_heap_caps.h>
#include <nvs.h>

namespace {
using namespace frestore;
enum class Job { Idle, Scan, Catalog, Install, Open, Remove, Capacity };
enum class View { List, Detail, Destination, Card, ConfirmRemove, Usb, Trust };
EXT_RAM_BSS_ATTR FreStoreTrust candidate;
char candidateId[17];
uint32_t proposedAt=0;
Job job=Job::Idle;
View view=View::List;
std::atomic<bool> done{false},cancelled{false};
std::atomic<unsigned> progress{0};
EXT_RAM_BSS_ATTR App offers[MaxApps];
EXT_RAM_BSS_ATTR char payload[CatalogBytes+1];
EXT_RAM_BSS_ATTR Card card;
EXT_RAM_BSS_ATTR party::Install installer;
App choice{};
party::Item local{};
party::Plan placement{};
PartyVolume volumes[3]{};
uint64_t selectionMount[3]{};
unsigned count=0,page=0,pages=0,category=0,selected=0,top=0,lineTop=0;
bool pendingCatalog=false;
std::atomic<bool> catalogVerified{false};
bool installedOnly=false,edit=false,dirty=true,refreshRequested=true,initialized=false;
uint32_t mediaAt=0,usbRevision=0;
uint64_t sdId=0;
bool sdOnline=false;
int dest=0;
char query[35]{},queuedId[25]{};
const char *message="", *workerMessage="";
constexpr const char *cats[]={"All","Tools","Education","Media","Games"};
bool fail(const char *reason){workerMessage=reason;return false;}
bool download(const char *route,size_t limit,size_t &received,bool asset=false){
    received=0;
    if(!party::isConfigured())return fail("Open USB to link your store.");
    if(WiFi.status()!=WL_CONNECTED)return fail("Connect to Wi-Fi to browse the catalog.");
    struct tm clock{};if(!rtcGetLocal(clock))return fail("Waiting for the clock to sync for HTTPS.");
    char url[360];if(snprintf(url,sizeof(url),"%s%s",party::centralOrigin(),route)>=(int)sizeof(url))return fail("Catalog URL is too long.");
    esp_http_client_config_t cfg{};cfg.url=url;cfg.user_agent="Freslest-OS/1.5";cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.disable_auto_redirect=true;cfg.timeout_ms=5000;cfg.buffer_size=1024;
    auto h=esp_http_client_init(&cfg);if(!h)return fail("Not enough memory for HTTPS.");
    bool ok=false;workerMessage="HTTPS connection failed.";
    if(esp_http_client_open(h,0)==ESP_OK){
        auto bytes=esp_http_client_fetch_headers(h);
        if(esp_http_client_get_status_code(h)!=200)workerMessage="Package or catalog is unavailable.";
        else if(bytes<=0 || static_cast<uint64_t>(bytes)>limit || (asset && (size_t)bytes!=limit))
            workerMessage="The server returned an invalid content length.";
        else{
            ok=true;
            while(ok && received<(size_t)bytes && !cancelled.load()){
                if(job==Job::Install && storage::generation(dest)!=selectionMount[dest]){
                    ok=fail("Storage removed. Installation cancelled.");break;
                }
                char *buffer=asset?payload:payload+received;
                size_t block=std::min<size_t>(boost::ioBlock(),bytes-received);
                int n=esp_http_client_read(h,buffer,block);
                if(n<=0){ok=fail("Download interrupted.");break;}
                if(asset){
                    const char *error=installer.append(reinterpret_cast<uint8_t*>(buffer),n);
                    if(error){ok=fail(error);break;}
                }
                received+=n;
                if(job==Job::Install)progress.store((uint64_t)(asset?choice.size+received:received)*100/
                                                    ((uint64_t)choice.size+choice.assetSize));
            }
            if(cancelled.load())ok=fail("Download cancelled.");
            else if(ok && !esp_http_client_is_complete_data_received(h))ok=fail("Incomplete response.");
        }
    }
    esp_http_client_cleanup(h);return ok;
}
void fetchPage(){
    catalogVerified.store(false);
    char escaped[sizeof(query)*3+1],route[180];char *out=escaped;
    constexpr char hex[]="0123456789ABCDEF";
    for(const unsigned char *p=(const unsigned char*)query;*p;++p){
        if(isalnum(*p)||*p=='-'||*p=='_')*out++=*p;
        else{*out++='%';*out++=hex[*p>>4];*out++=hex[*p&15];}
    }
    *out=0;
    snprintf(route,sizeof(route),"/v1/catalog?page=%u&category=%u&q=%s",page,category,escaped);
    size_t n;unsigned actual=0;
    if(download(route,CatalogBytes,n)){
        if(parseCatalog(payload,n,party::publisher(0).key,offers,count,&actual,&pages) && actual==page){
            catalogVerified.store(true);workerMessage=count?"Catalog verified.":"No matching applications.";}
        else{count=0;pages=0;workerMessage="Invalid catalog signature or page.";}
    }else{count=0;pages=0;}
}
void wifiInstall(){
    char route[90];snprintf(route,sizeof(route),"/v1/packages/%s/%lu",choice.id,(unsigned long)choice.version);
    size_t n;
    if(!download(route,choice.size,n))return;
    if(!matches(payload,n,choice)){workerMessage="Invalid package checksum.";return;}
    workerMessage=installer.begin(dest,payload,n,choice.id,choice.version,choice.assetSize,selectionMount[dest]);
    if(workerMessage)return;
    if(choice.assetSize){
        strcat(route,"/asset");
        if(!download(route,choice.assetSize,n,true)){installer.cancel();return;}
    }
    if(cancelled.load()){installer.cancel();workerMessage="Installation cancelled.";return;}
    workerMessage=installer.commit();
    if(!workerMessage){progress.store(100);workerMessage="Installed.";party::scanRegistry();}
}
void work(void*){
    switch(job){
    case Job::Capacity:
        for(unsigned i=0;i<3;++i){
            selectionMount[i]=storage::generation(i);
            volumes[i]=fres3Volume(i);
            if(selectionMount[i]!=storage::generation(i))volumes[i]={};
        }
        break;
    case Job::Scan: workerMessage=party::scanRegistry()?"":"Cannot read installed applications.";break;
    case Job::Catalog: fetchPage(); break;
    case Job::Install: wifiInstall();break;
    case Job::Open: workerMessage=party::readInstalled(local.where,card)?"":"Storage changed or package is invalid.";break;
    case Job::Remove:
        workerMessage=party::removeInstalled(local.where)?"App removed.":"Cannot remove. Check the storage.";
        party::scanRegistry();break;
    default:break;
    }
    done.store(true,std::memory_order_release);vTaskDelete(nullptr);
}
bool start(Job next){
    if(job!=Job::Idle || partyLinkBusy())return false;
    job=next;done.store(false);cancelled.store(false);progress.store(0);workerMessage="";
    if(!boost::ioHeadroom(17408) || xTaskCreatePinnedToCore(work,"fres3party",17408,nullptr,2,nullptr,boost::ioCore())!=pdPASS){
        job=Job::Idle;message="Not enough memory for Fres3Party.";dirty=true;return false;
    }
    dirty=true;return true;
}
void destination();
void finishJob(){
    if(job==Job::Idle || !done.load(std::memory_order_acquire))return;
    auto last=job;job=Job::Idle;message=workerMessage?workerMessage:"";
    if(last==Job::Capacity)destination();
    if(last==Job::Open && !*message){
        if(fpm::store.image.size)fpm::store.open(local.where.owner!=4);
        view=View::Card;lineTop=0;
    }
    if(last==Job::Install || last==Job::Remove)view=View::List;
    dirty=true;
}
bool localRow(unsigned row,party::Item &item){
    return party::registryPage(false,row,&item,1)==1;
}
bool hasRow(unsigned row){
    if(!installedOnly)return row<count;
    party::Item item{};return localRow(row,item);
}
void showLocal(const char *id){
    queuedId[0]=0;
    if(party::findInstalled(id,local)){view=View::Detail;start(Job::Open);}
    else {view=View::List;message="Installed application is unavailable.";dirty=true;}
}
int rows(){return std::max<int>(1,(tft.height()-116)/23);}
void button(int x,int y,int w,const char *s,bool on=false){
    if(w>180)fmui::row({x,y,w,20},s,on);
    else fmui::button({x,y,w,20},s,on);
}
void wrap(const char *s,int x,int y,int maxRows){
    int width=tft.width()-2*x;
    for(int i=0;i<maxRows && *s;++i){
        fmui::mono({x,y+12*i,width,12},s,TH().text,TH().bg);
        s+=uiPrefix(s,width/6);
    }
}
void draw(){
    int w=tft.width(),h=tft.height();dirty=false;
    if(job==Job::Idle && view==View::Card && fpm::store.image.size){fpm::store.paint(false);return;}
    tft.fillScreen(TH().bg);drawHeader(installedOnly?"Installed Apps":"Fres3Party");
    drawFooter("OK Select   FIRE Refresh","BACK Return");
    if(job!=Job::Idle){
        fmui::label({12,49,w-24,22},fres3Activity(),TH().text,TH().bg);
        if(job==Job::Install){
            fmui::meter({12,78,w-24,10},progress.load(),100);
            fmui::format({12,94,w-24,16},TH().accent,TH().bg,"%u%%",unsigned(progress.load()));
        }
        if(job==Job::Install || job==Job::Catalog)button(12,125,76,"Cancel");
        return;
    }
    if(view==View::Trust){
        fmui::label({12,46,w-24,20},"Trust this Fres3Party store?",TH().accent,TH().bg);
        wrap(candidate.origin,12,68,3);
        fmui::format({12,106,w-24,18},TH().text,TH().bg,"Key  %s",candidateId);
        wrap("Compare the key with your server. Physical OK saves and restarts.",12,128,3);
        button(12,h-74,140,"OK Save & restart",true);
    }else if(view==View::Usb){
        wrap(usbInputViewerMode()?"Connect USB/OTG. In Device manager choose Link store. Check the key on this screen.":"Connect over native USB/OTG. Switching roles restarts the device and releases USB Host peripherals.",12,46,5);
        button(12,h-74,140,usbInputViewerMode()?"Return to USB Host":"Enable USB transfer");
    }else if(view==View::Card){
        fmui::label({12,44,w-24,20},card.name,TH().accent,TH().bg);
        for(unsigned i=lineTop;i<card.count && i-lineTop<(unsigned)((h-100)/14);++i)wrap(card.lines[i],12,66+14*(i-lineTop),1);
    }else if(view==View::ConfirmRemove){
        wrap("Remove this installed application from the selected storage?",12,48,3);
        button(12,h-74,100,"Remove");button(120,h-74,84,"Cancel");
    }else if(view==View::Destination){
        wrap("Select installation location",12,46,1);
        for(unsigned i=0;i<3;++i){

            char s[88];
            if(!volumes[i].mounted)snprintf(s,sizeof(s),"%s  -  unavailable",party::targetName(i));
            else if(volumes[i].readOnly || !volumes[i].total)
                snprintf(s,sizeof(s),"%s  -  %s",party::targetName(i),uiLabel(volumes[i].readOnly?"Read only":"Space unknown"));
            else snprintf(s,sizeof(s),"%s  %llu KiB free%s",party::targetName(i),
                (unsigned long long)(volumes[i].free/1024),(placement.enabled&(1u<<i))?"":"  - incompatible or full");
            fmui::row({12,65+int(i)*23,w-24,20},s,(int)i==dest,nullptr,
                      fmui::RowIcon::None,placement.enabled&(1u<<i));
        }
        fmui::button({12,h-74,80,20},uiLabel("Install"),dest<0?fmui::State::Disabled:fmui::State::Focused);
        button(99,h-74,80,"Cancel");
    }else if(view==View::Detail){
        fmui::label({12,44,w-24,15},installedOnly?local.name:choice.name,TH().text,TH().bg);
        fmui::Rect info{12,59,w-24,16};
        if(installedOnly)fmui::format(info,TH().accent,TH().bg,"Version %lu   %s",(unsigned long)local.where.version,party::targetName(local.where.volume));
        else{
            fmui::format(info,TH().accent,TH().bg,"v%lu   %llu B   OS %s+",(unsigned long)choice.version,
                       (unsigned long long)choice.size+choice.assetSize,choice.minimumOs);
            wrap(choice.developer,12,77,1);wrap(choice.description,12,93,3);
        }
        if(installedOnly)button(12,h-74,74,"Open");
        else button(12,h-74,74,local.where.version?(local.where.version<choice.version?"Update":"Install to"):"Install");
        if(local.where.version){button(92,h-74,80,"Remove");if(!installedOnly)button(180,h-74,70,"Open");}
    }else{
        if(!installedOnly){
            button(8,44,64,query[0]?query:"Search");button(74,44,62,cats[category]);
            button(138,44,52,"USB");button(192,44,47,"Prev");button(241,44,47,"Next");
        } else button(8,44,98,"Refresh");
        for(int i=0;i<rows();++i){
            unsigned n=top+i;party::Item row{};
            if(installedOnly?!localRow(n,row):n>=count)break;
            button(10,66+i*23,w-20,installedOnly?row.name:offers[n].name,n==selected);
        }
    }
    if(message && *message)wrap(message,10,h-48,2);
    else if(view==View::List && !installedOnly){fmui::format({10,h-46,w-20,18},TH().dim,TH().bg,"Page %u / %u",pages?page+1:0,pages);}
}
void catalog(unsigned next){page=next;selected=top=0;count=0;start(Job::Catalog);}
void destination(){
    placement=party::plan(choice.size,choice.assetSize,choice.targetMask,volumes,!usbInputHostMode());
    dest=placement.preferred;
    if(frestore::newerOsVersion(choice.minimumOs,esp_app_get_description()->version)){
        message="Update Freslest OS to install this package.";return;
    }
    view=View::Destination;
    if(dest<0)message="No compatible storage has enough free space.";
    else if(dest==party::Sd)message="SD Card selected automatically.";
    else message="Choose a location and select Install.";
}
}
bool frestoreReadTrust(FreStoreTrust &out){
    out={CONFIG_FRESLEST_STORE_ORIGIN,CONFIG_FRESLEST_STORE_PUBLIC_KEY};
    nvs_handle_t handle;
    if(nvs_open("fl_store",NVS_READONLY,&handle)==ESP_OK){
        FreStoreTrust legacy{};size_t size=sizeof(legacy);char id[17];
        if(nvs_get_blob(handle,"trust_v1",&legacy,&size)==ESP_OK && size==sizeof(legacy) &&
            !legacy.origin[sizeof(legacy.origin)-1] && !legacy.key[sizeof(legacy.key)-1] &&
            !strncmp(legacy.origin,"https://",8) && frestore::fingerprint(legacy.key,id))out=legacy;
        nvs_close(handle);
    }
    return !strncmp(out.origin,"https://",8) && out.key[0];
}
// The USB request can only display a proposal. Save after physical confirmation.
bool party::proposeServer(const char *origin,const char *key){
    if(app!=APP_FRESTORE || view!=View::Usb || job!=Job::Idle || !usbInputViewerMode() ||
       !validStoreOrigin(origin) || strlen(key)>=sizeof(candidate.key) ||
       !frestore::fingerprint(key,candidateId))return false;
    candidate={};strcpy(candidate.origin,origin);strcpy(candidate.key,key);
    proposedAt=millis();message="";view=View::Trust;dirty=true;
    return true;
}
bool partyLocalBusy(){return job!=Job::Idle || view==View::Trust;}
bool frestoreBusy(){return partyLocalBusy() || partyLinkBusy();}
const char *fres3Activity(){
    if(partyLinkBusy())return "USB transfer";
    constexpr const char *states[]={"Idle","Reading storage","Loading catalog","Installing via Wi-Fi","Opening app","Removing app","Reading storage"};
    return states[(unsigned)job];
}
unsigned fres3Progress(){return partyLinkBusy()?partyLinkProgress():progress.load();}
void partyRefreshRegistry(){refreshRequested=true;}
void partyStoreTick(uint32_t now){
    finishJob();
    if(queuedId[0] && job==Job::Idle && !refreshRequested){char id[25];strcpy(id,queuedId);showLocal(id);}
    if(now-mediaAt>=300 || !initialized){
        mediaAt=now;bool sd=freslestSdMounted();
        uint64_t id=sd?party::mediaIdentity(party::Sd,false):0;
        auto revision=usbStorageInfo().revision;
        if(sd!=sdOnline || revision!=usbRevision || id!=sdId)refreshRequested=true;
        sdOnline=sd;sdId=id;usbRevision=revision;initialized=true;
        if(view==View::Card && ((local.where.volume==party::Sd && (!sd || id!=local.where.media)) ||
           (local.where.volume==party::Usb && usbStorageInfo().state!=UsbStorageState::Ready))){
            view=View::List;message="Application storage was disconnected.";dirty=true;
        }
    }
    if(pendingCatalog && !frestoreBusy() && start(Job::Catalog))pendingCatalog=false;
    if(refreshRequested && !freslestSdBusy() && !usbStorageInfo().busy &&
       !frestoreBusy() && start(Job::Scan))refreshRequested=false;
    // The SD service protects active leases, including Doom and Files.
    freslestSdPoll(now);
}
unsigned frestoreInstalledPage(bool games,unsigned offset,char names[][35],char ids[][25],unsigned capacity){
    unsigned n=0;
    for(;n<capacity;++n){
        party::Item item{};if(!party::registryPage(games,offset+n,&item,1))break;
        strcpy(names[n],item.name);strcpy(ids[n],item.where.id);
    }
    return n;
}
bool frestoreOpenInstalled(const char *id){
    if(!frestore::validId(id))return false;
    strlcpy(queuedId,id,sizeof(queuedId));return true;
}
void frestoreEnter(bool localOnly){
    installedOnly=localOnly;view=View::List;selected=top=category=page=0;query[0]=0;edit=false;
    if(usbInputHostMode())usbStorageBegin();
    // An initial background registry scan can finish after opening the storefront.
    if(localOnly)partyRefreshRegistry();
    else if(!party::isConfigured()){
        count=pages=0;pendingCatalog=false;view=View::Usb;message="";
    }else {count=0;pages=0;pendingCatalog=!start(Job::Catalog);}
    draw();
}
void frestoreExit(){if(view==View::Trust)view=View::Usb;pendingCatalog=false;if(edit)textEntryCancel();edit=false;queuedId[0]=0;}
void frestoreLoop(){
    static unsigned shown=101;
    partyStoreTick(millis());
    if(job!=Job::Idle){
        if((job==Job::Catalog || job==Job::Install) && (bBack.pressed() || usbInputHit(12,125,76,20)))cancelled.store(true);
        if(dirty || shown!=progress.load()){shown=progress.load();draw();}
        return;
    }
    if(view==View::Card && fpm::store.image.size){
        if(bBack.pressed() || usbPointer.rightClick){fpm::store.release();view=View::Detail;draw();}
        else if(dirty)draw();
        else fpm::store.input(false);
        return;
    }
    if(edit){auto result=textEntryTakeResult(query,sizeof(query));if(result==TextEntryResult::None)return;
        edit=false;if(result==TextEntryResult::Accepted)catalog(0);draw();return;}
    int h=tft.height(),w=tft.width();
    int step=bDown.pressed() || usbPointer.wheel<0?1:bUp.pressed() || usbPointer.wheel>0?-1:0;
    bool ok=bOk.pressed(),back=bBack.pressed();bool changed=true;
    if(view==View::Trust){
        const uint32_t age=millis()-proposedAt;
        if(back || age>60000){view=View::Usb;message="Store unchanged.";draw();return;}
        if(ok && age>=1000 && digitalRead(BTN_OK)==LOW){
            if(party::saveServer(candidate)){ESP.restart();return;}
            view=View::Usb;message="Cannot save store.";dirty=true;
        }
        if(dirty)draw();
        return;
    }
    if(back){
        if(view==View::List){enterApp(APP_APPS);return;}
        view=(view==View::Card || view==View::Destination || view==View::ConfirmRemove)?View::Detail:View::List;
        message="";
    }else if(view==View::Usb){
        if(ok || usbInputHit(12,h-74,140,20))usbInputSwitchViewer(!usbInputViewerMode());
    }else if(view==View::Card){
        if(step)lineTop=constrain((int)lineTop+step,0,std::max(0,(int)card.count-(h-100)/14));else changed=false;
    }else if(view==View::ConfirmRemove){
        if(ok || usbInputHit(12,h-74,100,20))start(Job::Remove);
        else if(usbInputHit(120,h-74,84,20))view=View::Detail;else changed=false;
    }else if(view==View::Destination){
        for(int i=1;i<3;++i)if((placement.enabled&(1u<<i)) && selectionMount[i]!=storage::generation(i)){
            placement.enabled&=~(1u<<i);volumes[i]={};dirty=true;
            if(dest==i){dest=-1;message="Storage changed. Select again.";}
        }
        if(step && placement.enabled)for(int i=0;i<3;++i){dest=(dest+step+3)%3;if(placement.enabled&(1u<<dest))break;}
        for(unsigned i=0;i<3;++i)if((placement.enabled&(1u<<i)) && usbInputHit(12,65+i*23,w-24,20))dest=i;
        if(usbInputHit(99,h-74,80,20))view=View::Detail;
        else if((ok || usbInputHit(12,h-74,80,20)) && dest>=0)start(Job::Install);
        else changed=step || usbPointer.click;
    }else if(view==View::Detail){
        if(local.where.version && (bFire.pressed() || usbInputHit(92,h-74,80,20)))view=View::ConfirmRemove;
        else if(!installedOnly && local.where.version && (bRight.pressed() || usbInputHit(180,h-74,70,20)))start(Job::Open);
        else if(ok || usbInputHit(12,h-74,74,20)){if(installedOnly)start(Job::Open);else start(Job::Capacity);}
        else changed=false;
    }else if(!installedOnly && (usbInputHit(8,44,64,20) || (bFire.pressed() && bRight.down()))){
        textEntryBegin("Search Fres3Party",query,sizeof(query)-1);edit=true;return;
    }else if(!installedOnly && (usbInputHit(74,44,62,20) || (bFire.pressed() && bUp.down()))){
        category=(category+1)%(CategoryCount+1);catalog(0);
    }else if(!installedOnly && (usbInputHit(138,44,52,20) || (bFire.pressed() && bLeft.down()))){view=View::Usb;
    }else if(!installedOnly && (usbInputHit(192,44,47,20) || bLeft.pressed())){if(page)catalog(page-1);
    }else if(!installedOnly && (usbInputHit(241,44,47,20) || bRight.pressed())){if(page+1<pages)catalog(page+1);
    }else if(bFire.pressed() || (installedOnly && usbInputHit(8,44,98,20))){
        if(installedOnly)start(Job::Scan);else catalog(page);
    }else if(ok || usbInputHit(10,66,w-20,rows()*23)){
        unsigned n=ok?selected:top+(usbPointer.y-66)/23;
        if(hasRow(n)){selected=n;local={};if(installedOnly)localRow(n,local);
            else{choice=offers[n];party::findInstalled(choice.id,local);}view=View::Detail;message="";}
    }else if(step && (int)selected+step>=0 && hasRow(selected+step)){
        selected+=step;if(selected<top)top=selected;if(selected>=top+rows())top=selected-rows()+1;
    }else changed=false;
    if(dirty || changed)draw();
}

const char *fres3Connection(){
    if(!party::isConfigured())return party::publisher(0).fingerprint[0]?"USB only":"Not configured";
    if(WiFi.status()!=WL_CONNECTED)return "Offline";
    return catalogVerified.load()?"Catalog verified":"Not checked";
}
