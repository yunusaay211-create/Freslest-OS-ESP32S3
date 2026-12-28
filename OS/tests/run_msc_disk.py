"""Fault injection at the actual MSC bulk and SCSI-backed FatFs interfaces."""
from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parents[2]/'shared_components/usb_host_msc/src'
disk=(root/'diskio_usb.c').read_text()
msc=(root/'msc_host.c').read_text()
src=r'''
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#define FF_VOLUMES 2
#define ESP_LOGE(...)
#define ESP_OK 0
#define ESP_ERR_INVALID_SIZE 1
#define ESP_ERR_MSC_STALL 2
#define ESP_ERR_MSC_INTERNAL 3
#define ESP_ERR_INVALID_STATE 4
#define ESP_ERR_NO_MEM 5
#define MSC_RETURN_ON_ERROR(expr) do{int status=(expr);if(status)return status;}while(0)
#define __containerof(ptr,t,f) ((t*)((char*)(ptr)-offsetof(t,f)))
typedef uint8_t BYTE;
typedef uint32_t DWORD;
typedef unsigned int UINT;
typedef int DRESULT,esp_err_t,msc_endpoint_t,usb_transfer_status_t;
enum {RES_OK,RES_NOTRDY,RES_PARERR,RES_ERROR,RES_WRPRT,MSC_EP_IN,MSC_EP_OUT,USB_TRANSFER_STATUS_COMPLETED,USB_TRANSFER_STATUS_STALL};
typedef struct {unsigned block_size;} usb_disk_t;
typedef struct {size_t data_buffer_size;uint8_t *data_buffer;size_t num_bytes,actual_num_bytes;int bEndpointAddress,device_handle,timeout_ms;void *context,*callback;} usb_transfer_t;
typedef struct {usb_disk_t disk; usb_transfer_t *xfer;int handle;bool disconnected;
    struct {int bulk_in_mps,bulk_in_ep,bulk_out_ep;} config;} msc_device_t;
static usb_disk_t *s_disks[2];static bool s_readonly[2];static uint32_t s_count[2],s_base[2];
static unsigned lba=0,bytes=0,errorAt=0;
static uint8_t data[65536];
int scsi_cmd_read10(msc_device_t *d,const BYTE *dst,uint32_t sector,uint32_t count,uint32_t size){
    assert(size==d->disk.block_size && sector==lba && dst==data+bytes);
    if(bytes==errorAt)return -1;
    if(count*size>8192)return ESP_ERR_NO_MEM;
    lba+=count;bytes+=size*count;return 0;
}
#define scsi_cmd_write10 scsi_cmd_read10
int freed=0,submitted=0;
void *transfer_callback;
size_t usb_round_up_to_mps(size_t size,int mps){return (size+mps-1)/mps*mps;}
int usb_host_transfer_free(usb_transfer_t *t){assert(t);++freed;return 0;}
int usb_host_transfer_alloc(unsigned bytes,unsigned flags,usb_transfer_t **out){(void)bytes;(void)flags;(void)out;return ESP_ERR_NO_MEM;}
int usb_host_transfer_submit(usb_transfer_t *t){assert(t);++submitted;return ESP_OK;}
int wait_for_transfer_done(usb_transfer_t *t){t->actual_num_bytes=t->num_bytes;return USB_TRANSFER_STATUS_COMPLETED;}
'''+disk[disk.index('static DRESULT usb_blocks'):disk.index('static DRESULT usb_disk_ioctl')]+msc[msc.index('esp_err_t msc_bulk_transfer('):msc.index('esp_err_t msc_control_transfer(')]+r'''
int main(void){
    usb_transfer_t xfer={.data_buffer_size=64,.data_buffer=data};
    msc_device_t dev={.disk={512},.xfer=&xfer,.config={64,129,2}};
    s_disks[1]=&dev.disk;s_count[1]=512;s_base[1]=64;
    assert(msc_bulk_transfer(&dev,data,8192,MSC_EP_IN)==ESP_ERR_NO_MEM);
    assert(!freed && dev.xfer==&xfer && "old transfer must survive resize failure");
    dev.disconnected=true;
    assert(msc_bulk_transfer(&dev,data,16,MSC_EP_IN)!=ESP_OK && !submitted);
    dev.disconnected=false;
    for(unsigned size=512;size<=4096;size*=2){
        dev.disk.block_size=size;
        bytes=0;lba=68;errorAt=UINT32_MAX;
        assert(usb_disk_read(1,data,4,sizeof(data)/size)==RES_OK && bytes==sizeof(data));
        s_readonly[1]=true;assert(usb_disk_write(1,data,4,1)==RES_WRPRT);s_readonly[1]=false;
        bytes=0;lba=68;errorAt=8192;
        assert(usb_disk_write(1,data,4,sizeof(data)/size)==RES_ERROR && bytes==8192);
        assert(usb_disk_read(1,data,511,2)==RES_PARERR);
    }
    puts("PASS MSC allocation failure, lost device, GPT read-only, 512-4096 byte sectors, 8 KiB transfers, mid-write stop");
}
'''
with tempfile.TemporaryDirectory() as td:
    exe=Path(td)/'msc'
    subprocess.run(['gcc','-std=gnu17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-x','c','-','-o',exe],input=src,text=True,check=True)
    subprocess.run([exe],cwd=td,check=True)
