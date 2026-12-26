#pragma once
#include <atomic>
#include <driver/gptimer.h>
#include <driver/ledc.h>
#include <soc/ledc_struct.h>
#include <esp_heap_caps.h>
namespace movie {
using Cursor=std::atomic<unsigned>;
// A paused or starved audio queue stops the media clock. Only the ISR
// consumes samples. No PSRAM access or driver calls in the callback.
struct Audio {
 static constexpr unsigned N=8192;
 Cursor pos{0},written{0};
 std::atomic<bool> playing{false};
 uint8_t *ring=nullptr;
 bool pwm=false,enabled=false,running=false;
 gptimer_handle_t clock=nullptr;
 static bool IRAM_ATTR tick(gptimer_handle_t,const gptimer_alarm_event_data_t*,void *ctx){
  auto &s=*static_cast<Audio*>(ctx);
  unsigned n=s.pos;
  unsigned v=128;
  if(s.playing&&n!=s.written){
    v=s.ring[n&(N-1)];
    s.pos=n+1;
  }
  if(s.pwm){
    auto &c=LEDC.channel_group[LEDC_LOW_SPEED_MODE].channel[LEDC_CHANNEL_6];
    c.duty.duty=v<<4;c.conf1.duty_start=1;c.conf0.low_speed_update=1;
  }
  return false;
 }
 bool begin(){
  ring=(uint8_t*)heap_caps_malloc(N,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(!ring)return false;
  if(FL_HAS(PWM)){
   ledc_timer_config_t t={};
   t.speed_mode=LEDC_LOW_SPEED_MODE;t.duty_resolution=LEDC_TIMER_8_BIT;
   t.timer_num=LEDC_TIMER_3;t.freq_hz=125000;t.clk_cfg=LEDC_USE_XTAL_CLK;
   ledc_channel_config_t c={};
   c.gpio_num=FL_PIN(PWM);c.speed_mode=t.speed_mode;c.channel=LEDC_CHANNEL_6;
   c.timer_sel=t.timer_num;c.duty=128;
   pwm=ledc_timer_config(&t)==ESP_OK&&ledc_channel_config(&c)==ESP_OK;
  }
  gptimer_config_t t={};
  t.clk_src=GPTIMER_CLK_SRC_APB;t.direction=GPTIMER_COUNT_UP;
  t.resolution_hz=40000000;t.intr_priority=2;
  gptimer_event_callbacks_t cb={};cb.on_alarm=tick;
  gptimer_alarm_config_t a={};a.alarm_count=1667;a.flags.auto_reload_on_alarm=true;
  if(gptimer_new_timer(&t,&clock)!=ESP_OK||
     gptimer_register_event_callbacks(clock,&cb,this)!=ESP_OK||
     gptimer_set_alarm_action(clock,&a)!=ESP_OK||gptimer_enable(clock)!=ESP_OK)return false;
  enabled=true;
  running=gptimer_start(clock)==ESP_OK;
  return running;
 }
 bool feed(const int16_t *src,unsigned n,int gain){
  unsigned start=written;
  if(start-pos+n>N)return false;
  for(unsigned i=0;i<n;++i)ring[(start+i)&(N-1)]=128+((int32_t(src[i])*gain)>>16);
  written=start+n;
  return true;
 }
 void end(){
  playing=false;
  if(running)gptimer_stop(clock);
  if(enabled)gptimer_disable(clock);
  if(clock)gptimer_del_timer(clock);
  if(pwm){
   ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_6,128);
   ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_6);
  }
  free(ring);
 }
};
}
