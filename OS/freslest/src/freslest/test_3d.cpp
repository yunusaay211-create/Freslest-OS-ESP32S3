#include "test_3d.h"
#include "coreboost.h"
#include "../../usb_input.h"
#include <esp_timer.h>
#include <algorithm>
#include "../../gfx.h"
#include "settings.h"
#include "fmui_controls.h"
#include "../../input.h"
#include "audio_manager.h"
#include <Arduino.h>

#if defined(ESP32)
#include "esp_system.h"
#endif

// ===== Math LUT =====
static int8_t sinLUT[256];
static bool lutInit=false;
static void initLUT(){
  if(lutInit) return;
  for(int i=0;i<256;i++)
    sinLUT[i]=(int8_t)(sin(i*2.0*PI/256.0)*127);
  lutInit=true;
}
static inline int16_t fsin(uint8_t a){ return sinLUT[a]; }
static inline int16_t fcos(uint8_t a){ return sinLUT[(uint8_t)(a+64)]; }

// ===== Shapes =====
struct V3{int16_t x,y,z;};
struct Tri{uint8_t a,b,c;};

// Cube
static const V3 cubeV[8]={
 {-40,-40,-40},{40,-40,-40},{40,40,-40},{-40,40,-40},
 {-40,-40,40},{40,-40,40},{40,40,40},{-40,40,40}
};
static const Tri cubeT[12]={
 {0,1,2},{0,2,3},{4,6,5},{4,7,6},
 {0,4,5},{0,5,1},{2,6,7},{2,7,3},
 {1,5,6},{1,6,2},{0,3,7},{0,7,4}
};

// Pyramid
static const V3 pyrV[5]={
 {-40,-40,-40},{40,-40,-40},{40,-40,40},{-40,-40,40},{0,50,0}
};
static const Tri pyrT[6]={
 {0,1,2},{0,2,3},{0,1,4},{1,2,4},{2,3,4},{3,0,4}
};

enum ShapeId{SHAPE_CUBE,SHAPE_PYRAMID,SHAPE_COUNT};
static ShapeId shape=SHAPE_CUBE;

static bool active, wantExit, autoRot=true, okHeld, drawn, repaint;
static uint8_t ax,ay,level;
static uint32_t okAt, lastHud, lastPresentation;
static int16_t sx[8],sy[8],rz[8];
static boost::Frames frames;
static const char *const levels[]={"Low","Medium","High","Stress Test"};

bool test3dWantsExit(){return wantExit;}
void test3dExit(){active=false;drawn=false;audioStop();}
void test3dEnter(){
  initLUT();audioStop();active=true;wantExit=false;okHeld=false;drawn=false;repaint=true;
  frames={};lastPresentation=gfxPresentationCount();lastHud=millis()-1000;
  tft.fillScreen(TFT_BLACK);gfxDamage(0,0,tft.width(),tft.height());
}
void test3dPresented(uint32_t serial){
  if(active && drawn && serial!=lastPresentation){
    frames.present(esp_timer_get_time());
    drawn=false;
  }
  lastPresentation=serial;
}
static void drawHud(uint32_t now){
  if(now-lastHud<1000)return;
  lastHud=now;
  auto s=boost::sample();
  tft.fillRect(0,0,tft.width(),46,TFT_BLACK);
  int w=tft.width()-12;
  fmui::panel({2,0,w+8,46},TH().panel);
  if(frames.last){
    unsigned fps=10000000u/frames.last,avg=frames.average10();
    fmui::format({6,2,w,14},TH().accent,TH().panel,"FPS %u.%u  Avg %u.%u  Min %u  Max %u  %u.%u ms",fps/10,fps%10,
      avg/10,avg%10,unsigned(1000000u/frames.longest),unsigned(1000000u/frames.shortest),
      unsigned(frames.last/1000),unsigned(frames.last/100%10));
  }else fmui::mono({6,2,w,14},"FPS / Avg / Min / Max / Frame time: sampling",TH().accent,TH().panel);
  char cpu[2][16]={"N/A","N/A"};
  for(int c=0;c<2;++c)if(boost::healthy(now)&&s.cpu[c]>=0)snprintf(cpu[c],sizeof(cpu[c]),"%d%%",s.cpu[c]);
  char memory[36]="Memory N/A";
  if(boost::healthy(now)&&s.external.total)
    snprintf(memory,sizeof(memory),"RAM %d%%   PSRAM %d%%",s.internal.percent(),s.external.percent());
  fmui::format({6,16,w,14},TH().text,TH().panel,"Core 0 %s   Core 1 %s   %s",cpu[0],cpu[1],memory);
  fmui::format({6,30,w,14},TH().dim,TH().panel,"%s | %s | %s | %s",shape==SHAPE_CUBE?"Cube":"Pyramid",levels[level],
    boost::name(boost::effective()),autoRot?"Rotating":"Paused");
  gfxDamage(0,0,tft.width(),46);
}
static void project(const V3* V,int vCount,int cx,int cy,int scale,uint8_t rx,uint8_t ry){
  const int sinX=fsin(rx),cosX=fcos(rx),sinY=fsin(ry),cosY=fcos(ry);
  for(int i=0;i<vCount;++i){
    int x=V[i].x,y=V[i].y,z=V[i].z;
    int y1=(y*cosX-z*sinX)>>7,z1=(y*sinX+z*cosX)>>7;
    int x2=(x*cosY+z1*sinY)>>7;
    rz[i]=(-x*sinY+z1*cosY)>>7;sx[i]=cx+x2*scale/64;sy[i]=cy+y1*scale/64;
  }
}

