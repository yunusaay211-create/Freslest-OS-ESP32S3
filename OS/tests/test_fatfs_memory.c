/* IDF FatFs on two synthetic, RAM-only drives. No format function or actual disk I/O. */
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
_Static_assert(FF_VOLUMES>=2 && FF_LFN_UNICODE==2 && FF_MAX_LFN==255, "OS FAT configuration");
PARTITION VolToPart[FF_VOLUMES]={{0,0},{1,0}};
static unsigned char *image[2];
static const unsigned sectors[2]={8192,70000};
static unsigned writes[2],live[2];
static pthread_mutex_t mutex[FF_VOLUMES+1];
int ff_mutex_create(int v){return !pthread_mutex_init(&mutex[v],NULL);}
void ff_mutex_delete(int v){assert(!pthread_mutex_destroy(&mutex[v]));}
int ff_mutex_take(int v){return !pthread_mutex_lock(&mutex[v]);}
void ff_mutex_give(int v){assert(!pthread_mutex_unlock(&mutex[v]));}
void *ff_memalloc(unsigned n){return malloc(n);}
void ff_memfree(void *p){free(p);}
DWORD get_fattime(void){return (46UL<<25)|(12<<21)|(27<<16);}
DSTATUS disk_status(BYTE d){return d<2&&live[d]?0:STA_NOINIT;}
DSTATUS disk_initialize(BYTE d){return disk_status(d);}
DRESULT disk_read(BYTE d,BYTE *dst,LBA_t block,UINT count){
    if(disk_status(d))return RES_NOTRDY;
    assert(count&&block<sectors[d]&&count<=sectors[d]-block);
    memcpy(dst,image[d]+512*block,512*count);return RES_OK;
}
DRESULT disk_write(BYTE d,const BYTE *src,LBA_t block,UINT count){
    if(disk_status(d))return RES_NOTRDY;
    assert(count&&block<sectors[d]&&count<=sectors[d]-block);writes[d]++;
    memcpy(image[d]+512*block,src,512*count);return RES_OK;
}
DRESULT disk_ioctl(BYTE d,BYTE cmd,void *buf){
    switch(cmd){
    case GET_SECTOR_SIZE:*(WORD*)buf=512;break;
    case GET_SECTOR_COUNT:*(LBA_t*)buf=sectors[d];break;
    case CTRL_SYNC:break;
    default:return RES_PARERR;
    }
    return RES_OK;
}
static void put16(BYTE *p,unsigned n){p[0]=n;p[1]=n>>8;}
static void put32(BYTE *p,unsigned n){put16(p,n);put16(p+2,n>>16);}
static void fixture(unsigned d){
    BYTE *b=image[d]=calloc(sectors[d],512);assert(b);live[d]=1;
    b[0]=0xeb;b[1]=0x58;b[2]=0x90;memcpy(b+3,"TESTDISK",8);
    put16(b+11,512);b[13]=1;b[16]=2;b[21]=0xf8;put16(b+510,0xaa55);
    unsigned reserved=d?32:1,fatsize=d?540:32;
    put16(b+14,reserved);
    if(!d){
        put16(b+17,512);put16(b+19,sectors[d]);put16(b+22,fatsize);
        b[38]=0x29;memcpy(b+54,"FAT16   ",8);
    }else{
        put32(b+32,sectors[d]);put32(b+36,fatsize);put32(b+44,2);
        put16(b+48,1);put16(b+50,6);b[66]=0x29;memcpy(b+82,"FAT32   ",8);
    }
    for(unsigned copy=0;copy<2;++copy){
        BYTE *fat=b+512*(reserved+copy*fatsize);
        if(d){
            put32(fat,0x0ffffff8);put32(fat+4,0xffffffff);put32(fat+8,0x0fffffff);
        }else put32(fat,0xfffffff8);
    }
}
static const char *names[]={"0:/Deneme Şubat İğdır.txt","1:/USB çığ Örnek.TXT"};
static const char *roots[]={"0:/","1:/"};
static void check(unsigned d){
    FIL f;UINT n;char value[40]={0};
    assert(f_open(&f,names[d],FA_READ)==FR_OK);
    assert(f_read(&f,value,sizeof(value),&n)==FR_OK&&n==2&&value[0]=='A'+d);
    assert(f_close(&f)==FR_OK);
    FF_DIR dir;FILINFO entry;
    assert(f_opendir(&dir,roots[d])==FR_OK);
    assert(f_readdir(&dir,&entry)==FR_OK&&!strcmp(entry.fname,names[d]+3));
    assert(f_closedir(&dir)==FR_OK);
}
static void *readers(void *arg){
    for(unsigned n=0;n<200;++n)check(*(unsigned*)arg);
    return NULL;
}
int main(void){
    FATFS fs[2]={0};
    for(unsigned d=0;d<2;++d){
        fixture(d);
        assert(f_mount(&fs[d],roots[d],1)==FR_OK && fs[d].fs_type==(d?FS_FAT32:FS_FAT16));
        FIL f;UINT n;char sample[2]={(char)('A'+d),'!'};
        assert(f_open(&f,names[d],FA_WRITE|FA_CREATE_NEW)==FR_OK);
        assert(f_write(&f,sample,2,&n)==FR_OK&&n==2&&f_sync(&f)==FR_OK&&f_close(&f)==FR_OK);
        DWORD clusters;FATFS *active=NULL;
        assert(f_getfree(roots[d],&clusters,&active)==FR_OK && active==&fs[d] && clusters);
        check(d);
    }
    pthread_t workers[2];unsigned drives[]={0,1};
    for(unsigned d=0;d<2;++d)assert(!pthread_create(&workers[d],NULL,readers,&drives[d]));
    for(unsigned d=0;d<2;++d)assert(!pthread_join(workers[d],NULL));
    for(unsigned round=0;round<20;++round)for(unsigned d=0;d<2;++d){
        assert(f_mount(NULL,roots[d],0)==FR_OK);
        live[d]=0;check(1-d);live[d]=1;
        assert(f_mount(&fs[d],roots[d],1)==FR_OK);check(d);
    }
    for(unsigned d=0;d<2;++d){
        assert(f_mount(NULL,roots[d],0)==FR_OK);
        unsigned saved=writes[d];memset(image[d],0,512);
        assert(f_mount(&fs[d],roots[d],1)==FR_NO_FILESYSTEM);
        assert(f_mount(NULL,roots[d],0)==FR_OK && saved==writes[d]);
        free(image[d]);
    }
    puts("PASS IDF FatFs FAT16 + FAT32, real directory/read/write/sync, UTF-8, concurrent readers, 20 detach cycles per drive, zero writes on bad FAT");
}
