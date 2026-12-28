#include "party_link.h"
#include "party_storage.h"
#include "storage_io.h"
#include <Arduino.h>
#include <esp_app_desc.h>
#include <esp_attr.h>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <mbedtls/sha256.h>

namespace {
using namespace party;
struct Session {
    bool running=false;
    unsigned volume=0;
    uint64_t generation=0;
    uint32_t size=0,asset=0,version=0,offset=0,last=0;
    char id[25]{};
    uint8_t digest[32]{};
};
Session session;
EXT_RAM_BSS_ATTR char envelope[frestore::PackageBytes];
EXT_RAM_BSS_ATTR Install transaction;
void stop(){transaction.cancel();session.running=false;}
bool integer(const char *s,uint32_t &n){
    if(!s || !*s)return false;
    uint64_t v=0;
    for(;*s;++s){if(*s<'0'||*s>'9')return false;v=v*10+*s-'0';if(v>UINT32_MAX)return false;}
    n=v;return true;
}
int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
bool decode(const char *s,uint8_t *out,size_t n){
    if(!s || strlen(s)!=n*2)return false;
    for(size_t i=0;i<n;++i){int a=digit(s[i*2]),b=digit(s[i*2+1]);if(a<0||b<0)return false;out[i]=(a<<4)|b;}
    return true;
}
uint32_t crc(const uint8_t *p,size_t n){
    uint32_t value=0xffffffffu;
    while(n--){value^=*p++;for(int i=0;i<8;++i)value=(value>>1)^((0u-(value&1u))&0xedb88320u);}
    return ~value;
}
const char *block(uint32_t offset,const uint8_t *data,unsigned n){
    if(!session.running || offset!=session.offset || !n ||
       uint64_t(n)>uint64_t(session.size)+session.asset-offset)return "Unexpected block or offset.";
    if(session.offset<session.size){
        unsigned part=std::min<uint32_t>(session.size-session.offset,n);
        memcpy(envelope+session.offset,data,part);session.offset+=part;n-=part;data+=part;
        if(session.offset==session.size){
            uint8_t digest[32];
            if(mbedtls_sha256((const uint8_t*)envelope,session.size,digest,0) || memcmp(digest,session.digest,32))
                return "Signed card checksum failed.";
            auto error=transaction.begin(session.volume,envelope,session.size,session.id,session.version,session.asset,session.generation);
            if(error)return error;
        }
    }
    if(n){const char *error=transaction.append(data,n);if(error)return error;session.offset+=n;}
    return nullptr;
}
}
bool partyLinkBusy(){return session.running;}
unsigned partyLinkProgress(){return !session.running?0:(uint64_t)session.offset*100/(session.size+session.asset);}
void partyLinkPoll(bool connected){
    if(session.running && (!connected || millis()-session.last>25000)){stop();partyRefreshRegistry();}
}
void partyLinkCommand(const char *line,char *reply,size_t capacity){
    auto ok=[&](const char *fmt,auto... args){snprintf(reply,capacity,"F3 OK ");size_t n=strlen(reply);
        snprintf(reply+n,capacity-n,fmt,args...);strlcat(reply,"\n",capacity);};
    auto err=[&](const char *s){snprintf(reply,capacity,"F3 ERR %s\n",s);};
    if(!line || strlen(line)>=470){err("Invalid frame.");return;}
    char text[470];strcpy(text,line);char *ctx=nullptr;
    char *args[10]{};unsigned argc=0;
    for(char *a=strtok_r(text," ",&ctx);a;a=strtok_r(nullptr," ",&ctx)){
        if(argc==10){err("Too many arguments.");return;}args[argc++]=a;
    }
    if(argc<2 || strcmp(args[0],"F3")){err("Invalid command.");return;}
    auto op=[&](const char *s,unsigned n){return argc==n && !strcmp(args[1],s);};
    if(op("HELLO",2)){
        PartyVolume v[3]={fres3Volume(0),fres3Volume(1),{}};
        ok("{\"protocol\":1,\"model\":\"ESP32-S3\",\"os\":\"%s\",\"flash\":%lu,\"psram\":%lu,\"key\":\"%s\",\"volumes\":[[%u,%llu,%llu],[%u,%llu,%llu],[0,0,0]]}",
           esp_app_get_description()->version,(unsigned long)ESP.getFlashChipSize(),(unsigned long)ESP.getPsramSize(),
           publisher(0).fingerprint,(unsigned)v[0].mounted,(unsigned long long)v[0].total,(unsigned long long)v[0].free,
           (unsigned)v[1].mounted,(unsigned long long)v[1].total,(unsigned long long)v[1].free);return;
    }
    if(op("ABORT",2)){stop();ok("{}");return;}
    if(partyLocalBusy()){err("Device is busy. Retry shortly.");return;}
    if(op("STORE",4)){
        if(session.running || !proposeServer(args[2],args[3])){
            err("Open Fres3Party > USB on the card, then check the store address and key.");
        }else ok("{\"pending\":true}");
        return;
    }
    if(op("LIST",3)){
        uint32_t pos;Item item{};
        if(!integer(args[2],pos)){err("Invalid page.");return;}
        if(!registryPage(false,pos,&item,1)){ok("null");return;}
        char safe[70];unsigned k=0;
        for(const char *p=item.name;*p;++p){if(*p=='"' || *p=='\\')safe[k++]='\\';safe[k++]=*p;}safe[k]=0;
        ok("{\"id\":\"%s\",\"name\":\"%s\",\"version\":%lu,\"storage\":%u,\"owner\":%u}",
           item.where.id,safe,(unsigned long)item.where.version,(unsigned)item.where.volume,(unsigned)item.where.owner);return;
    }
    if(op("PLAN",6)){
        uint32_t size,asset,mask;
        if(!integer(args[2],size)||!size||size>frestore::PackageBytes||!integer(args[3],asset)||
           asset>frestore::MaxAssetBytes||!integer(args[4],mask)||!mask||mask>7){err("Invalid manifest.");return;}
        if(frestore::newerOsVersion(args[5],esp_app_get_description()->version)){err("Update Freslest OS first.");return;}
        auto p=currentPlan(size,asset,mask);
        ok("{\"enabled\":%u,\"preferred\":%d,\"required\":[%llu,%llu,%llu]}",p.enabled,p.preferred,
           (unsigned long long)p.required[0],(unsigned long long)p.required[1],(unsigned long long)p.required[2]);return;
    }
    if(op("BEGIN",8)){
        uint32_t volume,size,asset,version;
        if(session.running || !publisher(0).fingerprint[0] || !integer(args[2],volume)||volume>=Usb ||
           !integer(args[3],size)||!size||size>frestore::PackageBytes||!integer(args[4],asset)||asset>frestore::MaxAssetBytes ||
           !frestore::validId(args[5]) || !integer(args[6],version)||!version || !decode(args[7],session.digest,32)){
            err("Invalid target, publisher, or transfer.");return;
        }
        session.generation=storage::generation(volume);
        if(!session.generation){err("Storage unavailable.");return;}
        session.running=true;session.volume=volume;session.size=size;session.asset=asset;session.version=version;
        session.offset=0;session.last=millis();strcpy(session.id,args[5]);ok("0");return;
    }
    if(op("DATA",5)){
        uint32_t offset;uint8_t bytes[192],sum[4];size_t len=strlen(args[4]);
        if(!integer(args[2],offset) || len%2 || !len || len>sizeof(bytes)*2 ||
           !decode(args[3],sum,4) || !decode(args[4],bytes,len/2)){
            err("Invalid block.");return;
        }
        uint32_t expected=uint32_t(sum[0])<<24 | uint32_t(sum[1])<<16 | uint32_t(sum[2])<<8 | sum[3];
        if(expected!=crc(bytes,len/2)){err("Block CRC mismatch.");return;}
        const char *error=block(offset,bytes,len/2);
        if(error){stop();err(error);return;}
        session.last=millis();ok("%lu",(unsigned long)session.offset);return;
    }
    if(op("COMMIT",2)){
        if(!session.running || session.offset!=session.size+session.asset){stop();err("Incomplete package.");return;}
        const char *error=transaction.commit();stop();partyRefreshRegistry();
        if(error)err(error);else ok("{}");return;
    }
    if(op("REMOVE",6)){
        uint32_t v,version,owner;Item item{};
        if(session.running || !integer(args[2],v) || v>=Usb || !frestore::validId(args[3]) ||
           !integer(args[4],version) || !integer(args[5],owner) || !findInstalled(args[3],item,v)
           || item.where.owner!=owner || item.where.version!=version || !removeInstalled(item.where)){
            err("Check the installed application and storage.");return;
        }
        partyRefreshRegistry();ok("{}");return;
    }
    err("Unsupported F3DP command.");
}
