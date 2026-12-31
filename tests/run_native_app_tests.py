"""Exercise the FMUI clients, controls, input and game overlays on host canvases."""
from pathlib import Path
import os,subprocess,tempfile
r=Path(__file__).resolve().parents[1];a=r/'OS/freslest/src/freslest'
def fn(s,name):
 start=s.index(name);end=s.index('{',start)+1;depth=1
 while depth:depth+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[start:end]+'\n'
pre=r'''
#include <cassert>
#define EXT_RAM_BSS_ATTR
#include <cstring>
#include <cstdio>
#include <cstdint>
int desktopContentHeight(int h){return h-60;}
#include <ctime>
#include <string>
#include <algorithm>
#include <type_traits>
#include "ui_layout.h"
#include <cstdlib>
#include <cmath>
struct String {std::string s;String(const char*p=""):s(p){}String(std::string p):s(p){}String(char c):s(1,c){}String(int32_t n):s(std::to_string(n)){}
 size_t length()const{return s.size();}const char*c_str()const{return s.c_str();}char operator[](int i)const{return s[i];}
 void setCharAt(int i,char c){s[i]=c;}void remove(size_t at,size_t count=std::string::npos){s.erase(at,count);}
 String substring(int from,int to=-1)const{return String(s.substr(from,to<0?std::string::npos:to-from));}
 String&operator+=(char c){s+=c;return *this;}String operator+(const String&o)const{return String(s+o.s);}String operator+(const char*p)const{return String(s+p);}
};
struct Theme{unsigned bg=0,panel=1,selbg=2,accent=3,dim=4,text=5;};Theme&TH(){static Theme t;return t;}
struct Screen{bool full=false;int imageX=-1,imageY=-1;int w=320,x=0,y=0,size=1;int width(){return w;}int height(){return w==320?240:w==640?480:320;}
 void bounds(int a,int b,int ww,int hh){assert(a>=0&&a+ww<=w&&b>=(full?0:w==320?36:44)&&b+hh<=height()-(full?0:24));}
 void fillScreen(unsigned){}void startWrite(){}void endWrite(){}
 void pushImage(int a,int b,int w,int h,uint16_t*){bounds(a,b,w,h);imageX=a;imageY=b;}void fillRect(int x,int y,int w,int h,unsigned){bounds(x,y,w,h);}
 void fillRoundRect(int x,int y,int w,int h,int,unsigned){bounds(x,y,w,h);}void drawRoundRect(int x,int y,int w,int h,int,unsigned){bounds(x,y,w,h);}
 void drawRect(int x,int y,int w,int h,unsigned){bounds(x,y,w,h);}
 void drawLine(int x,int y,int xx,int yy,unsigned){bounds(std::min(x,xx),std::min(y,yy),abs(xx-x)+1,abs(yy-y)+1);}
 void setTextSize(int n){size=n;}void setTextColor(unsigned,unsigned=0){}void setCursor(int a,int b){x=a;y=b;bounds(x,y,0,size*8);}
 void print(const char*s){x+=strlen(s)*size*6;assert(x<=w);}void print(const String&s){print(s.c_str());}
 template<class T,std::enable_if_t<std::is_arithmetic_v<T>,int> =0>void print(T n){print(std::to_string(n).c_str());}
 template<class...T>void printf(const char*f,T...n){char b[180];snprintf(b,sizeof(b),f,n...);print(b);}
}tft;
void desktopWindowHints(const char*,const char*){}
void drawHeader(const char*){}void drawFooter(const char*,const char*){}void clearBody(){}
struct Button{bool state=false,edge=false,pressedEdge=false;bool down(){return state;}bool pressed(){return edge||pressedEdge;}}bUp,bDown,bLeft,bRight,bOk,bBack,bFire;
struct {int x=0,y=0;bool click=false,left=false,visible=true;}usbPointer;
bool usbInputHit(int x,int y,int w,int h){return usbPointer.click&&usbPointer.x>=x&&usbPointer.x<x+w&&usbPointer.y>=y&&usbPointer.y<y+h;}
template<class T>T constrain(T x,T lo,T hi){return std::max(lo,std::min(hi,x));}
void edges(){bUp=bDown=bLeft=bRight=bOk=bBack=bFire={};usbPointer.click=false;}
unsigned compactRequests=0;void gfxSetCompactUi(bool b){assert(b);compactRequests++;}unsigned usbInputHeld(){return 0;}
uint32_t millis(){return 0;}void usbInputTextMode(bool){}int usbInputCharacter(){return -1;}
void loadNote(){}void saveNote(){}
bool validClock=true,saveClock=true;unsigned syncs=0;
bool rtcGetLocal(tm&t){t={};t.tm_year=126;t.tm_mon=9;t.tm_mday=27;t.tm_hour=23;t.tm_min=59;t.tm_sec=59;return validClock;}
bool rtcSetLocal(int,int,int,int,int,int){return saveClock;}void rtcSyncRequest(){syncs++;}
#define TFT_RED 0xf800
#define TFT_BLACK 0
#define TFT_WHITE 0xffff
#define TFT_DARKGREY 0x7bef
'''
appsource=(a/'apps.cpp').read_text();entry=appsource[appsource.index('void enterApp(AppId next)'):]
expr=entry[entry.index('gfxSetCompactUi(')+len('gfxSetCompactUi('):entry.index(');',entry.index('gfxSetCompactUi('))]
h=(a/'apps.h').read_text();enum=h[h.index('enum AppId'):h.index('};')+2]
pre+=enum+'\nstatic bool nesFullscreen=false;static bool nativeApp(AppId next){return '+expr+';}\n#include "ui_canvas.h"\n'
cases={}
s=(a/'app_calc.cpp').read_text();cases['calc']=(s[s.index('namespace {'):],r'''
int main(){assert(fmui::prepareAtlas());assert(nativeApp(APP_CALC)&&nativeApp(APP_NOTE)&&nativeApp(APP_CLOCK)&&nativeApp(APP_PAINT)&&nativeApp(APP_CAMERA)&&nativeApp(APP_FILES)&&nativeApp(APP_BROWSER)&&nativeApp(APP_VIDEO)&&nativeApp(APP_MUSIC));for(int w:{320,480}){
 tft.full=true;tft.w=w;calcEnter();input(0);input(12);input(15);input(13);input(19);assert(!strcmp(number,"3"));
 input(3);input(16);input(19);assert(!strcmp(error,"Cannot divide by zero"));input(0);input(17);input(13);assert(!strcmp(number,"0.2"));
 selected=0;bRight.edge=true;calcLoop(0);edges();assert(selected==1);
 usbPointer={6+2*keyWidth()+3,60+4*keyHeight()+3,true};calcLoop(0);edges();assert(selected==18);}
 puts("PASS: calculator bounds, arithmetic, decimal input, zero division and both input methods");}
''')
s=(a/'app_note.cpp').read_text();g=s[s.index('static String noteText'):s.index('static void loadNote(')];body=g+s[s.index('static bool continuation('):];cases['note']=(body,r'''
int main(){assert(fmui::prepareAtlas());for(int w:{320,480}){tft.w=w;noteText=String(std::string(240,'N'));noteEnter();assert(cursor==240);drawNote();
 bLeft.edge=true;noteLoop(0);edges();assert(cursor==239);bRight.edge=true;noteLoop(1);edges();assert(cursor==240);
 usbPointer={16,76,true};noteLoop(2);edges();assert(cursor==0);
 noteText=String("AéB");cursor=3;bLeft.edge=true;noteLoop(3);edges();assert(cursor==1);bRight.edge=true;noteLoop(4);edges();assert(cursor==3);
 replaceRange(1,3,"X");assert(!strcmp(noteText.c_str(),"AXB"));
 readOnly=true;replaceRange(0,3,"Y");assert(!strcmp(noteText.c_str(),"AXB"));readOnly=false;noteChanged=false;noteExit();}
 puts("PASS: Notepad 240-byte document, multiline hit mapping, UTF-8 cursor boundaries and read-only protection");}
''')
s=(a/'app_clock.cpp').read_text();cases['clock']=(s[s.index('static uint32_t lastDraw'):],r'''
int main(){assert(fmui::prepareAtlas());for(int w:{320,480}){tft.w=w;clockEnter();bOk.edge=true;clockLoop(0);edges();assert(editing);drawClock();
 if(w==320){usbPointer={230,150,true};clockLoop(1);edges();assert(field==5);}
 saveClock=false;bOk.edge=true;clockLoop(2);edges();assert(editing);saveClock=true;bOk.edge=true;clockLoop(3);edges();assert(!editing);
 validClock=false;clockEnter();validClock=true;bUp.edge=true;clockLoop(4);edges();}
 assert(syncs==2);puts("PASS: actual Clock native/legacy date/time, six edit boxes, pointer selection, invalid save and NTP");}
''')
s=(a/'app_paint.cpp').read_text();cases['paint']=(s[s.index('static constexpr int CW'):],r'''
int main(){assert(fmui::prepareAtlas());for(int w:{320,480}){tft.w=w;paintEnter();for(int i=0;i<48;i++){bRight.edge=true;paintLoop(i);edges();}bOk.state=true;paintLoop(100);bOk.state=false;paintLoop(700);paintEnter();
 usbPointer={paintX()+CW*paintCell()+14,paintY()+26,true};paintLoop(701);edges();assert(pen==1);
 usbPointer={paintX()+1,paintY()+1,false,true};paintLoop(702);
 usbPointer={paintX()+CW*paintCell()+14,paintY()+51,true};paintLoop(703);edges();assert(pen==2);
 usbPointer={paintX()+paintCell()+1,paintY()+1,false,true};paintLoop(704);
 usbPointer={};paintEnter();assert(canvas[0][0]==2 && canvas[0][1]==3);}
 puts("PASS: actual Paint native/legacy canvas, cell/cursor bounds and color indicator");}
''')
s=(r/'OS/freslest/camera.cpp').read_text();cases['camera']=(r'''static int drawX=0,drawY=0;static unsigned frameLen=20;static uint8_t jpgBuf[20]{};
bool tft_output(int16_t,int16_t,uint16_t,uint16_t,uint16_t*);
constexpr int JDR_OK=0;
struct Decoder{unsigned scale=1,used=0;bool valid=true;int getJpgSize(uint16_t*w,uint16_t*h,const uint8_t*,unsigned){*w=640;*h=480;return valid?0:1;}
 void setJpgScale(unsigned s){scale=s;}void drawJpg(int x,int y,const uint8_t*,unsigned){uint16_t b[256]{};used=scale;assert(tft_output(x,y,16,16,b));}
}TJpgDec;
'''+''.join(fn(s,n) for n in ['bool tft_output(','static void cameraDrawStatus(','static void cameraDrawBar(','static bool cameraDecodeFrame(']),r'''
int main(){assert(fmui::prepareAtlas());tft.full=true;uint16_t pixels[16*16]{};for(int w:{320,480}){tft.w=w;assert(tft_output(12,30,16,16,pixels));assert(tft.imageX==12&&tft.imageY==30);cameraDrawStatus("Connecting WiFi...","Please wait");cameraDrawBar();assert(cameraDecodeFrame());assert(TJpgDec.used==(w==320?4u:2u)&&TJpgDec.scale==1);TJpgDec.valid=false;assert(!cameraDecodeFrame());TJpgDec.valid=true;}
 puts("PASS: actual Camera text/bar and JPEG tile coordinates on native/legacy canvas");}
''')
s=(a/'text_entry.cpp').read_text();body=__import__('re').sub(r'^#include[^\n]*\n','',s,flags=__import__('re').MULTILINE);cases['editor']=('#include "text_entry.h"\n'+body,r'''
int main(){assert(fmui::prepareAtlas());for(int w:{320,480}){tft.w=w;textEntryBegin("Edit",std::string(240,'X').c_str(),240,false);assert(textEntryActive());textEntryLoop();bRight.edge=true;textEntryLoop();edges();usbPointer={uiCanvasX(326),uiCanvasY(254),true};textEntryLoop();edges();assert(!textEntryActive());char out[241];assert(textEntryTakeResult(out,sizeof(out))==TextEntryResult::Accepted&&strlen(out)==240);}
 assert(compactRequests==2);puts("PASS: actual screen keyboard native/legacy text viewport, key/action bounds and cancellation");}
''')

