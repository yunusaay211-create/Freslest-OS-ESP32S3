#include "freslest_update_launcher.h"
#include "../../gfx.h"
#include "../../input.h"
#include "apps.h"
#include "audio_manager.h"
#include "freslest_update.h"
#include "settings.h"
#include "fmui_controls.h"
#include <LittleFS.h>
#include <cstdlib>
#include <cstring>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <freslest_ota.h>
#include <nvs.h>

bool freslestUpdateRunRequested() {
  if (!freslest_ota_take_update_request())
    return false;
  if (xTaskCreatePinnedToCore(freslest_update_task, "freslest_update", 16384,
                              nullptr, 5, nullptr, 1) == pdPASS) {
    vTaskDelete(nullptr);
    return true;
  }
  Serial.println("E303: Cannot allocate updater task. Retry from the menu.");
  return false;
}
void freslestUpdateEnter() {
  tft.fillScreen(TH().bg);
  drawHeader("Freslest Update");
  clearBody();
  drawFooter("OK Retry", "BACK Menu");
  int w=tft.width()-40;
  fmui::panel({20,62,w,42},TH().panel);
  fmui::symbol(30,71,fmui::Update,TH().accent,TH().panel);
  fmui::label({64,62,w-54,42},"Opening USB Update",TH().text,TH().panel);
  fmui::mono({20,118,w,16},"Switching the native USB port to host mode.",TH().text,TH().bg);
  fmui::mono({20,142,w,16},"Insert a USB drive containing a Freslest ZIP.",TH().dim,TH().bg);
  esp_err_t e = freslest_ota_request_update();
  if(e!=ESP_OK){
    if(!freslest_ota_ready())fmui::mono({20,184,w,18},"Startup check: wait 10 seconds, then press OK.",TFT_RED,TH().bg);
    else fmui::format({20,184,w,18},TFT_RED,TH().bg,"Cannot start updater: %s",esp_err_to_name(e));
    return;
  }
  gfxPresent();
  settingsSave();
  audioStop();
  for (int i = 0; i < 8; i++) {
    audioUpdate(millis());
    delay(110);
  }
  LittleFS.end();
  tft.endWrite();
  ESP.restart();
}
void freslestUpdateLoop(uint32_t now) {
  (void)now;
  if (bBack.pressed()) {
    enterApp(APP_MENU);
    drawMenuFull();
    return;
  }
  if (bOk.pressed())
    freslestUpdateEnter();
}
