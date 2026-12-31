// Exercise the actual PrBoom initialization, drawing and save code, without hardware.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "esp_partition.h"
#include "freslest_save.h"
#include "d_main.c"
#include "i_sound.h"
#include "i_main.h"
#include "r_draw.h"
#include "p_tick.h"
#include "f_finale.h"
#include "wi_stuff.h"
#ifndef LEGACY_EXPORT
#include "freslest_episode.h"
#endif

static unsigned char saves[0x200000], iw[0x1000000];
static size_t wad_size, offsets[32];
static int song;
int endoom_mode, freslest_fullscreen, joydown, joyleft, joyright, joyup;
int mus_card=1, realtic_clock_rate=100, snd_card=1, snd_samplerate=11025;
int use_doublebuffer, use_fullscreen, usejoystick;

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name) {
    static const esp_partition_t p = { sizeof saves };
    assert(type == 1 && subtype == 0x40 && !strcmp(name, "saves"));
    return &p;
}
int esp_partition_read(const esp_partition_t *p, size_t pos, void *dest, size_t n) {
    assert(pos <= p->size && n <= p->size - pos);
    memcpy(dest, saves + pos, n);
    return 0;
}
int esp_partition_write(const esp_partition_t *p, size_t pos, const void *src, size_t n) {
    assert(pos <= p->size && n <= p->size - pos);
    for (size_t i=0; i<n; i++) assert(saves[pos+i] == 255);
    memcpy(saves+pos,src,n);
    return 0;
}
int esp_partition_erase_range(const esp_partition_t *p, size_t pos, size_t n) {
    assert(pos <= p->size && n <= p->size - pos && !(pos % 4096) && !(n % 4096));
    memset(saves+pos,255,n);
    return 0;
}

int I_Open(const char *path,int flags) {
    static int fd=3;
    if (strcasecmp(path,"doom1.wad") && strcasecmp(path,"doom.wad")) return -1;
    assert(fd < 32);
    return fd++;
}
void I_Close(int fd) {}
int I_Filelength(int fd) {return wad_size;}
int I_Lseek(int fd,off_t off,int whence) {
    long pos=(whence == SEEK_SET ? 0 : whence == SEEK_END ? wad_size : offsets[fd])+off;
    assert(pos>=0 && pos<=wad_size);
    return offsets[fd]=pos;
}
void *I_Mmap(void *p,size_t n,int prot,int flags,int fd,off_t off) {
    assert(off>=0 && off<=wad_size && n<=wad_size-off);
    return iw+off;
}
int I_Munmap(void *p,size_t len) {return 0;}
void I_Read(int fd,void *buf,size_t n) {
    memcpy(buf,I_Mmap(NULL,n,0,0,fd,offsets[fd]),n);
    offsets[fd]+=n;
}
char *I_FindFile(const char *name,const char *ext){return NULL;}
const char *I_DoomExeDir(void) {return "";}
unsigned long I_GetRandomTimeSeed(void){return 1;}
int I_GetTime_RealTime(void){return gametic;}
int (*I_GetTime)(void)=I_GetTime_RealTime;
void I_uSleep(unsigned long us){}
void I_SafeExit(int rc){fprintf(stderr,"Unexpected engine exit (%d)\n",rc);abort();}
void freslest_return_to_os(void){abort();}
void freslest_settings_save(int a,int b,int c,int d){}
void I_SetPalette(int pal){assert(pal>=0 && pal<14);}
void I_Init(void){}
void freslest_settings_load(int *a,int *b,int *c,int *d){}
fixed_t I_GetTimeFrac(void){return FRACUNIT;}
void I_SetChannels(void){}
void I_InitGraphics(void) {
    V_InitMode(VID_MODE8);
    for (int i=0;i<5;i++) {
        if (i==3) continue;
        screens[i].width = SCREENWIDTH;
        screens[i].height = i==4 ? ST_SCALED_HEIGHT+1 : SCREENHEIGHT;
        screens[i].byte_pitch = SCREENPITCH;
        screens[i].short_pitch = SCREENPITCH/2;
        screens[i].int_pitch = SCREENPITCH/4;
    }
    V_AllocScreens();
    R_InitBuffer(SCREENWIDTH,SCREENHEIGHT);
}
int I_GetSfxLumpNum(sfxinfo_t *s) {
    char name[9];
    snprintf(name,sizeof name,"ds%.6s",s->link?s->link->name:s->name);
    return W_CheckNumForName(name);
}
int I_StartSound(int id,int ch,int v,int sep,int pitch,int pri){return ch;}
void I_StopSound(int n){}
void I_UpdateSoundParams(int n,int v,int s,int p){}
int I_SoundIsPlaying(int h){return 0;}
int I_AnySoundStillPlaying(void){return 0;}
void I_PlaySong(int h,int loop){song=h;}
void I_ResumeSong(int h){}
void I_PauseSong(int h){}
void I_StopSong(int h){}
void I_UnRegisterSong(int h){}
void I_SetMusicVolume(int v){}
int I_RegisterSong(const void *p,size_t n) {
    assert(p && n);
    for(int i=1;i<NUMMUSIC;i++) if(S_music[i].data==p) return i;
    abort();
}
int I_RegisterMusic(const char *p,musicinfo_t *m){return 1;}

