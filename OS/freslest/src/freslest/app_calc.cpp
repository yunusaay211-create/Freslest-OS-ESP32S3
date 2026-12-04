#include "apps.h"
#include "desktop.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include <cmath>
#include <cstdlib>

namespace {
constexpr const char *keys[]={"C","±","%","/","7","8","9","*","4","5","6","-","1","2","3","+","0",".","DEL","="};
char number[28]="0", error[26]="";
double accumulator=0;
char op=0;
bool replace=true;
int selected=0;
int keyWidth(){return (tft.width()-12)/4;}
int keyHeight(){return (desktopContentHeight(tft.height())-92)/5;}
void display(double value){
    if(!std::isfinite(value)){strcpy(error,"Value out of range");return;}
    snprintf(number,sizeof(number),"%.12g",value);
}
void evaluate(){
    double b=atof(number);
    if(op=='/' && b==0){strcpy(error,"Cannot divide by zero");return;}
    display(op=='+'?accumulator+b:op=='-'?accumulator-b:op=='*'?accumulator*b:op=='/'?accumulator/b:b);
}
void input(int i){
    char k=keys[i][0];
    if(i==0 || error[0]){op=0;replace=true;strcpy(number,"0");error[0]=0;if(i==0)return;}
    if(i==1){display(-atof(number));return;}
    if(i==2){display(atof(number)/100);return;}
    if(i==18){size_t n=strlen(number);if(!replace&&n>1)number[n-1]=0;else strcpy(number,"0");return;}
    if(i%4==3){if(!replace||i==19)evaluate();if(error[0])return;accumulator=atof(number);op=i==19?0:k;replace=true;return;}
    if(replace){strcpy(number,"0");replace=false;}
    if(k=='.' && strchr(number,'.'))return;
    size_t n=strlen(number);
    if(k!='.' && !strcmp(number,"0"))n=0;
    if(n<14){number[n]=k;number[n+1]=0;}
}
void draw(){
    tft.fillScreen(TH().bg);
    tft.fillRoundRect(6,5,tft.width()-12,51,5,TH().panel);
    tft.setTextSize(2);tft.setTextColor(TH().text);const char *value=error[0]?error:number;
    tft.setCursor(tft.width()-12-strlen(value)*12,22);tft.print(value);
    for(int i=0;i<20;++i){
        int x=6+i%4*keyWidth(),y=60+i/4*keyHeight();
        tft.fillRoundRect(x,y,keyWidth()-3,keyHeight()-2,4,i%4==3?TH().selbg:TH().panel);
        if(i==selected)tft.drawRoundRect(x,y,keyWidth()-3,keyHeight()-2,4,TH().accent);
        tft.setTextSize(1);tft.setCursor(x+keyWidth()/2-5,y+keyHeight()/2-5);tft.print(i==1?"+/-":keys[i]);
    }
    drawFooter("Arrows select   OK press","Back");
}
}
void calcEnter(){draw();}
void calcLoop(uint32_t){
    int d=bRight.pressed()?1:bLeft.pressed()?-1:bUp.pressed()?-4:bDown.pressed()?4:0;
    if(d){selected=(selected+d+20)%20;draw();}
    bool press=bOk.pressed();
    for(int i=0;i<20;++i)if(usbInputHit(6+i%4*keyWidth(),60+i/4*keyHeight(),keyWidth()-3,keyHeight()-2)){selected=i;press=true;break;}
    if(press){input(selected);draw();}
}
