"""Exercise the production one-frame handoff with a concurrent display task."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
fixture=(root/'Doom/tests/test_lcd_profiles.c').read_text().split('int main(void)')[0]
platform=r'''
#define DOOM_THREADED_FRAME_TEST
#include <pthread.h>
#include <semaphore.h>
#include "host_idf.h"
#include "freertos/queue.h"
static pthread_t engine,worker;
static sem_t entered,consume;
static unsigned callbacks,delivered;
static void (*present)(void*);
static void *run(void *p){present(p);return NULL;}
static int spawn(void (*fn)(void*),const char *name,unsigned stack,void *arg,unsigned priority,TaskHandle_t *out,int cpu){
 assert(!strcmp(name,"doom_present")&&stack==4096&&priority==3&&cpu==0);
 present=fn;*out=&worker;assert(!pthread_create(&worker,NULL,run,arg));return pdPASS;
}
#define xTaskCreatePinnedToCore spawn
#define vTaskDelay(ms) ((void)(ms))
struct host_frame_queue{sem_t free,ready;size_t size;unsigned char item[64];};
QueueHandle_t xQueueCreate(unsigned count,size_t size){
 QueueHandle_t q=calloc(1,sizeof(*q));assert(q&&count==1&&size<=sizeof(q->item));q->size=size;
 assert(!sem_init(&q->free,0,1));assert(!sem_init(&q->ready,0,0));return q;
}
int xQueueSend(QueueHandle_t q,const void *item,TickType_t t){
 (void)t;assert(!sem_wait(&q->free));memcpy(q->item,item,q->size);assert(!sem_post(&q->ready));return pdPASS;
}
int xQueueReceive(QueueHandle_t q,void *item,TickType_t t){
 (void)t;assert(!sem_wait(&q->ready));memcpy(item,q->item,q->size);assert(!sem_post(&q->free));return pdPASS;
}
void vQueueDelete(QueueHandle_t q){sem_destroy(&q->ready);sem_destroy(&q->free);free(q);}
void doom_vga_palette_changed(void){}
'''
test=r'''
void doom_vga_send_frame(const uint8_t *pixels,bool cursor,int x,int y){
 assert(!pthread_equal(pthread_self(),engine));
 assert(cursor&&x==21&&y==17);
 assert(!sem_post(&entered));assert(!sem_wait(&consume));
 ++delivered;
 for(int i=0;i<320*240;++i)assert(pixels[i]==delivered);
}
static void complete(void){assert(pthread_equal(pthread_self(),engine));++callbacks;}
int main(void){
 engine=pthread_self();assert(!sem_init(&entered,0,0));assert(!sem_init(&consume,0,0));
 cursorVisible=true;cursorX=21;cursorY=17;vga=true;
 static uint16_t data[320*240/2];
 spi_lcd_start_presenter(complete);
 for(int i=1;i<=60;i++){
   memset(data,i,sizeof(data));spi_lcd_send(data);
   assert(!sem_wait(&entered));
   memset(data,255,sizeof(data)); // engine has already reused its original buffer
   assert(!sem_post(&consume));
   if(i==25){uint8_t palette[768]={0};spi_lcd_set_palette_rgb888(palette);assert(callbacks==25);}
 }
 spi_lcd_stop_presenter();assert(!pthread_join(worker,NULL));
 assert(delivered==60&&callbacks==60&&!in_flight&&!snapshot&&!frames&&!completed&&!presenter);
 sem_destroy(&entered);sem_destroy(&consume);
}
'''
with tempfile.TemporaryDirectory() as d:
    path=Path(d)/'frames.c'
    path.write_text(platform+fixture+test)
    inc=['OS/freslest','shared_components/freslest_video/include','Doom/tests',
         'Doom/tests/stubs','Doom/main','Doom/components/freslest_video/include',
         'Doom/components/prboom-esp32-compat/include']
    exe=path.with_suffix('')
    subprocess.run(['gcc','-std=gnu17','-g','-fsanitize=address,undefined','-pthread','-no-pie',
                    '-DFRESLEST_LCD_MODEL=9341',*['-I'+str(root/i) for i in inc],path,'-o',exe],check=True)
    subprocess.run([exe],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},timeout=15)
print('PASS concurrent frame handoff, palette barrier, completion callback and shutdown')
