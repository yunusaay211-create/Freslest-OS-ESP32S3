#include "apps.h"
#include "ui_layout.h"
#include "../../gfx.h"
#include "../../input.h"
#include "settings.h"
#include <LittleFS.h>
#include "storage_init.h"
#include "../../usb_input.h"

static String noteText;
static bool noteActive=false,noteChanged=false,readOnly=false;
static const char *noteStatus="";
static int cursor=0,viewStart=0;
static constexpr unsigned NoteLimit=240;
static const char* CHARSET=" ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,!?-_/()@:+";

static void loadNote(){
  noteText="";readOnly=false;noteStatus="";
  if(!freslestStorageEnsure()){readOnly=true;noteStatus="Storage unavailable";return;}
  if(!LittleFS.exists("/note.txt"))return;
  File f=LittleFS.open("/note.txt","r");
  if(!f){readOnly=true;noteStatus="Cannot open note";return;}
  size_t size=f.size();
  readOnly=size>NoteLimit;
  if(readOnly)noteStatus="Large file: read-only preview";
  noteText.reserve(NoteLimit);
  for(unsigned i=0;i<std::min(size,size_t(NoteLimit));++i){
    int ch=f.read();if(ch<0){readOnly=true;noteStatus="Read failed";break;}
    noteText+=(char)ch;
  }
  f.close();
}
static void saveNote(){
  if(readOnly||!noteChanged)return;
  if(!freslestStorageEnsure()){noteStatus="Storage unavailable";return;}
  // Never truncate the previous note when write/close on the new data fails.
  const char *tmp="/littlefs/.fmui-note.tmp";
  FILE *f=fopen(tmp,"wb");
  if(!f){noteStatus="Cannot create temporary file";return;}
  bool ok=fwrite(noteText.c_str(),1,noteText.length(),f)==noteText.length();
  if(fclose(f)!=0 || !ok || rename(tmp,"/littlefs/note.txt")!=0){remove(tmp);noteStatus="Save failed; edit kept in memory";return;}
  noteChanged=false;noteStatus="Saved";
}
static bool continuation(char c){return (static_cast<unsigned char>(c)&0xc0)==0x80;}
static int nextGlyph(int p){
  if(p>=int(noteText.length()))return noteText.length();
  do{++p;}while(p<int(noteText.length())&&continuation(noteText[p]));return p;
}
static int previousGlyph(int p){
  if(!p)return 0;
  do{--p;}while(p>0&&continuation(noteText[p]));return p;
}
static int columns(){return (tft.width()-32)/6;}
static int rows(){return (tft.height()-130)/12;}
static void locate(int position,int &line,int &col){
  line=col=0;
  for(int i=0;i<position;i=nextGlyph(i)){
    if(noteText[i]=='\n'||++col==columns()){++line;col=0;}
  }
}
static int positionAt(int row,int col){
  int y=0,x=0;
  for(int p=0;p<int(noteText.length());p=nextGlyph(p)){
    if(y==row && (x>=col || noteText[p]=='\n'))return p;
    if(noteText[p]=='\n'||++x==columns()){++y;x=0;}
  }
  return noteText.length();
}
static void drawNote(){
  tft.fillScreen(TH().bg);drawHeader("Notepad");drawFooter("Arrows edit   OK space","Back saves");
  int line,col;locate(cursor,line,col);
  if(line<viewStart)viewStart=line;
  if(line>=viewStart+rows())viewStart=line-rows()+1;
  tft.setTextSize(1);tft.setTextColor(TH().text,TH().bg);tft.setCursor(12,49);tft.print("note.txt");
  tft.fillRoundRect(tft.width()-64,44,54,19,4,TH().panel);tft.setTextColor(TH().text,TH().panel);
  tft.setCursor(tft.width()-49,50);tft.print("Save");
  int boxHeight=rows()*12+12;
  tft.fillRoundRect(8,70,tft.width()-16,boxHeight,4,TH().panel);
  int p=positionAt(viewStart,0);
  for(int row=0;row<rows()&&p<int(noteText.length());++row){
    int start=p,n=0;
    while(p<int(noteText.length())&&noteText[p]!='\n'&&n<columns()){p=nextGlyph(p);++n;}
    tft.setCursor(16,76+row*12);tft.print(noteText.substring(start,p));
    if(n<columns()&&p<int(noteText.length())&&noteText[p]=='\n')++p;
  }
  int cx=16+col*6,cy=85+(line-viewStart)*12;
  tft.drawLine(cx,cy,cx+4,cy,TH().accent);
  tft.setTextColor(TH().dim,TH().bg);tft.setCursor(10,tft.height()-39);
  tft.printf("%u bytes  UTF-8  %.28s",unsigned(noteText.length()),noteStatus);
}
void noteEnter(){
  usbInputTextMode(true);noteActive=true;
  if(!noteChanged){loadNote();cursor=noteText.length();viewStart=0;}
  drawNote();
}
static void replaceRange(int first,int last,const char *text){
  if(readOnly || noteText.length()-(last-first)+strlen(text)>NoteLimit)return;
  noteText=noteText.substring(0,first)+text+noteText.substring(last);
  cursor=first+strlen(text);noteChanged=true;noteStatus="Edited";
}
void noteLoop(uint32_t){
  bool redraw=false;
  if(usbInputHit(tft.width()-64,44,54,19)){saveNote();drawNote();return;}
  if(usbInputHit(8,70,tft.width()-16,rows()*12+12)){
    cursor=positionAt(viewStart+std::max(0,(usbPointer.y-76)/12),std::max(0,(usbPointer.x-16)/6));redraw=true;
  }
  for(int ch;(ch=usbInputCharacter())>=0;){
    if(ch==8 && cursor)replaceRange(previousGlyph(cursor),cursor,"");
    else if(ch==127)replaceRange(cursor,nextGlyph(cursor),"");
    else if((ch>=32&&ch<127)||ch==10||ch==13){char v[]={char(ch==13?10:ch),0};replaceRange(cursor,cursor,v);}
    redraw=true;
  }
  if(bLeft.pressed()){cursor=previousGlyph(cursor);redraw=true;}
  if(bRight.pressed()){cursor=nextGlyph(cursor);redraw=true;}
  if(bUp.pressed()||bDown.pressed()){
    const char *found=cursor<int(noteText.length())?strchr(CHARSET,noteText[cursor]):nullptr;
    int n=strlen(CHARSET),i=found?int(found-CHARSET):0;
    char v[]={CHARSET[(i+(bUp.pressed()?1:n-1))%n],0};int keep=cursor;
    replaceRange(cursor,nextGlyph(cursor),v);cursor=keep;redraw=true;
  }
  if(bOk.pressed()){replaceRange(cursor,cursor," ");redraw=true;}
  if(redraw)drawNote();
}
void noteExit(){if(noteActive)saveNote();noteActive=false;usbInputTextMode(false);}
