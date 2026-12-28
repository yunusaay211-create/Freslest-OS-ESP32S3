#include "movie_frame.h"
#include "movie.h"
#include "../../gfx.h"
#include "../../input.h"
#include "settings.h"
#include "audio_manager.h"
#include "usb_storage.h"
#include "storage_init.h"
#include <esp_timer.h>
#include <sys/stat.h>
#include <freslest_video.h>
#include "movie_audio.h"
void freslestMovieFastRead();

namespace movie {
// The storage producer owns a slot until ready advances. Reuse requires
// both the PCM reader and the JPEG decoder to have passed the slot.
struct Player {
 Header h{};
 Layout layout{};
 FILE *file=nullptr;
 Audio sound;
 Packet packets[24]{};
 Picture pictures[3]{};
 void *work=nullptr;
 unsigned cap=0;
 Cursor ready{0},fed{0},decoded{0},published{0},released{0};
 std::atomic<bool> stop{false},bad{false},ioDone{true},jpegDone{true};
 bool sd,usb;
 uint32_t revision=0;
 char *prefetch=nullptr;
 uint64_t sdId=0;
 uint64_t readUs=0,decodeUs=0,displayUs=0,bytes=0;
 uint32_t startedAt=0;
 unsigned submitted=0;
 static void reader(void *ctx){
  auto &s=*static_cast<Player*>(ctx);
  if(s.sd)freslestMovieFastRead();
  for(unsigned i=0;i<s.h.frames&&!s.stop;){
   if(i-std::min(s.fed.load(),s.decoded.load())<s.cap){
    auto begin=esp_timer_get_time();
    auto &packet=s.packets[i%s.cap];
    if((s.usb&&usbStorageInfo().revision!=s.revision) || !packet.read(s.file,s.h) ||
       (i+1==s.h.frames && (fgetc(s.file)!=EOF || ferror(s.file)))){
      s.bad=true;break;
    }
    s.bytes+=4+packet.size+2*s.h.samples();
    s.readUs+=esp_timer_get_time()-begin;
    s.ready=++i;
   }
   delay(1);
  }
  s.ioDone=true;
  vTaskDelete(nullptr);
 }
 static void decode(void *ctx){
  auto &s=*static_cast<Player*>(ctx);
  const unsigned step=s.h.samples();
  unsigned out=0;
  for(unsigned i=0;i<s.h.frames&&!s.stop;){
   if(i==s.ready||out-s.released>=3){delay(1);continue;}
   // Drop expired pictures before doing entropy decoding. Never skip PCM.
   if(i==0||i+1==s.h.frames||(i+1)*step>s.sound.pos){
    Picture &pic=s.pictures[out%3];
    pic.pts=i*step;
    auto begin=esp_timer_get_time();
    if(!s.layout.decode(s.h,s.packets[i%s.cap],pic,s.work)){s.bad=true;break;}
    s.decodeUs+=esp_timer_get_time()-begin;
    s.published=++out;
   }
   s.decoded=++i;
   if(!(i&3))delay(1);
  }
  s.jpegDone=true;
  vTaskDelete(nullptr);
 }
 bool start(){
  layout.setup(h,freslest_video_output()==FRESLEST_DISPLAY_VGA,FRESLEST_LCD_WIDTH,FRESLEST_LCD_HEIGHT);
  work=heap_caps_malloc(TJPGD_WORKSPACE_SIZE,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(!work)work=ps_malloc(TJPGD_WORKSPACE_SIZE);
  if(!work)return false;
  for(auto &p:pictures){
   p.pixels=(uint16_t*)ps_calloc(layout.w*layout.h,2);
   if(!p.pixels)return false;
  }
  for(auto &p:packets){
   p.jpeg=(uint8_t*)ps_malloc(h.limit()+2*h.samples());
   if(!p.jpeg)break;
   p.pcm=(int16_t*)(p.jpeg+h.limit());++cap;
  }
  if(cap<3||!sound.begin())return false;
  ioDone=false;
  if(xTaskCreatePinnedToCore(reader,"fsv_read",5120,this,2,nullptr,1)!=pdPASS){
   ioDone=true;return false;
  }
  jpegDone=false;
  if(xTaskCreatePinnedToCore(decode,"fsv_jpeg",4608,this,2,nullptr,0)!=pdPASS){
   jpegDone=true;return false;
  }
  return true;
 }
 const char *run(bool *complete){
  unsigned gain=soundEnabled?std::clamp(soundVolume,0,255):0;
  unsigned next=0,lastInput=0,period=0,shown=0,fps=0,stuck=0;
  bool started=false,paused=false,info=false,redraw=false;
  unsigned lastMedia=millis();
  const unsigned step=h.samples(),prefill=std::min(cap,std::min(unsigned(h.frames),1u+h.fps/2));
  gfxMovie(nullptr,0,0,nullptr);
  while(!bad){
   unsigned now=millis();
   if(now-lastInput>=6){
    lastInput=now;
    inputUpdate(now);audioUpdate(now);
    if(bBack.pressed())return nullptr;
    if(usb&&usbStorageInfo().revision!=revision)return "USB disconnected";
    // Also cover pauses and playback from a full read-ahead buffer.
    if(sd&&now-lastMedia>=1000){
     lastMedia=now;
     if(!freslestSdVerify(sdId))return "SD disconnected";
    }
    if(bOk.pressed()){paused=!paused;sound.playing=started&&!paused;redraw=true;}
    if(bFire.pressed()){info=!info;redraw=true;}
    if(bUp.pressed()||bDown.pressed()){
     gain=std::clamp((int)gain+(bUp.pressed()?16:-16),0,255);
     info=redraw=true;
    }
   }
   unsigned f=fed;
   while(f<ready&&sound.feed(packets[f%cap].pcm,step,gain)){fed=++f;}
   if(!started&&ready>=prefill&&published){
    started=true;period=startedAt=now;sound.playing=!paused;
   }
   if(started&&now-period>=1000){
    fps=(shown*1000+(now-period)/2)/(now-period);period=now;shown=0;
   }
   const unsigned pos=sound.pos,n=published;
   bool due=started&&(!paused||!next)&&next<n&&pictures[next%3].pts<=pos;
   if(due||(redraw&&next)){
    unsigned i=due?next:next-1;
    while(due&&i+1<n&&pictures[(i+1)%3].pts<=pos)++i;
    char line[40];
    if(paused)strcpy(line,"PAUSE");
    else if(info)snprintf(line,sizeof line,"%u/%u FPS  VOL %u",fps,h.fps,gain*100/255);
    auto begin=esp_timer_get_time();
    if(gfxMovie(pictures[i%3].pixels,layout.w,layout.h,paused||info?line:nullptr)){
     displayUs+=esp_timer_get_time()-begin;
     if(due){released=i;next=i+1;++shown;++submitted;}
     redraw=false;stuck=0;
    }else if(!stuck)stuck=now;
    else if(now-stuck>1500)return "Display timeout";
   }
   if(started&&pos>=h.frames*step&&jpegDone&&next>=published){
    if(complete)*complete=true;
    return nullptr;
   }
   delay(1);
  }
  if(usb&&usbStorageInfo().revision!=revision)return "USB disconnected";
  if(sd&&!freslestSdVerify(sdId))return "SD disconnected";
  return "Invalid or incomplete FSV";
 }
 void close(){
  stop=true;sound.playing=false;
  while(!ioDone||!jpegDone)delay(1);
  sound.end();
  if(submitted){
   unsigned elapsed=std::max(1u,unsigned(millis()-startedAt));
   Serial.printf("[MEDIA_IO] FSV %ux%u source=%u frames=%u fps_x100=%u dropped=%u read_KiBs=%u read_us=%llu jpeg_us=%llu display_us=%llu\n",
    h.w,h.h,h.fps,submitted,unsigned(uint64_t(submitted)*100000/elapsed),decoded.load()-submitted,
    readUs?unsigned(bytes*1000000/readUs/1024):0,(unsigned long long)readUs,
    (unsigned long long)decodeUs,(unsigned long long)displayUs);
  }
  if(file)fclose(file);
  free(prefetch);
  for(auto &p:pictures)free(p.pixels);
  for(auto &p:packets)free(p.jpeg);
  free(work);
 }
};
const char *play(const char *path,bool sd,bool usb,uint32_t revision,bool *complete){
 if(complete)*complete=false;
 Player p;
 p.sd=sd;p.usb=usb;p.revision=revision;
 if(sd)p.sdId=freslestSdIdentity();
 p.file=fopen(path,"rb");
 const char *error="Cannot read FSV1";
 struct stat st{};
 if(p.file){
  p.prefetch=(char*)heap_caps_malloc(16384,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(p.prefetch)setvbuf(p.file,p.prefetch,_IOFBF,16384);
 }
 if(p.file && !fstat(fileno(p.file),&st) && st.st_size>0 &&
    fread(&p.h,sizeof p.h,1,p.file)==1 && p.h.fits(st.st_size)){
  audioStop();
  error=p.start()?p.run(complete):"Video memory or timer unavailable";
 }
 p.close();
 return error;
}
}
