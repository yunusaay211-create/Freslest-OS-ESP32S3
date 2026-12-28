"""Drive the real Music Player reader against private folders and a simulated consumer."""
import tempfile,subprocess,wave
from pathlib import Path
base=Path(__file__).resolve().parent
app=base.parent/'freslest/src/freslest'
src=(app/'app_music.cpp').read_text()
cpp=r'''
#include "files_host_platform.h"
#define FRESLEST_FILES_HOST_TEST
#define FRESLEST_INTERNAL_ROOT "./internal"
#include "storage_io.h"
#include "wave_pcm.h"
#define EXT_RAM_BSS_ATTR
#define pdMS_TO_TICKS(t) (t)
#define vTaskDelay testDelay
void testDelay(int);
static unsigned now=0,taken=0;
unsigned millis(){return now;}
namespace movie {struct Audio {};}
'''+src[src.index('struct WaveSource'):src.index('void closeWave()')]+r'''
static unsigned scenario;
void testDelay(int delay){
    now+=delay;
    if(scenario==1){
        if(now==6){if(source.volume==1)testSd=false;else ++hostUsb.revision;}
    }else if(scenario==2)cancelWave=true;
    else taken+=samples.exchange(0);
    assert(now<10000);
}
int main(){
    sdRoot="./sd";hostUsbRoot="./usb";
    for(unsigned v=0;v<3;v++)for(scenario=0;scenario<4;scenario++){
        if(scenario==1&&!v)continue;
        testSd=true;hostUsb.state=UsbStorageState::Ready;hostUsb.revision++;
        now=taken=0;samples=0;workerError=nullptr;workerDone=false;cancelWave=false;
        source.volume=v;source.generation=storage::generation(v);
        snprintf(source.name,sizeof(source.name),"%s/sample.WAV",storage::path(v));
        if(scenario==3&&v)source.generation++;
        waveReader(nullptr);
        assert(workerDone&&!usbLocks);
        if(!scenario || (scenario==3&&!v))assert(!workerError&&taken==24000);
        else if(scenario==2)assert(!workerError&&cancelWave);
        else assert(workerError);
    }
    puts("PASS WAV reader Internal, SD and USB, paused removal, stale mount, cancellation and closed leases");
}
'''
with tempfile.TemporaryDirectory() as td:
    work=Path(td)
    binary=work/'reader'
    for volume in ['internal','sd','usb']:
        (work/volume).mkdir()
        with wave.open(str(work/volume/'sample.WAV'),'wb') as f:
            f.setparams((2,2,44100,44100,'NONE',''))
            f.writeframes(bytes(44100*4))
    subprocess.run(['g++','-std=c++17','-pthread','-fsanitize=address,undefined','-I'+str(app),'-I'+str(base/'stubs'),'-x','c++','-','-o',binary],input=cpp,text=True,check=True)
    subprocess.run([binary],cwd=work,check=True)
