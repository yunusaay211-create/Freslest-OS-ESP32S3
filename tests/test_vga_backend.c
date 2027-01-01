#include <stdio.h>
#include "vga_host.h"
#include "freslest_cursor.h"
#include "../shared_components/freslest_video/freslest_video.c"
static void reset(void){
 assert(!panels);boot_read=started=first_frame_ready=false;output=FRESLEST_DISPLAY_LCD;stored_v2=0;back=1;vsyncs=presentations=0;now_us=last_vsync_us=0;frame_events=last_frame_us=0;pending=false;front=0;host_active=host_selected=host_fb;host_events=true;memset(host_snapshot,0,sizeof(host_snapshot));memset(&callbacks,0,sizeof(callbacks));driver_failure=nvs_failure=0;
}
// Check the physical GPIO routing as well as the bytes delivered to LCD_CAM.
static void check_wiring(void){
 static const int expected[][8]={
  {41,8,13,14,2,42,40,39}, {-1,42,-1,-1,40,-1,-1,39},
  {-1,8,-1,-1,2,-1,-1,39}, {-1,8,13,14,2,42,40,39}
 };
 static uint16_t pixels[640*480];
 for(unsigned mode=0;mode<FRESLEST_VGA_WIRING_COUNT;++mode){
  reset();stored_v2=2;stored_wiring=-1;low_pins=0;stored_fit=100;
  fixture.wiring=mode;
  for(unsigned i=0;i<8;i++)fixture.gpio[FP_D0+i]=expected[mode][i];
  assert(freslest_video_begin()&&freslest_video_wiring()==(freslest_vga_wiring_t)mode);
  for(int bit=0;bit<8;++bit)assert(saved_config.data_gpio_nums[bit]==expected[mode][bit]);
  assert((low_pins&(1ULL<<41))!=0);
  assert(((low_pins&(1ULL<<8))!=0)==(mode==FRESLEST_VGA_39_40_42));
  unsigned red=expected[mode][5]<0?0x80:0xe0, green=expected[mode][2]<0?0x10:0x1c;
  unsigned blue=expected[mode][0]<0?2:3;
  for(unsigned y=0;y<480;++y)for(unsigned x=0;x<640;++x){
   unsigned bar=x/80;
   uint16_t rgb=((bar&4)?0xf800:0)|((bar&2)?0x07e0:0)|((bar&1)?0x001f:0);
   pixels[y*640+x]=__builtin_bswap16(rgb);
  }
  assert(freslest_video_rgb565(pixels,640,480,true,false,0,0));
  for(unsigned n=0;n<8;++n){
   int bus=host_selected[51*640+n*80+63];
   assert(bus==(int)(((n&4)?red:0)|((n&2)?green:0)|((n&1)?blue:0)));
   if(mode==FRESLEST_VGA_39_40_42){
    assert(((bus>>7)&1)==(n>>2));       // GPIO39, R
    assert(((bus>>4)&1)==((n>>1)&1));  // GPIO40, G
    assert(((bus>>1)&1)==(n&1));       // GPIO42, B
   }
  }
  if(mode==FRESLEST_VGA_DAC332){
   // Five-bit blue 7 is just below B0. The adjacent level must set only D0.
   uint16_t navy=__builtin_bswap16((2<<11)|(9<<5)|7);
   for(unsigned i=0;i<640*480;++i)pixels[i]=navy;
   host_frame();assert(freslest_video_rgb565(pixels,640,480,true,false,0,0));
   for(int y=8;y<17;++y)for(int x=8;x<17;++x)assert(host_selected[y*640+x]==4);
   static uint8_t patch[640*480];
   fl_damage_t d={0};fl_damage_add(&d,8,8,9,9);
   vga_convert_regions(patch,pixels,640,480,&d,false,0,0,100);
   for(int y=8;y<17;++y)for(int x=8;x<17;++x)assert(patch[y*640+x]==4);
   pixels[8*640+8]=__builtin_bswap16((2<<11)|(9<<5)|8);
   vga_convert_regions(patch,pixels,640,480,&d,false,0,0,100);
   assert(patch[8*640+8]==5 && patch[8*640+9]==4);
  }
  esp_lcd_panel_del(panel);panel=NULL;fb[0]=fb[1]=NULL;started=false;
 }
 fixture=(fl_board_t)FL_BOARD_DEFAULT;reset();stored_wiring=99;
 freslest_video_boot_output();assert(freslest_video_wiring()==FRESLEST_VGA_DAC332);
 // Legacy NVS can no longer override flash wiring.
 assert(stored_wiring==99&&freslest_video_wiring()==FRESLEST_VGA_DAC332);
}
int main(void){
 reset();stored_preset25175=42;assert(freslest_video_boot_output()==FRESLEST_DISPLAY_LCD);assert(!creates&&stored_preset25175==42); // legacy output=1 is NOT VGA
 boot_read=false;stored_v2=1;assert(freslest_video_boot_output()==FRESLEST_DISPLAY_LCD);
 boot_read=false;stored_v2=2;back=0;assert(freslest_video_boot_output()==FRESLEST_DISPLAY_LCD&&stored_v2==0);back=1;
 assert(!freslest_video_save_output((freslest_display_t)1));assert(!freslest_video_save_output((freslest_display_t)99));
 for(int fail=1;fail<=3;fail++){nvs_failure=fail;assert(!freslest_video_save_output(FRESLEST_DISPLAY_VGA));}nvs_failure=0;
 for(int fail=1;fail<=5;fail++){reset();stored_v2=2;driver_failure=fail;assert(!freslest_video_begin());assert(!panels&&!started&&!fb[0]&&!fb[1]);}
 for(int fail=7;fail<=8;fail++){reset();stored_v2=2;driver_failure=fail;assert(!freslest_video_begin());assert(!panels&&!started&&!fb[0]&&!fb[1]);}
 reset();stored_v2=2;memset(host_fb,0xa5,sizeof(host_fb));assert(freslest_video_begin()&&panels==1);assert(pins&(1ULL<<41));
 const int pins_expected[]={41,8,13,14,2,42,40,39};assert(!memcmp(saved_config.data_gpio_nums,pins_expected,sizeof(pins_expected)));
 assert(saved_config.data_width==8&&saved_config.bits_per_pixel==8&&saved_config.flags.fb_in_psram&&saved_config.num_fbs==2&&saved_config.bounce_buffer_size_px==640*24&&saved_config.dma_burst_size==64);
 assert(saved_config.hsync_gpio_num==47&&saved_config.vsync_gpio_num==48&&saved_config.pclk_gpio_num==-1&&saved_config.de_gpio_num==-1);
 assert(saved_config.timings.pclk_hz==25175000&&saved_config.timings.h_res==640&&saved_config.timings.v_res==480);
 assert(saved_config.timings.hsync_pulse_width==96&&saved_config.timings.hsync_back_porch==48&&saved_config.timings.hsync_front_porch==16);
 assert(saved_config.timings.vsync_pulse_width==2&&saved_config.timings.vsync_back_porch==33&&saved_config.timings.vsync_front_porch==10);
 assert(!saved_config.timings.flags.hsync_idle_low&&!saved_config.timings.flags.vsync_idle_low);
 assert(freslest_video_starting()&&!freslest_video_healthy());
 uint16_t white=0xffff;freslest_video_rgb565(&white,1,1,false,false,0,0);
 assert(host_selected[0]==0&&host_selected[24*640+32]==255&&host_selected[456*640+608]==0);
 host_frame();
 assert(!freslest_video_save_fit(79)&&!freslest_video_save_fit(101)&&!freslest_video_save_fit(91));
 nvs_failure=3;assert(!freslest_video_save_fit(100)&&freslest_video_fit()==90);nvs_failure=0;
 assert(freslest_video_save_fit(100));
 uint16_t raw[]={0xf800,0x07e0,0x001f,0xffff},swap[]={0x00f8,0xe007,0x1f00,0xffff};
 freslest_video_rgb565(raw,2,2,false,false,0,0);
 // Presenting must not mutate the buffer currently being scanned by DMA.
 assert(!memcmp(host_active,host_snapshot,sizeof(host_snapshot)));
 host_frame();
 assert(host_selected[0]==0xe0&&host_selected[639]==0x1c&&host_selected[479*640]==3&&host_selected[640*480-1]==255);
 freslest_video_rgb565(swap,2,2,true,false,0,0);assert(host_selected[0]==0xe0&&host_selected[639]==0x1c&&host_selected[479*640]==3);
 uint8_t indexed[]={1,2,3,4};uint32_t pal[256]={0};pal[1]=0x0000ff;pal[2]=0x00ff00;pal[3]=0xff0000;pal[4]=0xffffff;
 freslest_video_indexed(indexed,2,2,pal,false,0,0);assert(host_selected[0]==0xe0&&host_selected[639]==0x1c&&host_selected[479*640]==3&&host_selected[640*480-1]==255);
 // Uniform palette colors must remain solid. The former Bayer pattern
 // introduced colored dots even into a completely flat source image.
 const uint8_t grayIndex[]={5};
 const unsigned levels[]={32,64,128,192,255};
 const uint8_t codes[]={0x24,0x49,0x92,0xdb,0xff};
 for(unsigned n=0;n<5;n++){
  unsigned level=levels[n];pal[5]=level|(level<<8)|(level<<16);
  freslest_video_indexed(grayIndex,1,1,pal,false,0,0);
  for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)assert(host_selected[y*640+x]==codes[n]);
 }
 pal[5]=0x0000ff;freslest_video_indexed(grayIndex,1,1,pal,false,0,0);assert(host_selected[0]==0xe0);
 pal[5]=0x00ff00;freslest_video_indexed(grayIndex,1,1,pal,false,0,0);assert(host_selected[0]==0x1c);
 // Dedicated Doom protocol uses raw R,G,B triplets, not swapped RGB565.
 static uint8_t doom[320*240],rgb[768];
 rgb[3]=255;rgb[7]=255;rgb[11]=255;rgb[12]=rgb[13]=rgb[14]=255;
 for(int y=0;y<240;y++)for(int x=0;x<320;x++)doom[y*320+x]=1+(x>=160)+2*(y>=120);
 freslest_video_doom_palette(rgb);freslest_video_doom(doom,false,0,0);
 assert(host_selected[0]==0xe0&&host_selected[639]==0x1c&&host_selected[479*640]==3&&host_selected[640*480-1]==255);
 memset(doom,5,sizeof(doom));
 for(unsigned n=0;n<5;n++){
  rgb[15]=rgb[16]=rgb[17]=levels[n];freslest_video_doom_palette(rgb);freslest_video_doom(doom,false,0,0);
  for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)assert(host_selected[y*640+x]==codes[n]);
 }
 // A genuine red damage palette stays red, then a later green palette replaces it.
 rgb[15]=255;rgb[16]=rgb[17]=0;freslest_video_doom_palette(rgb);freslest_video_doom(doom,false,0,0);assert(host_selected[0]==0xe0);
 rgb[15]=0;rgb[16]=255;freslest_video_doom_palette(rgb);freslest_video_doom(doom,false,0,0);assert(host_selected[0]==0x1c);
 for(unsigned fit=80;fit<=100;fit+=5){
  assert(freslest_video_save_fit(fit));memset(doom,4,sizeof(doom));freslest_video_doom(doom,false,0,0);
  unsigned left=(100-fit)*640/200,top=(100-fit)*480/200;
  assert(host_selected[top*640+left]==255&&host_selected[(479-top)*640+639-left]==255);
  if(left)assert(host_selected[0]==0&&host_selected[top*640+left-1]==0&&host_selected[(480-top)*640]==0);
 }
 host_frame();
 uint16_t frame[320*240];for(unsigned i=0;i<320*240;i++)frame[i]=0xffff;
 freslest_video_rgb565(frame,320,240,false,true,0,0);assert(!host_selected[0]&&frame[0]==0xffff&&host_selected[639]==255);
 // Pending frames are immutable if completion stops; timeout drops the new
 // image instead of overwriting a frame the DMA may still own.
 unsigned draws=host_draws;host_events=false;uint8_t snapshot[640*480];memcpy(snapshot,host_selected,sizeof(snapshot));
 int64_t blocked_at=now_us;
 assert(!freslest_video_rgb565(raw,2,2,false,false,0,0));
 assert(now_us==blocked_at&&host_draws==draws&&!memcmp(snapshot,host_selected,sizeof(snapshot)));
 now_us+=100000;
 unsigned restarts=host_restarts;
 assert(!freslest_video_rgb565(raw,2,2,false,false,0,0)&&host_restarts==restarts+1);
 assert(!freslest_video_rgb565(raw,2,2,false,false,0,0)&&host_restarts==restarts+1);
 host_events=true;host_frame();
 driver_failure=6;freslest_video_rgb565(raw,2,2,false,false,0,0);assert(host_draws==draws+1);driver_failure=0;
 freslest_video_rgb565(raw,2,2,false,false,0,0);host_frame();
 static uint16_t desktop[VGA_WIDTH*VGA_HEIGHT];
 desktop[200*VGA_WIDTH+500]=0x1f00; // wire-order blue
 desktop[479*640+639]=0xffff;
 assert(freslest_video_rgb565(desktop,640,480,true,true,639,479));
 assert(host_selected[200*640+500]==3&&!host_selected[479*640+639]);
 host_frame();
 // Compare each accepted partial frame to the full converter, across alternating
 // DMA targets, scaled safe areas, cursor erasure, busy retry and the bottom edge.
 static uint8_t reference[VGA_WIDTH*VGA_HEIGHT];
 for(unsigned fit=80;fit<=100;fit+=5){
  assert(freslest_video_save_fit(fit));
  int oldx=0,oldy=0;
  for(int n=0;n<8;++n){
   int x=n==7?639:(17+79*n), y=n==7?479:(7+52*n);
   desktop[y*640+x]^=0xffff;
   fl_damage_t d={0};fl_damage_add(&d,x,y,1,1);
   fl_damage_add(&d,oldx,oldy,FRESLEST_CURSOR_W,FRESLEST_CURSOR_H);
   fl_damage_add(&d,x,y,FRESLEST_CURSOR_W,FRESLEST_CURSOR_H);
   bool cursor=n%3!=0;
   assert(freslest_video_regions(desktop,640,480,&d,cursor,x,y));
   assert(vga_convert_fit(reference,desktop,640,480,NULL,true,cursor,x,y,fit));
   assert(!memcmp(reference,host_selected,sizeof(reference)));
   assert(!freslest_video_regions(desktop,640,480,&d,cursor,x,y));
   host_frame();oldx=x;oldy=y;
  }
 }
 assert(!freslest_vga_apply(0xffffffff,false));
 // After RGB preview and undo, both buffers must lose their previous palette,
 // even if the next submission reports only a single dirty pixel.
 fl_damage_t corner={0};fl_damage_add(&corner,0,0,1,1);
 for(unsigned k=0;k<4;k++){
  if(!(k&1))assert(freslest_vga_apply(k?VGA_DEFAULT:0x298b0,false));
  assert(freslest_video_regions(desktop,640,480,&corner,false,0,0));
  assert(vga_convert_fit(reference,desktop,640,480,NULL,true,false,0,0,100));
  assert(!memcmp(reference,host_selected,sizeof reference));host_frame();
 }
 // A rejected full-screen diagnostic already overwrote the writable buffer.
 // A one-pixel update must not leak that rejected pattern into the next frame.
 driver_failure=6;assert(!freslest_video_color_test());driver_failure=0;
 assert(freslest_video_regions(desktop,640,480,&corner,false,0,0));
 assert(!memcmp(host_selected,reference,sizeof reference));host_frame();
 // An oversized list forces both buffers to refresh. Its count must never
 // be used to walk either the input array or the stored previous damage.
 assert(freslest_video_regions(desktop,640,480,&corner,false,0,0));host_frame();
 fl_damage_t invalid={.count=FL_DAMAGE_LIMIT+1};
 int pos=350*640+525;
 desktop[pos]^=0xffff;
 assert(vga_convert_fit(reference,desktop,640,480,NULL,true,false,0,0,100));
 for(unsigned k=0;k<2;k++){
  assert(freslest_video_regions(desktop,640,480,k?&corner:&invalid,false,0,0));
  assert(!memcmp(host_selected,reference,sizeof reference));host_frame();
 }
 assert(freslest_vga_apply(0x1aaa2,false) && requested_hz==24000000 && !stored_rgb);
 assert(freslest_vga_apply(VGA_DEFAULT,false) && requested_hz==25175000);
 for(unsigned fit=80;fit<=100;fit+=5){
  assert(freslest_video_save_fit(fit));
  assert(freslest_video_rgb565(desktop,640,480,true,false,0,0));host_frame();
  for(int i=0;i<32;i++){
   int x=(17*i)%221,y=30+i*3,cx=x+20,cy=y+8;
   assert(freslest_video_drag(desktop,x,y,400,280,cx,cy));
   assert(vga_convert_fit(reference,desktop,640,480,NULL,true,true,cx,cy,fit));
   vga_viewport_t v=vga_viewport(fit);
   // Reference edges rounded to the nearest pixel, exact halves to the left.
   fl_rect_t edge={v.x+(x*fit+49)/100,v.y+(y*fit+49)/100,
                   v.x+((x+400)*fit+49)/100,v.y+((y+280)*fit+49)/100};
   outline(reference,edge);
   assert(!memcmp(reference,host_selected,sizeof reference));
   host_frame();
  }
 }
 unsigned count=presentations;freslest_video_rgb565(NULL,1,1,false,false,0,0);freslest_video_rgb565(raw,481,2,false,false,0,0);assert(presentations==count);
 for(int i=0;i<3;i++){now_us+=17000;host_frame();}assert(freslest_video_healthy()&&!freslest_video_starting());
 now_us+=500001;assert(!freslest_video_healthy()&&!freslest_video_starting());
 first_frame_ready=false;started_us=now_us;assert(freslest_video_starting());now_us+=10000000;assert(!freslest_video_starting());
 esp_lcd_panel_del(panel);panel=NULL;fb[0]=fb[1]=NULL;started=false;assert(!panels);
 // Raw color test must bypass source palettes, fit, endian and cursor paths.
 reset();stored_v2=2;right=0;low_memory=true;int attempts=creates;
 assert(freslest_video_begin()&&creates==attempts+2&&saved_config.bounce_buffer_size_px==640*20);
 low_memory=false;right=1;
 const uint8_t bars[]={255,252,31,28,227,224,3,0};
 for(unsigned n=0;n<8;n++)assert(host_selected[100*640+32+n*72+30]==bars[n]);
 for(unsigned n=0;n<8;n++)assert(host_selected[340*640+32+n*72+30]==(1u<<n));
 assert(host_selected[0]==0&&host_selected[479*640+639]==0);
 assert(now_us>=10000000&&stored_v2==2&&stored_fit==100);
 assert(freslest_video_rgb565(&white,1,1,false,false,0,0));host_frame();assert(host_selected[100*640+100]==255);
 back=0;int64_t before=now_us;assert(freslest_video_color_test());assert(now_us-before<1000000);back=1;
 host_events=false;assert(!freslest_video_color_test());host_events=true;host_frame();
 esp_lcd_panel_del(panel);panel=NULL;fb[0]=fb[1]=NULL;started=false;assert(!panels);
 reset();int previous_creates=creates;assert(!freslest_video_color_test()&&creates==previous_creates);
 check_wiring();
 puts("PASS: all VGA wire maps, single-color primaries, flat navy, TFT pin ownership and NVS failure");
 puts("PASS: VGA transport, conversion and direct raw test: boot shortcut, all RGB bits, return to normal frames, BACK exit, stalled DMA and LCD guard");
}