#ifndef LEGACY_EXPORT
static void transitions(boolean secret) {
    const int full[]={1,2,3,9,4,5,6,7,8};
    const int direct[]={3,4};
    const int *route=secret ? full : direct;
    const size_t exits=secret ? sizeof full/sizeof full[0] : 1;
    G_InitNew(sk_medium,1,route[0]);
    for(size_t i=0;i<exits;i++){
        const int m=route[i];
        assert(gamemap==m);
        if(m==3 && secret) G_SecretExitLevel(); else G_ExitLevel();
        G_DoCompleted();
        assert(gamestate==GS_INTERMISSION);
        WI_Ticker();
        assert(song==mus_inter);
        WI_Drawer();
        for(int t=0;t<500 && gameaction==ga_nothing;t++){
            players[0].cmd.buttons=(t%20==1)?BT_ATTACK:0;
            WI_Ticker();
        }
        players[0].cmd.buttons=0;
        assert(gameaction==(m==8?ga_victory:ga_worlddone));
        WI_End();
        if(m==8){
            F_StartFinale();
            assert(gamestate==GS_FINALE && song==mus_victor);
            for (int t=0;t<5000;t++) {
                F_Ticker();
                if (t==120 || t==4999) F_Drawer();
            }
            puts("PASS E1M8 finale, text + end screen");
        } else {
            assert(wminfo.next+1==route[i+1]);
            G_DoWorldDone();
            assert(gamestate==GS_LEVEL && gamemap==route[i+1]);
            printf("PASS E1M%d -> E1M%d\n",m,gamemap);
        }
    }
}

static void rejected_saves(void) {
    char name[]="prbmsav0.dsg";
    int n=freslest_save_size(name);
    assert(n>0 && n<=FRESLEST_SAVE_MAX_SIZE);
    static unsigned char payload[FRESLEST_SAVE_MAX_SIZE];
    saves[FRESLEST_SAVE_HEADER_SIZE+1]^=1;
    assert(!freslest_save_read(name,payload,n));
    saves[FRESLEST_SAVE_HEADER_SIZE+1]^=1;
    assert(freslest_save_read(name,payload,n));
    uint64_t sig;
    memcpy(&sig,payload+40,sizeof sig);
    assert(fl_episode_save(payload,n,sig));
    assert(!fl_episode_save(payload,n-1,sig));
    assert(!fl_episode_save(payload,n,sig^1));
    unsigned char *fields=memchr(payload+48,0,n-48);
    assert(fields); fields++;
    assert(fields[2]==1 && fields[3]==9);
    for(int ep=2;ep<=3;ep++) {
        fields[2]=ep;
        assert(!fl_episode_save(payload,n,sig));
        assert(freslest_save_write(name,payload,n));
        G_LoadGame(0,true);
        G_ForcedLoadGame();
        G_DoLoadGame();
        assert(gameepisode==1 && gamemap==9);
    }
    fields[2]=1;fields[3]=0;assert(!fl_episode_save(payload,n,sig));
    fields[3]=10;assert(!fl_episode_save(payload,n,sig));
    fields[3]=1;fields[36]=mus_e2m1;assert(!fl_episode_save(payload,n,sig));
    G_InitNew(sk_medium,2,1);G_InitNew(sk_medium,3,2);G_InitNew(sk_medium,1,10);
    assert(gameepisode==1 && gamemap==9);
    puts("PASS bad CRC, old E2/E3 saves, invalid maps, music, short and mismatched saves");
}

