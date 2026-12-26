#include "storage_init.h"
#include "../../gfx.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include <esp_partition.h>
namespace {
const char *status = "Not mounted";
constexpr char sdRoot[] = "/sd";
portMUX_TYPE sdGate = portMUX_INITIALIZER_UNLOCKED;
uint64_t sdIdentity = 0;
unsigned sdUsers = 0;
bool probing = false, busReady = false, driverMounted = false;
uint32_t lastProbe = 0;

// A sector fingerprint can detect some media changes but is not a CID.
// Keep that fallback strictly read-only, including terminal and store writes.
constexpr uint64_t uncertain = uint64_t(1)<<63;
uint64_t fingerprint(const uint8_t *data,unsigned n) {
  uint64_t id=14695981039346656037ULL;
  for(unsigned i=0;i<n;i++)id=(id^data[i])*1099511628211ULL;
  id &= ~uncertain;
  return id?id:1;
}
uint64_t physicalIdentity() {
  uint8_t cid[16];
  return SD.readCID(cid)?fingerprint(cid,sizeof(cid)):0;
}
uint64_t readOnlyIdentity(){
  uint8_t sector[512];
  return SD.readRAW(sector,0)?(uncertain|fingerprint(sector,sizeof(sector))):0;
}
uint64_t mountCard() {
  driverMounted = SD.begin(PIN_SD_CS, SPI, 4000000, sdRoot, 6, false, true);
  if (!driverMounted) return 0;
  for (unsigned attempt=0; attempt<3; ++attempt) {
    if (uint64_t id=physicalIdentity()) return id;
    delay(20);
  }
  return readOnlyIdentity();
}
void probe(void *) {
  uint64_t oldId = freslestSdIdentity(), newId = 0;
  if (oldId) {
    uint64_t id=physicalIdentity();
    if (id==oldId) newId=oldId;
    else if(!id && (oldId&uncertain) && readOnlyIdentity()==oldId)newId=oldId;
    // A change (including a recovered CID) requires a fresh mount.
  } else {
    // No leases can be granted while absent. Remount only after all file
    // handles from the previous medium have closed.
    if (driverMounted) SD.end();
    newId = mountCard();
  }
  portENTER_CRITICAL(&sdGate);
  sdIdentity = newId; probing = false;
  portEXIT_CRITICAL(&sdGate);
  vTaskDelete(nullptr);
}
bool blank(const esp_partition_t *p) {
  if (!p || p->address != 0xdb0000 || p->size != 0x50000)
    return false;
  uint8_t block[1024];
  for (size_t offset = 0; offset < p->size; offset += sizeof(block)) {
    if (esp_partition_read(p, offset, block, sizeof(block)) != ESP_OK)
      return false;
    for (uint8_t byte : block)
      if (byte != 0xff)
        return false;
    delay(1);
  }
  return true;
}
} // namespace
bool freslestStorageEnsure() {
  if (LittleFS.totalBytes() ||
      LittleFS.begin(false, "/littlefs", 10, "spiffs")) {
    status = "Ready";
    return true;
  }
  const esp_partition_t *p = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
  if (!p)
    status = "E101: ROM partition missing";
  else if (!blank(p))
    status = "E102: ROM storage unreadable; files kept";
  else if (!LittleFS.begin(true, "/littlefs", 10, "spiffs"))
    status = "E103: Cannot initialize empty storage";
  else {
    status = "Ready";
    return true;
  }
  Serial.printf("Storage: %s\n", status);
  return false;
}
const char *freslestStorageStatus() { return status; }

void freslestSdBegin() {
  if(!FL_HAS(SD))return;
  // Enter SD SPI mode with the TFT deselected before the first LCD transfer.
  // LovyanGFX later uses this same Arduino SPI bus and transaction mutex.
  if(FL_HAS(LCD)){
    pinMode(PIN_TFT_CS, OUTPUT);
    digitalWrite(PIN_TFT_CS, HIGH);
  }
  busReady = SPI.begin(PIN_TFT_SCK, PIN_SD_MISO, PIN_TFT_MOSI);
  sdIdentity = busReady ? mountCard() : 0;
  lastProbe = millis();
  Serial.println(sdIdentity ? "SD SPI: mounted /sd" : "SD SPI: waiting for a card");
}

uint64_t freslestSdIdentity() {
  portENTER_CRITICAL(&sdGate);
  uint64_t id = sdIdentity;
  portEXIT_CRITICAL(&sdGate);
  return id;
}
bool freslestSdMounted() { return freslestSdIdentity() != 0; }
bool freslestSdReadOnly(){return (freslestSdIdentity()&uncertain)!=0;}
bool freslestSdProbing(){
  portENTER_CRITICAL(&sdGate);
  bool running=probing;
  portEXIT_CRITICAL(&sdGate);
  return running;
}
bool freslestSdAcquire() {
  portENTER_CRITICAL(&sdGate);
  bool ok = sdIdentity != 0 && !probing;
  if (ok) ++sdUsers;
  portEXIT_CRITICAL(&sdGate);
  return ok;
}
void freslestSdRelease() {
  portENTER_CRITICAL(&sdGate);
  if(sdUsers)--sdUsers;
  portEXIT_CRITICAL(&sdGate);
}
bool freslestSdVerify(uint64_t expected) {
  return expected && expected == freslestSdIdentity() && expected == ((expected&uncertain)?readOnlyIdentity():physicalIdentity());
}
void freslestSdPoll(uint32_t now) {
  if (!busReady || now - lastProbe < 3000u) return;
  portENTER_CRITICAL(&sdGate);
  bool start = !probing && !sdUsers;
  if (start) probing = true;
  portEXIT_CRITICAL(&sdGate);
  if (!start) return;
  lastProbe = now;
  if (xTaskCreate(probe, "sdProbe", 4096, nullptr, 1, nullptr) != pdPASS) {
    portENTER_CRITICAL(&sdGate); probing = false; portEXIT_CRITICAL(&sdGate);
  }
}
const char *freslestSdRoot() { return sdRoot; }
