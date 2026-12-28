#include "party_storage.h"
#include "party_origin.h"
#include "fpm_panel.h"
#include "fpm2.h"
#include <nvs.h>
#include "frestore_starter.h"
#include "storage_init.h"
#include "storage_guard.h"
#include "storage_io.h"
#include "usb_storage.h"
#include "../../usb_input.h"
#include <Arduino.h>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_littlefs.h>
#include <esp_random.h>
#include <esp_vfs_fat.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef FRESLEST_INTERNAL_ROOT
#define FRESLEST_INTERNAL_ROOT "/littlefs"
#endif

namespace {
using namespace party;
// Keep the former signing key for already installed, read-only cards.
constexpr char previousKey[]="MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEQBHDmuceMytFchUxoDaPiYv/icEruJsz23ZYC8SEXazkaHLClZ08enwdQ1tJeSNqOW9Duz+dBp3dZEK+Pm5k1g==";
Publisher owners[4]{};
FreStoreTrust central{CONFIG_FRES3PARTY_ORIGIN,CONFIG_FRES3PARTY_PUBLIC_KEY};
FreStoreTrust oldTrust{};
Item *published = nullptr;
unsigned registered = 0;
portMUX_TYPE registryLock = portMUX_INITIALIZER_UNLOCKED;
std::atomic<uint32_t> generation{0};
std::atomic_flag installing = ATOMIC_FLAG_INIT;
const char *root(unsigned v) {
    return storage::path(v);
}
bool present(unsigned v) {
    return (v == Internal && esp_littlefs_mounted("spiffs")) || (v == Sd && freslestSdMounted()) ||
           (v == Usb && usbInputHostMode() && usbStorageInfo().state == UsbStorageState::Ready);
}
PartyVolume volumeUnlocked(unsigned v) {
    PartyVolume result{};
    if (!present(v)) return result;
    result.mounted=true;
    result.readOnly=v==Sd?freslestSdReadOnly():v==Usb && usbStorageInfo().readOnly;
    if (v == Internal) {
        size_t total=0, used=0;
        if (esp_littlefs_info("spiffs",&total,&used)==ESP_OK && used<=total)
            result={total,total-used,true};
    } else {
        uint64_t total=0,available=0;
        storage::FatLifecycle lifecycle; // Protect IDF's global VFS context lookup.
        if(esp_vfs_fat_info(root(v),&total,&available)==ESP_OK && available<=total){
            result.total=total;result.free=available;
        }
    }
    return result;
}
struct Disk {
    unsigned v; bool ok;
    explicit Disk(unsigned index):v(index),ok(index==Sd ? freslestSdAcquire() :
        present(index) && (index!=Usb || usbStorageLock())) {}
    ~Disk(){
        if(ok && v==Usb)usbStorageUnlock();
        if(ok && v==Sd)freslestSdRelease();
    }
};
// f_getfree may scan a large FAT. Populate capacity only in a worker;
// never keep the registry critical section across a filesystem call.
PartyVolume capacity[Volumes]{};
uint64_t capacityId[Volumes]{};
PartyVolume measure(unsigned v){
    uint64_t id=storage::generation(v);
    auto value=volumeUnlocked(v);
    portENTER_CRITICAL(&registryLock);
    capacityId[v]=id;capacity[v]=value;
    portEXIT_CRITICAL(&registryLock);
    return value;
}
bool makeDir(const char *p) { return mkdir(p,0777)==0 || errno==EEXIST; }
bool eraseFile(const char *p) { return unlink(p)==0 || errno==ENOENT; }
bool finish(FILE *f,bool ok) {
    if (!f) return false;
    if (ok) ok=fflush(f)==0 && fsync(fileno(f))==0;
    return fclose(f)==0 && ok;
}
void directory(char (&out)[70], unsigned v, unsigned owner, bool legacy=false) {
    snprintf(out,sizeof(out),"%s/FRESTORE%s%s",root(v),legacy ? "" : "/",legacy ? "" : owners[owner].fingerprint);
}
void path(char (&out)[112],const char *dir,const char *id,char slot,bool asset=false) {
    snprintf(out,sizeof(out),"%s/%s.%c%s",dir,id,slot,asset?".dat":"");
}
bool readSlot(const char *dir,const char *id,char slot,unsigned owner,frestore::Card &card,char *buf) {
    char name[112]; path(name,dir,id,slot);
    FILE *f=fopen(name,"rb"); if (!f) return false;
    size_t n=fread(buf,1,frestore::PackageBytes,f);
    bool ok=!ferror(f) && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if (!ok || !frestore::parseCard(buf,n,owners[owner].key,card) || strcmp(id,card.id)) return false;
    if (!card.assetSize) return true;
    struct stat st{};
    path(name,dir,id,slot,true);
    return stat(name,&st)==0 && S_ISREG(st.st_mode) && static_cast<uint64_t>(st.st_size)==card.assetSize;
}
char newest(const char *dir,const char *id,unsigned owner,frestore::Card &card,char *buf) {
    frestore::Card other{};
    bool a=readSlot(dir,id,'a',owner,card,buf), b=readSlot(dir,id,'b',owner,other,buf);
    if(b && (!a || other.version>card.version)) {card=other;return 'b';}
    return a?'a':0;
}
struct Scan {
    Item *items=nullptr; unsigned count=0, cap=0;
    bool add(const Item &item) {
        if (count==cap) {
            if(cap>SIZE_MAX/(2*sizeof(Item)))return false;
            unsigned next=cap?cap*2:16;
            auto *p=static_cast<Item*>(heap_caps_realloc(items,sizeof(Item)*next,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
            if (!p) return false;
            items=p;cap=next;
        }
        items[count++]=item;return true;
    }
    ~Scan(){free(items);}
};
bool scanDir(Scan &list, unsigned v,unsigned owner,bool legacy,char *buf) {
    char dir[70];directory(dir,v,owner,legacy);
    DIR *d=opendir(dir);if (!d) return errno==ENOENT || errno==ENOTDIR;
    bool ok=true;
    uint64_t media=mediaIdentity(v,false);
    while (const dirent *entry=readdir(d)) {
        size_t len=strlen(entry->d_name);
        if (len<3 || len>26 || entry->d_name[len-2]!='.') continue;
        char slot=tolower((unsigned char)entry->d_name[len-1]);
        if(slot!='a' && slot!='b') continue;
        char id[25]{};
        for(size_t i=0;i<len-2;++i) id[i]=tolower((unsigned char)entry->d_name[i]);
        if(!frestore::validId(id)) continue;
        frestore::Card card{};
        if(newest(dir,id,owner,card,buf)!=slot) continue;
        Item item{};item.where={static_cast<uint8_t>(v),static_cast<uint8_t>(owner),legacy,media,{},card.version};
        strcpy(item.where.id,id);strcpy(item.name,card.name);item.category=card.category;
        if(!list.add(item)){ok=false;break;}
        vTaskDelay(1);
    }
    closedir(d);return ok;
}
constexpr unsigned LocalOwner=4;
void localPath(char (&dst)[96],unsigned v,const char *id){
    snprintf(dst,sizeof(dst),"%s/FPM/%s.fpm",root(v),id);
}
bool scanLocal(Scan &scan,unsigned v){
    char dir[70];snprintf(dir,sizeof(dir),"%s/FPM",root(v));
    DIR *d=opendir(dir);
    if(!d)return errno==ENOENT || errno==ENOTDIR;
    auto *p=new(std::nothrow) fpm::Program;
    bool ok=p!=nullptr;
    unsigned visited=0;
    auto media=mediaIdentity(v,false);
    while(ok){
        errno=0;
        auto *e=readdir(d);
        if(!e){if(errno)ok=false;break;}
        if(++visited%16==0)vTaskDelay(1);
        if(!fpm::packageName(e->d_name) || strlen(e->d_name)>28)continue;
        char file[96];snprintf(file,sizeof(file),"%s/FPM/%.28s",root(v),e->d_name);
        errno=0;
        if(!fpm2::readLocal(*p,file)){
            if(errno==ENOMEM || errno==EIO){ok=false;break;}
            continue;
        }
        localPath(file,v,p->id());
        if(strcasecmp(strrchr(file,'/')+1,e->d_name))continue;
        Item item{};
        item.where={uint8_t(v),LocalOwner,false,media,{},p->version()};
        strcpy(item.where.id,p->id());
        snprintf(item.name,sizeof(item.name),"[Local] %.26s",p->name());
        item.category=p->data[9]-1;ok=scan.add(item);
    }
    delete p;closedir(d);return ok;
}
bool matchesMedia(const Location &item) {
    if(item.volume==Sd)return freslestSdVerify(item.media);
    return present(item.volume) && (item.volume==Internal || mediaIdentity(item.volume,false)==item.media);
}
}
uint64_t fres3LockedFree(unsigned index){
    return measure(index).free;
}
PartyVolume fres3Snapshot(unsigned index){
    if(index>=party::Volumes || !present(index))return {};
    uint64_t id=storage::generation(index);
    portENTER_CRITICAL(&registryLock);
    auto result=capacityId[index]==id?capacity[index]:PartyVolume{};
    portEXIT_CRITICAL(&registryLock);
    result.mounted=true;result.readOnly=index==Sd?freslestSdReadOnly():index==Usb && usbStorageInfo().readOnly;
    return result;
}
PartyVolume fres3Volume(unsigned index) {
    if(index>=party::Volumes) return {};
    Disk lock(index);
    if(lock.ok)return measure(index);
    // A background CID probe temporarily excludes leases, not the mounted drive.
    return {0,0,present(index),index==Sd?freslestSdReadOnly():index==Usb && usbStorageInfo().readOnly};
}
namespace party {
static bool validServer(const FreStoreTrust &server){
    char fingerprint[17];
    return !server.origin[sizeof(server.origin)-1] && !server.key[sizeof(server.key)-1] &&
           validStoreOrigin(server.origin) && frestore::fingerprint(server.key,fingerprint);
}
bool saveServer(const FreStoreTrust &server){
    nvs_handle_t n;
    if(!validServer(server) || nvs_open("fl_store",NVS_READWRITE,&n)!=ESP_OK)return false;
    const bool saved=nvs_set_blob(n,"f3_store_v1",&server,sizeof(server))==ESP_OK && nvs_commit(n)==ESP_OK;
    nvs_close(n);
    return saved;
}
const char *centralOrigin(){loadPublishers();return central.origin;}
void loadPublishers(){
    static const bool loaded=[](){
        frestoreReadTrust(oldTrust);
        nvs_handle_t n;
        if(nvs_open("fl_store",NVS_READONLY,&n)==ESP_OK){
            FreStoreTrust saved{};
            size_t len=sizeof(saved);
            if(nvs_get_blob(n,"f3_store_v1",&saved,&len)==ESP_OK && len==sizeof(saved) && validServer(saved))
                central=saved;
            nvs_close(n);
        }
        const char *keys[]={central.key,oldTrust.key,FreStoreStarter.key,previousKey};
        for(unsigned i=0;i<4;++i) {
            owners[i].key=keys[i];
            if(!frestore::fingerprint(keys[i],owners[i].fingerprint)) owners[i].fingerprint[0]=0;
        }
        return true;
    }();
    (void)loaded;
}
const Publisher &publisher(unsigned which){loadPublishers();return owners[which];}
bool isConfigured(){return !strncmp(centralOrigin(),"https://",8) && centralOrigin()[8] && publisher(0).fingerprint[0];}
uint32_t registryGeneration(){return generation.load();}
Plan currentPlan(uint32_t card,uint32_t asset,unsigned mask) {
    PartyVolume vol[Volumes];for(unsigned i=0;i<Volumes;++i) vol[i]=fres3Volume(i);
    return plan(card,asset,mask,vol,!usbInputHostMode());
}
uint64_t mediaIdentity(unsigned v,bool create) {
    if(v==Internal) return 1;
    if(v==Sd) return freslestSdIdentity();
    char marker[80];snprintf(marker,sizeof(marker),"%s/FRESTORE/F3VOL.ID",root(v));
    uint64_t id=0;
    if(FILE *f=fopen(marker,"rb")) {
        bool ok=fread(&id,1,sizeof(id),f)==sizeof(id) && fgetc(f)==EOF && !ferror(f);
        fclose(f);return ok?id:0;
    }
    if(errno!=ENOENT)return 0;
    if(!create)return (uint64_t(usbStorageInfo().revision)<<32) | 1;
    int fd=open(marker,O_CREAT|O_EXCL|O_WRONLY,0600);
    if(fd<0) return 0;
    esp_fill_random(&id,sizeof(id));if(!id) id=2;
    bool ok=write(fd,&id,sizeof(id))==sizeof(id) && fsync(fd)==0;
    ok=close(fd)==0 && ok;
    if(!ok) unlink(marker);
    return ok?id:0;
}
bool scanRegistry() {
    loadPublishers();
    Scan scanned;
    auto *buf=static_cast<char*>(heap_caps_malloc(frestore::PackageBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!buf) return false;
    bool ok=true;
    for(unsigned v=0;v<Volumes && ok;++v){
        Disk disk(v);
        if(!disk.ok){
            // Do not publish a partial registry while a mounted drive is busy.
            if(present(v))ok=false;
            continue;
        }
        measure(v);
        ok=scanLocal(scanned,v);
        for(unsigned i=0;i<4 && ok;++i){
            if(!owners[i].fingerprint[0])continue;
            bool duplicate=false;
            for(unsigned j=0;j<i;++j) if(!strcmp(owners[j].fingerprint,owners[i].fingerprint))duplicate=true;
            if(!duplicate) ok=scanDir(scanned,v,i,false,buf);
            if(ok && i==1 && v!=Internal) ok=scanDir(scanned,v,i,true,buf);
        }
    }
    free(buf);
    if(!ok) return false;
    portENTER_CRITICAL(&registryLock);
    std::swap(scanned.items,published); registered=scanned.count;
    portEXIT_CRITICAL(&registryLock);
    ++generation;return true;
}
unsigned registryPage(bool games,unsigned offset,Item *out,unsigned capacity) {
    unsigned n=0;
    portENTER_CRITICAL(&registryLock);
    for(unsigned i=games?0:offset;i<registered && n<capacity;++i) {
        if(games && published[i].category!=frestore::Games)continue;
        if(games && offset) --offset;else out[n++]=published[i];
    }
    portEXIT_CRITICAL(&registryLock);
    return n;
}
unsigned volumePage(unsigned volume,unsigned offset,Item *out,unsigned capacity) {
    unsigned n=0;
    portENTER_CRITICAL(&registryLock);
    for(unsigned i=0;i<registered && n<capacity;++i) {
        if(published[i].where.volume!=volume)continue;
        if(offset) --offset;else out[n++]=published[i];
    }
    portEXIT_CRITICAL(&registryLock);
    return n;
}
bool findInstalled(const char *id, Item &out,int volume) {
    bool found=false;
    portENTER_CRITICAL(&registryLock);
    for(unsigned i=0;i<registered;++i) {
        const auto &item=published[i];const auto &where=item.where;
        if(strcmp(where.id,id) || (volume>=0 && where.volume!=volume))continue;
        if(!found || where.owner<out.where.owner || (where.owner==out.where.owner && where.version>out.where.version)){
            out=item;found=true;
        }
    }
    portEXIT_CRITICAL(&registryLock);return found;
}
bool readInstalled(const Location &where,frestore::Card &out) {
    Disk disk(where.volume);
    fpm::store.release();
    if(!disk.ok || !matchesMedia(where)) return false;
    if(where.owner==LocalOwner){
        char file[96];localPath(file,where.volume,where.id);
        auto &p=fpm::store.image;
        return fpm::store.read(file) && !strcmp(p.id(),where.id) && p.version()==where.version;
    }
    char dir[70];directory(dir,where.volume,where.owner,where.legacy);
    auto *buf=static_cast<char*>(malloc(frestore::PackageBytes));if(!buf)return false;
    char slot=newest(dir,where.id,where.owner,out,buf);free(buf);
    if(!slot || out.version!=where.version)return false;
    if(out.count && !strcmp(out.lines[0],"FPM1 / Freslest VM")){
        char file[112];path(file,dir,where.id,slot,true);
        auto &p=fpm::store.image;
        return p.read(file) && p.size==out.assetSize && !strcmp(p.id(),out.id) &&
            p.version()==out.version && !strcmp(p.name(),out.name) &&
            fpm::matchesHash(p.data,p.size,out.assetDigest);
    }
    return true;
}
bool removeInstalled(const Location &where) {
    Disk disk(where.volume);
    if(!disk.ok || (where.volume==Sd && freslestSdReadOnly()) || !matchesMedia(where))return false;
    if(where.owner==LocalOwner){
        char file[96];localPath(file,where.volume,where.id);
        auto *p=new(std::nothrow) fpm::Program;
        bool ok=p && fpm2::readLocal(*p,file) && !strcmp(p->id(),where.id) && p->version()==where.version && eraseFile(file);
        delete p;return ok;
    }
    char dir[70];directory(dir,where.volume,where.owner,where.legacy);
    auto *buf=static_cast<char*>(malloc(frestore::PackageBytes));if(!buf)return false;
    frestore::Card card{};
    char slot=newest(dir,where.id,where.owner,card,buf);free(buf);
    if(!slot || card.version!=where.version)return false;
    for(char s:{'t',slot=='a'?'b':'a',slot}){
        char p[112];path(p,dir,where.id,s);if(!eraseFile(p))return false;
        path(p,dir,where.id,s,true);if(!eraseFile(p))return false;
    }
    return true;
}
const char *Install::fail(const char *reason){cancel();return reason;}
const char *Install::begin(unsigned volume,const char *envelope,size_t size,const char *id,
                           uint32_t version,uint32_t assetBytes,uint64_t expectedMount) {
    if(staged || volume>=Volumes || !frestore::validId(id) || !size || size>frestore::PackageBytes)
        return "Invalid installation request.";
    if(!publisher(0).fingerprint[0] || !frestore::parseCard(envelope,size,publisher(0).key,card)
        || strcmp(card.id,id) || card.version!=version || card.assetSize!=assetBytes)
        return "Invalid signed package or identity.";
    if(frestore::newerOsVersion(card.minimumOs,esp_app_get_description()->version))
        return "A newer Freslest OS is required.";
    auto choice=currentPlan(size,assetBytes,card.targetMask);
    if(!(choice.enabled & (1u<<volume)))return "Selected storage is unavailable, incompatible or full.";
    if(installing.test_and_set())return "Another installation is active.";
    staged=true;target=volume;
    if(volume==Usb && !(locked=usbStorageLock()))return fail("USB Storage is busy.");
    if(volume==Sd && !(locked=freslestSdAcquire()))return fail("SD Card is unavailable.");
    // A package can take minutes to download. Bind the user selection before
    // touching even the staging directory of a replacement medium.
    if(!expectedMount || storage::generation(volume)!=expectedMount)return fail("Storage changed. Select again.");
    char dir[70],base[70];directory(dir,volume,0);directory(base,volume,0,true);
    if(!present(volume) || (volume==Sd && (freslestSdReadOnly() || !freslestSdVerify(freslestSdIdentity()))) ||
       !makeDir(base) || !makeDir(dir) || !(media=mediaIdentity(volume,true)))
        return fail("Cannot access the selected volume.");
    char *buf=static_cast<char*>(malloc(frestore::PackageBytes));
    if(!buf)return fail("Not enough memory.");
    frestore::Card previous{};
    char slot=newest(dir,id,0,previous,buf);free(buf);
    if(slot && previous.version>=version)return fail("This version or a newer version is already installed.");
    slot=slot=='a'?'b':'a';
    path(pending,dir,id,'t');path(pendingAsset,dir,id,'t',true);
    path(finalCard,dir,id,slot);path(finalAsset,dir,id,slot,true);
    if(!eraseFile(pending) || !eraseFile(pendingAsset) || !eraseFile(finalCard) || !eraseFile(finalAsset))
        return fail("Cannot prepare the inactive installation slot.");
    auto space=volumeUnlocked(volume);
    if(!space.mounted || space.readOnly || space.free<choice.required[volume])return fail("Not enough free space.");
    FILE *f=fopen(pending,"wb");
    if(!f || !finish(f,fwrite(envelope,1,size,f)==size))return fail("Cannot stage the signed card.");
    if(assetBytes){
        asset=fopen(pendingAsset,"wb");
        if(!asset)return fail("Cannot stage the application asset.");
        setvbuf(asset,nullptr,_IONBF,0);
        mbedtls_sha256_init(&sha);hashReady=true;
        if(mbedtls_sha256_starts(&sha,0))return fail("Cannot initialize package verification.");
    }
    written=0;return nullptr;
}
const char *Install::append(const uint8_t *bytes,size_t n) {
    if(!staged || !asset || !present(target) || (target==Sd && !freslestSdVerify(media)) || n>card.assetSize-written ||
       fwrite(bytes,1,n,asset)!=n || mbedtls_sha256_update(&sha,bytes,n)!=0)
        return fail("Asset write failed or storage was removed.");
    written+=n;return nullptr;
}
const char *Install::commit(){
    if(!staged || !present(target) || (target==Sd && !freslestSdVerify(media)) || mediaIdentity(target,false)!=media || written!=card.assetSize)
        return fail("Transfer incomplete or storage changed.");
    const bool vm=card.count && !strcmp(card.lines[0],"FPM1 / Freslest VM");
    if(vm && (!asset || written>fpm::Limit))return fail("Missing or oversized FPM application.");
    if(asset) {
        uint8_t digest[32];
        bool valid=mbedtls_sha256_finish(&sha,digest)==0 && !memcmp(card.assetDigest,digest,32);
        bool saved=finish(asset,valid);asset=nullptr;
        if(saved && vm){
            auto *app=new(std::nothrow) fpm::Program;
            saved=app && app->read(pendingAsset) && !strcmp(app->id(),card.id) &&
                  !strcmp(app->name(),card.name) && app->version()==card.version &&
                  fpm::matchesHash(app->data,app->size,card.assetDigest);
            delete app;
        }
        if(!saved || rename(pendingAsset,finalAsset)!=0)return fail("Asset verification or commit failed.");
    }
    if(rename(pending,finalCard)!=0) {
        if(card.assetSize)eraseFile(finalAsset);
        return fail("Cannot commit the signed card.");
    }
    cancel();++generation;return nullptr;
}
void Install::cancel() {
    if(asset){fclose(asset);asset=nullptr;}
    if(hashReady){mbedtls_sha256_free(&sha);hashReady=false;}
    if(staged && media && present(target) && (target!=Sd || freslestSdVerify(media)) && mediaIdentity(target,false)==media){
        if(pending[0])eraseFile(pending);
        if(pendingAsset[0])eraseFile(pendingAsset);
    }
    if(locked){
        if(target==Sd)freslestSdRelease();else usbStorageUnlock();
        locked=false;
    }
    if(staged){staged=false;installing.clear();}
    pending[0]=pendingAsset[0]=0;media=0;written=0;
}
}

// Local developer installs have a separate directory and never replace signed entries.
const char *fpm::install(unsigned volume,const Program &p,const uint8_t *native,uint64_t expected){
    if(volume>=party::Volumes || (native ? (!volume || !fpm2::valid(native,p.size) ||
       memcmp(native,p.data,256)) : !p.valid()))return "Invalid package";
    auto bytes=native?native:p.data;
    if(installing.test_and_set())return "Another install is busy";
    struct Unlock { ~Unlock(){ installing.clear(); } } unlock;
    Disk lock(volume);
    if(!lock.ok)return "Storage unavailable";
    auto space=volumeUnlocked(volume);
    if(!space.mounted || space.readOnly || space.free<uint64_t(p.size)+(volume?98304:8192))return "Storage full or offline";
    const auto id=party::mediaIdentity(volume,false);
    auto current=[&](){return present(volume) && (volume==party::Sd?freslestSdVerify(id):party::mediaIdentity(volume,false)==id);};
    // Bind the choice shown in Files to this mount before creating anything.
    if(!id || !current() || (expected && expected!=(volume==party::Usb?
        uint64_t(usbStorageInfo().revision):id)))return "Storage changed";
    char dir[70],file[96],temp[96];
    snprintf(dir,sizeof(dir),"%s/FPM",root(volume));
    if(!makeDir(dir))return "Cannot create FPM folder";
    localPath(file,volume,p.id());
    struct stat st{};
    if(!stat(file,&st) || errno!=ENOENT)return "Already installed. Remove first.";
    snprintf(temp,sizeof(temp),"%s/.install.tmp",dir);
    int fd=open(temp,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return "Check FPM/.install.tmp and free space";
    FILE *f=fdopen(fd,"wb");
    if(!f)close(fd);
    bool written=f!=nullptr;
    for(size_t offset=0;written && offset<p.size;){
        const size_t n=p.size-offset>16384?16384:p.size-offset;
        written=current() && fwrite(bytes+offset,1,n,f)==n;
        offset+=n;
        if(offset<p.size)vTaskDelay(1);
    }
    if(!f || !finish(f,written)){
        if(current())eraseFile(temp);
        return "Cannot write package";
    }
    auto *check=new(std::nothrow) Program;
    uint8_t *readback=nullptr;
    bool ok=check && fpm2::readLocal(*check,temp,&readback) && check->size==p.size &&
            !memcmp(readback?readback:check->data,bytes,p.size);
    free(readback);
    delete check;
    if(!current())return "Storage changed";
    if(!ok || rename(temp,file)){eraseFile(temp);return "Installation failed";}
    ++generation;
    return "Installed. Open Installed Apps.";
}