#endif

// Both executables are built for the same 32-bit ABI. Only the ephemeral
// partition double is handed from the legacy build to the new one.
static void old_slots(const char *file) {
#ifdef LEGACY_EXPORT
    assert(gamemode==registered);
    for (int ep=1;ep<=3;ep++) {
        G_InitNew(sk_medium,ep,2);
        assert(gameepisode==ep && gamemap==2);
        for(int i=0;i<12;i++){gametic++;P_Ticker();}
        demoplayback=true;
        G_SaveGame(ep,"legacy");
        demoplayback=false;
        char label[24];
        assert(freslest_save_description(ep,label,sizeof label) && !strcmp(label,"legacy"));
    }
    FILE *f=fopen(file,"wb");
    assert(f && fwrite(saves,1,sizeof saves,f)==sizeof saves && !fclose(f));
#else
    FILE *f=fopen(file,"rb");
    assert(f && fread(saves,1,sizeof saves,f)==sizeof saves && !fclose(f));
    G_InitNew(sk_medium,1,1);
    G_LoadGame(1,true);
    G_DoLoadGame();
    assert(gameepisode==1 && gamemap==2 && leveltime==12);
    for(int ep=2;ep<=3;ep++) {
        G_LoadGame(ep,true);
        G_ForcedLoadGame();
        G_DoLoadGame();
        assert(gameepisode==1 && gamemap==2 && leveltime==12);
    }
    menuactive=false;
    puts("PASS previous build: loaded E1M2, refused E2M2 and E3M2");
#endif
}

int main(int argc,char **argv) {
    const char *args[]={"doom",NULL};
    myargc=1; myargv=args;
    assert((argc==2 || argc==3) && sizeof(void*)==4);
    FILE *f=fopen(argv[1],"rb");
    assert(f);
    wad_size=fread(iw,1,sizeof iw,f);
    assert(wad_size && fgetc(f)==EOF);
    fclose(f);
    memset(saves,255,sizeof saves);
    Z_Init();
    D_DoomMainSetup();
    playeringame[0]=true;
    if(argc==3) old_slots(argv[2]);
#ifndef LEGACY_EXPORT
    assert(gamemode==shareware);
    for (int m=1;m<=9;m++) {
        printf("Start E1M%d\n",m);
        G_InitNew(sk_medium,1,m);
        assert(gamestate==GS_LEVEL && gamemap==m && players[0].mo);
        assert(song==mus_e1m1+m-1);
        for(int i=0;i<4;i++){gametic++;P_Ticker();}
        R_RenderPlayerView(&players[0]);
        demoplayback=true;
        G_SaveGame((m-1)%8,"E1");
        demoplayback=false;
        int saved=leveltime;
        leveltime=0;
        G_LoadGame((m-1)%8,true);
        G_DoLoadGame();
        assert(leveltime==saved && gamemap==m && gamestate==GS_LEVEL);
        printf("PASS E1M%d save/load + frame, song %d\n",m,song);
    }
    rejected_saves();
    menuactive = false;
    transitions(false);
    transitions(true);
#endif
    return 0;
}