static void drawTris(const Tri* T,int tCount){

// Depth-sort triangles (painter's algorithm) and fill with color, then draw white wireframe.
uint8_t idx[12];
int depth[12];
for(int i=0;i<tCount;++i){
  depth[i]=rz[T[i].a]+rz[T[i].b]+rz[T[i].c];
  int j=i;
  while(j && depth[idx[j-1]]>depth[i]){idx[j]=idx[j-1];--j;}
  idx[j]=i;
}

// palette
static const uint16_t pal[] = {
  TFT_BLUE, TFT_GREEN, TFT_RED, TFT_YELLOW, TFT_CYAN, TFT_MAGENTA, TFT_ORANGE
};
const int palN = (int)(sizeof(pal) / sizeof(pal[0]));

for (int n = 0; n < tCount; n++) {
  const Tri &t = T[idx[n]];
  uint16_t col = pal[idx[n] % palN];

  // Fill face color
  tft.fillTriangle(
    sx[t.a], sy[t.a],
    sx[t.b], sy[t.b],
    sx[t.c], sy[t.c],
    col
  );

  
// Wireframe (skip diagonal: draw only the two shortest edges)
int x1=sx[t.a], y1=sy[t.a];
int x2=sx[t.b], y2=sy[t.b];
int x3=sx[t.c], y3=sy[t.c];

int d12=(x1-x2)*(x1-x2)+(y1-y2)*(y1-y2);
int d23=(x2-x3)*(x2-x3)+(y2-y3)*(y2-y3);
int d31=(x3-x1)*(x3-x1)+(y3-y1)*(y3-y1);

if (d12 <= d23 && d12 <= d31) {
  // d12 is shortest -> draw 12 and the shorter of the remaining
  tft.drawLine(x1,y1,x2,y2,TFT_WHITE);
  if (d23 <= d31) tft.drawLine(x2,y2,x3,y3,TFT_WHITE);
  else tft.drawLine(x3,y3,x1,y1,TFT_WHITE);
} else if (d23 <= d12 && d23 <= d31) {
  tft.drawLine(x2,y2,x3,y3,TFT_WHITE);
  if (d12 <= d31) tft.drawLine(x1,y1,x2,y2,TFT_WHITE);
  else tft.drawLine(x3,y3,x1,y1,TFT_WHITE);
} else {
  tft.drawLine(x3,y3,x1,y1,TFT_WHITE);
  if (d12 <= d23) tft.drawLine(x1,y1,x2,y2,TFT_WHITE);
  else tft.drawLine(x2,y2,x3,y3,TFT_WHITE);
}
}
}

void test3dLoop(uint32_t now){
  if(!active)return;
  const int width=tft.width(),height=tft.height();
  if(bBack.pressed()||usbInputHit(width-65,height-23,65,23)){wantExit=true;return;}
  uint8_t oldX=ax,oldY=ay;
  if(bOk.down()&&!okHeld){okHeld=true;okAt=now;}
  if(!bOk.down()&&okHeld){
    okHeld=false;
    if(now-okAt>600)shape=ShapeId((shape+1)%SHAPE_COUNT);
    else {autoRot=!autoRot;if(autoRot)frames={};}
    repaint=true;
    lastHud=now-1000;
  }
  if(bFire.pressed()||usbInputHit(0,height-23,width-65,23)){
    level=(level+1)%4;frames={};repaint=true;lastHud=now-1000;
    tft.fillRect(0,46,width,height-69,TFT_BLACK);gfxDamage(0,46,width,height-69);
  }
  if(bUp.pressed())ax+=2;
  if(bDown.pressed())ax-=2;
  if(bLeft.pressed())ay-=2;
  if(bRight.pressed())ay+=2;
  if(autoRot){++ax;++ay;}
  const int cols=level==0?1:level==3?3:2, rows=level<2?1:level==2?2:3;
  const int cellHeight=(height-70)/rows;
  const int radius=std::min({72,cellHeight/2-2,width/(2*cols)-2});
  bool render=repaint||ax!=oldX||ay!=oldY;
  if(render)for(int row=0;row<rows;++row)for(int col=0;col<cols;++col){
    int x=(col*2+1)*width/(2*cols),y=46+(2*row+1)*cellHeight/2;
    tft.fillRect(x-radius,y-radius,2*radius+1,2*radius+1,TFT_BLACK);
    if(shape==SHAPE_CUBE){
      project(cubeV,8,x,y,radius*64/72,ax+13*col,ay+17*row);drawTris(cubeT,12);
    }else{
      project(pyrV,5,x,y,radius*64/72,ax+13*col,ay+17*row);drawTris(pyrT,6);
    }
    gfxDamage(x-radius,y-radius,2*radius+1,2*radius+1);
  }
  if(now-lastHud>=1000){
    fmui::mono({6,height-22,width-62,22},"FIRE Load   OK Pause / Hold Shape",TFT_WHITE,TFT_BLACK);
    fmui::label({width-54,height-22,48,22},"< Back",TFT_WHITE,TFT_BLACK,fmui::Right);
    gfxDamage(0,height-22,width,22);
  }
  drawHud(now);repaint=false;drawn|=render;
}
