"""Compile and exercise the real Fres3Party confirmation path with simulated buttons."""
from pathlib import Path
import subprocess
import tempfile

SOURCE = Path(__file__).resolve().parents[1] / "OS/freslest/src/freslest"


def test_pairing():
    cpp = (SOURCE / "frestore.cpp").read_text()
    start = cpp.index("bool party::proposeServer")
    propose = cpp[start:cpp.index("bool partyLocalBusy", start)]
    start = cpp.index("    if(view==View::Trust){", cpp.index("void frestoreLoop()"))
    confirm = cpp[start:cpp.index("    if(back){", start)]
    trust = next(line for line in (SOURCE / "frestore.h").read_text().splitlines()
                 if line.startswith("struct FreStoreTrust "))
    harness = r"""
#include "party_origin.h"
#include <cassert>
#include <cstdint>
#include <string>
@TRUST@
enum class View {Usb, List, Trust};
enum class Job {Idle, Scan};
enum {BTN_OK, APP_FRESTORE, LOW=0};
int app=APP_FRESTORE;
View view=View::Usb;
Job job=Job::Idle;
bool physical=false, viewer=true, dirty=false, writable=true;
FreStoreTrust candidate{}, saved{};
char candidateId[17];
uint32_t proposedAt=0, now=0;
int writes=0, boots=0;
const char *message="";
bool usbInputViewerMode() {return viewer;}
uint32_t millis() {return now;}
int digitalRead(int pin) {assert(pin==BTN_OK);return physical?LOW:1;}
struct {void restart(){boots++;}} ESP;
void draw() {dirty=false;}
namespace frestore {
    bool fingerprint(const char *key,char *) {return !strcmp(key,"test-key");}
}
namespace party {
    bool proposeServer(const char *,const char *);
    bool saveServer(const FreStoreTrust &proposal) {
        if(!writable)return false;
        saved=proposal; ++writes; return true;
    }
}
@PROPOSE@
void step(bool ok,bool back=false) {
@CONFIRM@
}
int main() {
    using party::validStoreOrigin;
    using party::proposeServer;
    const char *host="https://app.example.org:8443", *key="test-key";
    assert(validStoreOrigin(host) && validStoreOrigin("USB"));
    assert(validStoreOrigin("https://a-b.test:65535"));
    assert(!validStoreOrigin(nullptr));
    for(const char *s:{"", "USB ", "https://", "http://store.test", "https://a.test/",
                       "https://a.test?x", "https://a.test#path", "https://user@a.test",
                       "https://a..test", "https://-a.test", "https://a-.test",
                       "https://a.test:0", "https://a.test:65536", "https://a.test:",
                       "https://a.test:12p", "https://a.test\n"})
        assert(!validStoreOrigin(s));
    assert(!validStoreOrigin(("https://"+std::string(64,'a')+".org").c_str()));
    assert(!validStoreOrigin(("https://"+std::string(60,'a')+"."+std::string(55,'b')).c_str()));
    assert(!proposeServer(host,"bad-key"));
    assert(!proposeServer("http://a.test",key));
    app=-1; assert(!proposeServer(host,key)); app=APP_FRESTORE;
    view=View::List; assert(!proposeServer(host,key)); view=View::Usb;
    viewer=false; assert(!proposeServer(host,key)); viewer=true;
    job=Job::Scan; assert(!proposeServer(host,key)); job=Job::Idle;
    assert(proposeServer(host,key));
    assert(!proposeServer("USB",key));
    physical=true; now=999; step(true);
    physical=false; now=1000; step(true);
    assert(view==View::Trust && writes==0 && boots==0);
    physical=true; step(true,true);
    assert(view==View::Usb && writes==0 && boots==0);
    assert(proposeServer(host,key)); now+=60001; step(true);
    assert(view==View::Usb && writes==0 && boots==0);
    writable=false; assert(proposeServer(host,key)); now+=1000; step(true);
    assert(view==View::Usb && writes==0 && boots==0);
    writable=true; now=UINT32_MAX-400; assert(proposeServer(host,key));
    now+=1000; step(false); assert(writes==0); step(true);
    assert(writes==1 && boots==1 && !strcmp(host,saved.origin) && !strcmp(key,saved.key));
    view=View::Usb; assert(proposeServer("USB",key)); now+=60000; step(true);
    assert(writes==2 && boots==2 && !strcmp(saved.origin,"USB"));
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "pairing"
        code = harness.replace("@PROPOSE@", propose).replace("@CONFIRM@", confirm).replace("@TRUST@", trust)
        subprocess.run(["g++", "-std=c++17", "-Wall", "-Werror", "-I", str(SOURCE),
                        "-x", "c++", "-", "-o", str(binary)], text=True, input=code, check=True)
        subprocess.run([binary], check=True)


if __name__ == "__main__":
    test_pairing()
    print("Fres3Party pairing OK")
