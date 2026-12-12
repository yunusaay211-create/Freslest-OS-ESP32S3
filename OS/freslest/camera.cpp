#include <WiFi.h>
#include <TJpg_Decoder.h>
#include <esp_heap_caps.h>
#include "gfx.h"
#include "src/freslest/apps.h"
#include "input.h"
#include "src/freslest/fmui_controls.h"
// ================= WIFI =================
static const char* ssid = "FRESLEST_CAM";
static const char* password = "12345678";
static const char* CAM_IP = "192.168.4.1";
static const uint16_t CAM_PORT = 80;

static WiFiClient client;

// ================= BUFFER =================
static constexpr size_t JpegCapacity = 60000;
static uint8_t *jpgBuf = nullptr;

// ================= DRAW =================
static int drawX = 0;
static int drawY = 0;

static int ledLevel = 0; // 0-255
bool tft_output(int16_t x,int16_t y,uint16_t w,uint16_t h,uint16_t* bitmap){
  // TJpgDec already supplies coordinates including the drawJpg origin.
  if(x<0||y<0||x+w>tft.width()||y+h>tft.height()-25)return false;
  tft.pushImage(x,y,w,h,bitmap);return true;
}

// ================= STATE =================
enum CamState
{
  CAM_IDLE,
  CAM_WIFI_CONNECTING,
  CAM_TCP_CONNECTING,
  CAM_READING_LEN,
  CAM_READING_JPG,
  CAM_READY
};

static CamState camState = CAM_IDLE;
static uint32_t camStateMs = 0;

static uint32_t frameLen = 0;
static uint8_t lenBuf[4];
static uint8_t lenRead = 0;
static uint32_t jpgRead = 0;

static bool uiDrawn = false;

// ================= UI =================
static void cameraDrawStatus(const char* line1, const char* line2 = nullptr)
{
  int w=tft.width(),y=tft.height()/2-49;
  tft.fillScreen(TH().bg);
  fmui::panel({12,y,w-24,98},TH().panel);
  fmui::symbol(26,y+10,fmui::Camera,TH().accent,TH().panel);
  fmui::label({58,y+8,w-84,28},"Wi-Fi Camera",TH().accent,TH().panel);
  fmui::label({26,y+40,w-52,22},line1,TH().text,TH().panel);
  if(line2)fmui::label({26,y+65,w-52,22},line2,TH().dim,TH().panel);
}

static void cameraDrawBar()
{
  int y=tft.height()-25,w=tft.width();
  tft.fillRect(0,y,w,25,TH().panel);
  fmui::label({12,y,w-94,25},"Wi-Fi Camera",TH().text,TH().panel);
  fmui::label({w-82,y,70,25},"BACK",TH().accent,TH().panel,fmui::Right);
}

// ================= RESET HELPERS =================
static void cameraResetFrameRead()
{
  frameLen = 0;
  lenRead = 0;
  jpgRead = 0;
}

static void cameraRestartTcp()
{
  client.stop();
  cameraResetFrameRead();
  camState = CAM_TCP_CONNECTING;
  camStateMs = millis();
}
void cameraExit()
{
  if (!jpgBuf) return;
  Serial.println("📴 CAMERA FULL EXIT");

  // 🔌 TCP kapat
  client.stop();

  // 📡 WiFi kapat
  WiFi.disconnect(true, true);
  WiFi.mode(WIFI_OFF);

  // 🧠 state sıfırla
  camState = CAM_IDLE;
  frameLen = 0;
  lenRead = 0;
  jpgRead = 0;

  // 🧼 buffer temizle
  heap_caps_free(jpgBuf);
  jpgBuf = nullptr;

  // 🎥 decoder reset (opsiyonel ama iyi)
  TJpgDec.setCallback(nullptr);

  // 🖥 ekranı tamamen sil
  tft.fillScreen(TFT_BLACK);

  // 🧊 küçük delay (stabilite)
  delay(10);
}
// ================= ENTER =================
void cameraEnter()
{
  if (jpgBuf) cameraExit();
  jpgBuf = static_cast<uint8_t *>(heap_caps_malloc(JpegCapacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!jpgBuf) {
    cameraDrawStatus("Camera needs free PSRAM.");
    return;
  }
  cameraResetFrameRead();
  uiDrawn = false;
  Serial.begin(115200);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);
  delay(50);
  WiFi.begin(ssid, password);

  TJpgDec.setCallback(tft_output);
  TJpgDec.setSwapBytes(false);

  camState = CAM_WIFI_CONNECTING;
}

static bool cameraDecodeFrame(){
  uint16_t w=0,h=0;
  if(TJpgDec.getJpgSize(&w,&h,jpgBuf,frameLen)!=JDR_OK||!w||!h)return false;
  unsigned scale=1;
  while(scale<8&&((w+scale-1)/scale>(unsigned)tft.width()||(h+scale-1)/scale>(unsigned)tft.height()-25))scale*=2;
  unsigned sw=(w+scale-1)/scale,sh=(h+scale-1)/scale;
  if(sw>(unsigned)tft.width()||sh>(unsigned)tft.height()-25)return false;
  drawX=(tft.width()-sw)/2;drawY=(tft.height()-25-sh)/2;
  tft.fillRect(0,0,tft.width(),tft.height()-25,TFT_BLACK);
  TJpgDec.setJpgScale(scale);tft.startWrite();
  TJpgDec.drawJpg(drawX,drawY,jpgBuf,frameLen);
  tft.endWrite();TJpgDec.setJpgScale(1);return true;
}

