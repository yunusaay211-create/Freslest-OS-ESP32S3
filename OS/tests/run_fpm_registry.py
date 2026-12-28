"""Install a real FPM CLI counter and exercise directory scaling on an isolated host volume."""
from pathlib import Path
import argparse,subprocess,tempfile
base=Path(__file__).resolve().parent
app=base.parent/'freslest/src/freslest'
src=(app/'party_storage.cpp').read_text()
hdr=(app/'party_storage.h').read_text()
panel=(app/'fpm_panel.cpp').read_text()
def cut(start,end,text=src):
    a=text.index(start)
    return text[a:text.index(end,a)]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('counter',type=Path,help='MyCounter.fpm from fpm init MyCounter --lang cpp --counter')
parser.add_argument('--native',type=Path,help='Optional FPM2 input, never executed')
args=parser.parse_args()
code=r'''
#include "fpm_panel.h"
#include "party_policy.h"
#include "fpm2.h"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <set>
#include <string>
namespace party {
'''+cut('struct Location','const char *centralOrigin',hdr)+r'''
uint64_t mediaIdentity(unsigned,bool){return 1;}
}
using namespace party;
namespace fpm {
Panel store,files;
'''+cut('bool packageName','void Panel::open',panel)+r'''
}
#define portENTER_CRITICAL(...)
#define portEXIT_CRITICAL(...)
static const char *root(unsigned){return "./volume";}
static bool online=true,readOnly=false,limited=false;
static bool present(unsigned){return online;}
struct Disk{bool ok;explicit Disk(unsigned i):ok(present(i)){}};
static PartyVolume volumeUnlocked(unsigned){return {2000000,1500000,online,readOnly};}
struct UsbInfo{uint32_t revision;};
static UsbInfo usbStorageInfo(){return {7};}
static bool freslestSdVerify(uint64_t id){return online&&id==1;}
static bool freslestSdReadOnly(){return readOnly;}
static void vTaskDelay(int){}
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
static void *heap_caps_realloc(void *ptr,size_t bytes,int){
    if(limited&&bytes>32*sizeof(Item))return nullptr;
    return realloc(ptr,bytes);
}
static Item *published=nullptr;
static unsigned registered=0;
static std::atomic<uint32_t> generation{0};
static std::atomic_flag installing=ATOMIC_FLAG_INIT;
'''+cut('bool makeDir','void directory(')+cut('struct Scan','bool scanDir')+cut('constexpr unsigned LocalOwner','\n}\nuint64_t fres3LockedFree')+r'''
namespace party {
'''+cut('unsigned registryPage','bool readInstalled')+cut('bool readInstalled','    char dir[70];directory(dir,where.volume')+r'''
    (void)out;return false;
}
'''+cut('bool removeInstalled','    char dir[70];directory(dir,where.volume')+r'''
    return false;
}
}
'''+src[src.index('const char *fpm::install'):] +r'''
static void refresh(){
    Scan scan;
    assert(scanLocal(scan,Sd));
    std::swap(scan.items,published);registered=scan.count;
}
int main(int argc,char **argv){
    namespace fs=std::filesystem;
    fs::create_directories("volume/FPM");
    fpm::Program counter{};
    assert(counter.read(argv[1])&&counter.valid());
    const char *where="volume/FPM/mycounter.fpm";
    std::ofstream("volume/FPM/.install.tmp")<<"busy";
    assert(!strncmp(fpm::install(Sd,counter),"Check",5));
    assert(!fs::exists(where)&&fs::file_size("volume/FPM/.install.tmp")==4);
    fs::remove("volume/FPM/.install.tmp");
    readOnly=true;assert(strstr(fpm::install(Sd,counter),"offline"));
    readOnly=false;assert(!strncmp(fpm::install(Sd,counter),"Installed",9));
    assert(!strncmp(fpm::install(Sd,counter),"Already",7));
    assert(fs::file_size(where)==counter.size);
    refresh();assert(registered==1);
    Item selected{};
    assert(findInstalled("mycounter",selected,Sd));
    frestore::Card card{};assert(readInstalled(selected.where,card));
    auto &p=fpm::store.image;assert(!memcmp(counter.data,p.data,p.size));
    auto &vm=fpm::store.vm;vm.begin();
    int expected[]={0,1,2,1},i=0;
    for(unsigned key:{0,1,1,3}){
        assert(vm.tick(p,0,key)&&vm.state==fpm::Machine::Waiting);
        assert(vm.rows==2&&atoi(vm.lines[1])==expected[i++]);
    }
    printf("PASS FPM1 %zu bytes, install, exact readback, VM output 0 1 2 1\n",p.size);
    online=false;assert(!removeInstalled(selected.where));online=true;
    readOnly=true;assert(!removeInstalled(selected.where));readOnly=false;
    assert(removeInstalled(selected.where)&&!fs::exists(where));
    refresh();assert(!registered);
    if(argc==3){
        auto &panel=fpm::files;
        assert(panel.read(argv[2]) && panel.native && panel.image.size==fs::file_size(argv[2]));
        assert(strstr(fpm::install(Internal,panel.image,panel.native),"Invalid"));
        assert(strstr(fpm::install(Sd,panel.image,panel.native,2),"changed"));
        assert(!strncmp(fpm::install(Sd,panel.image,panel.native,1),"Installed",9));
        refresh();
        assert(registered==1 && findInstalled("cardcraft",selected,Sd));
        assert(readInstalled(selected.where,card) && fpm::store.native && p.size==panel.image.size);
        assert(!memcmp(fpm::store.native,panel.native,p.size));
        printf("PASS FPM2 %zu bytes, verified install and readback without execution\n",size_t(p.size));
        fpm::store.release();panel.release();
        assert(removeInstalled(selected.where));
        refresh();assert(!registered);
    }
    for(unsigned k=0;k<80;k++)std::ofstream("volume/FPM/bad"+std::to_string(k)+".fpm")<<"bad";
    for(unsigned k=0;k<312;k++){
        auto item=counter;
        memset(item.data+16,0,25);snprintf((char*)item.data+16,25,"test-%03u",k);
        if(k%2)item.data[9]=4;
        SHA256(item.data,item.size-32,item.data+item.size-32);
        assert(!strncmp(fpm::install(Sd,item),"Installed",9));
    }
    refresh();assert(registered==312);
    for(bool games:{false,true}){
        std::set<std::string> ids;
        Item page[12];
        for(unsigned offset=0;;offset+=12){
            unsigned n=registryPage(games,offset,page,12);
            for(unsigned k=0;k<n;k++)assert(ids.insert(page[k].where.id).second);
            if(n<12)break;
        }
        assert(ids.size()==(games?156:312));
    }
    limited=true;Scan fail;assert(!scanLocal(fail,Sd));
    assert(registered==312&&findInstalled("test-311",selected,Sd));
    assert(removeInstalled(selected.where));limited=false;refresh();assert(registered==311);
    free(published);
    puts("PASS 312 generated FPM1 fixtures plus 80 invalid files, 26 pages, 156 games, low memory and safe removal");
}
'''
with tempfile.TemporaryDirectory() as name:
    binary=Path(name)/'registry'
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-g','-fno-pie','-no-pie',
        '-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(app),'-x','c++','-',
        str(app/'fpm2_reader.cpp'),'-lcrypto','-o',binary],input=code,text=True,check=True)
    subprocess.run([binary,args.counter.resolve()]+([args.native.resolve()] if args.native else []),cwd=name,check=True)