# All three physical profiles use the 480x320 full-screen game canvas.
def without_includes(name):
 return '\n'.join(line for line in (a/name).read_text().splitlines() if not line.startswith(('#pragma','#include')))
cases['games']=(r'''
int gameSounds=0;
void audioGameOver(){++gameSounds;}
void audioGame(){}void audioSnake(){}void audioWin(){}void audioTetris(){}void audioDino(){}
int random(int lo,int hi){assert(hi>lo);return lo+std::rand()%(hi-lo);}
'''+without_includes('game.h')+'\n'+without_includes('game.cpp')+'\n'+without_includes('games_pack.cpp'),r'''
int main(){
 assert(fmui::prepareAtlas());tft.w=480;std::srand(13);
 dinoEnter();
 for(int i=0;i<2;++i){
   game.obsX=game.prevObsX=72;game.running=false;
   game.drawFramePartial();game.drawFramePartial();
   assert(gameSounds==i+1);game.jump();assert(game.running && game.score==0);
 }
 snakeEnter();foodX=13;foodY=8;snakeLoop(141);assert(snLen==4);snAlive=false;drawSnakeFull();
 g2048Enter();g[0][0]=2048;g[0][1]=2;g[1][2]=128;gOver=true;draw2048();
 minesEnter();mnFlag[1][1]=1;mnVal[3][2]=9;mnOpen[3][2]=1;mnDead=true;drawMines();
 tetrisEnter();tScore=123456;tDead=true;drawTetris();
 puts("PASS: Dino audio and restart, Snake length, 2048, Mines and Tetris FMUI bounds");
}
''')
# Draw the real update offer, including maximum-length notes, in both
# LCD sizes and a full-size VGA client. Screen.bounds excludes the bars.
network=(a/'network_update.cpp').read_text()
assert 'Page::Pair' not in network and 'Pair card' not in network
version_fn=network.index('const char *installedVersion()')
version_fn=network[version_fn:network.index('}',version_fn)+1]
for model in (9341,9488):
 body='#define FRESLEST_LCD_MODEL '+str(model)+'\n'+r'''
#include <atomic>
#include "fmui_controls.h"
enum class Page { Ready, Checking, Available, Installing, Error, Current };
enum class Transfer { Download, Cancelled, Flash };
Page page=Page::Available;
std::atomic<Transfer> transfer{Transfer::Download};
Transfer drawnTransfer;
std::atomic<unsigned> percent;
unsigned drawnPercent;
const char *Profile=FRESLEST_LCD_MODEL==9341?"ili9341":"ili9488",*error="Update failed";
bool doom=false;
const char *doomVersion="6.16";
struct Offer{const char *version="1.6.6";char notes[121];unsigned size=1768000;}offer;
const Offer *esp_app_get_description(){return &offer;}
''' + version_fn + network[network.index('void text(int y,'):network.index('void start(bool installing')]
 cases['ota'+str(model)]=(body,r'''
int main(){
 assert(fmui::prepareAtlas() && nativeApp(APP_NETWORK_UPDATE));
 memset(offer.notes,'W',120);
 for(int w:{320,480,640}){
  tft.w=w;
  for(Page v:{Page::Checking,Page::Installing,Page::Ready,Page::Available,Page::Current,Page::Error}){
   for(bool game:{false,true}){
    doom=game;offer.version=game?"6.16":"1.6.6";page=v;draw();
   }
  }
  assert(fmui::textWidth("FRESLEST OS 1.6.6")<w-40);
  assert(fmui::textWidth("DOOM 6.16")<w-40);
  assert(fmui::textWidth("Güncelle")<w-46);
 }
 puts("PASS OTA card fits between the system bars");
}
''')
with tempfile.TemporaryDirectory() as d:
 for name,(body,test) in cases.items():
  if len(__import__('sys').argv)>1 and name not in __import__('sys').argv[1:]:continue
  p=Path(d)/(name+'.cpp');p.write_text(pre+body+test);exe=p.with_suffix('')
  subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror=misleading-indentation','-Wno-unused-function','-Wno-unused-variable','-g','-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(a),str(p),str(a/'fmui_atlas.cpp'),'-lz','-o',str(exe)],check=True)
  subprocess.run([str(exe)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