// ================= LOOP =================
void cameraLoop(uint32_t now)
{
  if (!jpgBuf) return;
  static uint32_t lastDebug = 0;
  // 🔆 LED KONTROL (gönderilecek)
  if (bUp.pressed())
  {
    ledLevel += 20;
    if (ledLevel > 255) ledLevel = 255;
  }

  if (bDown.pressed())
  {
    ledLevel -= 20;
    if (ledLevel < 0) ledLevel = 0;
  }

  // 📡 LED DATA GÖNDER
  static uint32_t lastSend = 0;
  if (millis() - lastSend > 80 && client.connected())
  {
    lastSend = millis();

    uint8_t buf[2] = {0xAA, (uint8_t)ledLevel};
    client.write(buf, 2);
  }

  switch (camState)
  {
    case CAM_WIFI_CONNECTING:
    {
      if (WiFi.status() == WL_CONNECTED)
      {
        Serial.print("🟢 WiFi OK, IP: ");
        Serial.println(WiFi.localIP());

        camState = CAM_TCP_CONNECTING;
        camStateMs = now;
        uiDrawn = false;
        return;
      }

      if (millis() - lastDebug > 2000)
      {
        Serial.println("🟡 WAITING WIFI...");
        lastDebug = millis();
      }

      if (!uiDrawn || (now - camStateMs > 1000))
      {
        cameraDrawStatus("Connecting WiFi...", "Please wait");
        camStateMs = now;
        uiDrawn = true;
      }

      return;
    }

    case CAM_TCP_CONNECTING:
    {
      if (!uiDrawn || (now - camStateMs > 1000))
      {
        cameraDrawStatus("WiFi OK", "Connecting camera...");
        camStateMs = now;
        uiDrawn = true;
      }  

      if (client.connected() || client.connect(CAM_IP, CAM_PORT))
      {
        client.setNoDelay(true);
        Serial.println("🟢 TCP CONNECTED");

        camState = CAM_READING_LEN;
        cameraResetFrameRead();
        cameraDrawStatus("CAM READY");
        cameraDrawBar();
        return;
      }

      if (millis() - lastDebug > 2000)
      {
        Serial.println("🟡 WAITING TCP...");
        lastDebug = millis();
      }

      return;
    }

    case CAM_READING_LEN:
    {
      if (!client.connected())
      {
        Serial.println("❌ TCP LOST (LEN)");
        cameraRestartTcp();
        return;
      }

      int avail = client.available();

      if (avail > 0 && millis() - lastDebug > 500)
      {
        Serial.print("📥 LEN BYTES: ");
        Serial.println(avail);
        lastDebug = millis();
      }

      if (avail <= 0) return;

      while (avail > 0 && lenRead < 4)
      {
        int b = client.read();
        if (b < 0) break;
        lenBuf[lenRead++] = (uint8_t)b;
        avail--;
      }

      if (lenRead < 4) return;

      frameLen =
        ((uint32_t)lenBuf[0]) |
        ((uint32_t)lenBuf[1] << 8) |
        ((uint32_t)lenBuf[2] << 16) |
        ((uint32_t)lenBuf[3] << 24);

      Serial.print("📦 FRAME LEN: ");
      Serial.println(frameLen);

      if (frameLen < 1000 || frameLen > JpegCapacity)
      {
        Serial.print("❌ BAD LEN: ");
        Serial.println(frameLen);

        cameraRestartTcp();
        return;
      }

      jpgRead = 0;
      camState = CAM_READING_JPG;
      return;
    }

    case CAM_READING_JPG:
    {
      if (!client.connected())
      {
        Serial.println("❌ TCP LOST (JPG)");
        cameraRestartTcp();
        return;
      }

      int avail = client.available();

      if (avail > 0 && millis() - lastDebug > 500)
      {
        Serial.print("📥 JPG BYTES: ");
        Serial.println(avail);
        lastDebug = millis();
      }

      if (avail <= 0) return;

      int need = (int)(frameLen - jpgRead);
      int take = (avail < need) ? avail : need;

      if (take > 0)
      {
        int got = client.read(jpgBuf + jpgRead, take);
        if (got > 0)
        {
          jpgRead += got;

          Serial.print("📊 PROGRESS: ");
          Serial.print(jpgRead);
          Serial.print("/");
          Serial.println(frameLen);
        }
      }

      if (jpgRead < frameLen) return;

      Serial.println("🎥 FRAME COMPLETE");

      cameraDecodeFrame();

      cameraDrawBar();

      camState = CAM_READING_LEN;
      cameraResetFrameRead();
      return;
    }

    default:
      return;
  }
}
