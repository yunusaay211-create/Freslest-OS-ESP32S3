#include "network_update.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "apps.h"
#include "fmui_controls.h"
#include "system_labels.h"
#include "audio_manager.h"
#include "desktop.h"
#include "ota_identity.h"
#include "frestore_package.h"
#include "freslest_update.h"
#include "system_status.h"
#include <ctime>
#include <WiFi.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <mbedtls/md.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freslest_ota.h>

namespace {
#if defined(FRESLEST_UPDATE_VGA_PROFILE)
constexpr const char *Profile = "vga";
#elif FRESLEST_LCD_MODEL == 9341
constexpr const char *Profile = "ili9341";
#else
constexpr const char *Profile = "ili9488";
#endif

enum class Page { Ready, Checking, Available, Installing, Error, Current };
enum class Transfer { Download, Cancelled, Flash };
Page page = Page::Ready;
// Auto-discovery is restricted to the official HTTPS origin and the
// pinned publisher. A manually configured legacy store cannot redirect OTA.
constexpr char Origin[]="https://freslest-updates.cladthrush8.chatgpt.site";
constexpr char PublisherKey[]="MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAELR/vsepmjVTyjgUT6B8u83em1MPpCQRySypcxrYr/S4eDK4WxSDDJg88YgoJATx0iXIQ4v4r0WZrd4K7/yg6AQ==";
bool silent=false, noUpdate=false,doom=false;
char doomVersion[33]="0.0";
void readDoomVersion(){
    const auto *part=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_2,"doom");
    esp_app_desc_t desc{};
    strcpy(doomVersion,"0.0");
    if(part && part->address==0x20000 && part->size==FRESLEST_DOOM_SLOT_SIZE &&
       esp_ota_get_partition_description(part,&desc)==ESP_OK &&
       !strncmp(desc.project_name,"freslest_doom_s3",sizeof(desc.project_name))){
        memcpy(doomVersion,desc.version,32);doomVersion[32]=0;
    }
}
const char *installedVersion(){return doom?doomVersion:esp_app_get_description()->version;}
uint32_t nextCheck=0;
frestore::OsUpdate offer;
char error[96];
std::atomic<Transfer> transfer{Transfer::Download};
std::atomic<unsigned> percent{0};
std::atomic<bool> finished{false};
bool succeeded = false;
unsigned drawnPercent = 0;
Transfer drawnTransfer = Transfer::Download;

bool fail(const char *message) {
    snprintf(error, sizeof(error), "%s", message);
    return false;
}

// The v2 gateway returns a short JSON error. Never display or log arbitrary
// server text, device identity, or request proofs.
const char *denialReason(esp_http_client_handle_t client, int64_t bytes) {
    char reply[128];
    if (bytes > 0 && bytes < int64_t(sizeof(reply)) &&
        esp_http_client_read_response(client, reply, int(bytes)) == bytes) {
        reply[bytes] = 0;
        if (!strcmp(reply, R"({"error":"Bu OS sürümü tanınmıyor."})"))
            return "403: OS build not registered.";
        if (!strcmp(reply, R"({"error":"Freslest OS doğrulanamadı."})"))
            return "403: OS build does not match.";
        if (!strcmp(reply, R"({"error":"Erişim kapalı."})"))
            return "403: Card access disabled.";
        if (!strcmp(reply, R"({"error":"Geçersiz OS profili."})"))
            return "403: Invalid OS profile.";
        if (!strcmp(reply, R"({"error":"Freslest OS kurulumu gerekli."})"))
            return "403: OS installation required.";
    }
    return "403: Card access denied.";
}

bool download(const char *suffix, uint8_t *data, size_t capacity, size_t &received, bool firmware) {
    received = 0;
    char url[200];
    const int length=snprintf(url,sizeof(url),"%s/v2/%s/%s/%s",Origin,doom?"doom":"os",Profile,suffix);
    if(length<0 || size_t(length)>=sizeof(url))return fail("Invalid update path.");
    ota::Proof proof{};
    if(WiFi.status()!=WL_CONNECTED || !ota::signRequest(url+sizeof(Origin)-1,time(nullptr),proof))
        return fail("Unable to sign the card request.");
    // Bind this fresh device signature to the installed application build.
    const auto *appInfo=esp_app_get_description();
    uint8_t mac[32];
    char buildProof[65];
    if(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
            appInfo->app_elf_sha256,32,reinterpret_cast<const uint8_t *>(proof.signature),128,mac))
        return fail("Cannot verify firmware identity.");
    ota::hex(mac,32,buildProof);
    esp_http_client_config_t config{};
    config.url = url;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.disable_auto_redirect = true;
    config.timeout_ms = 6000;
    config.buffer_size = 2048;
    // The signed OS and Doom requests exceed the 512-byte default TX buffer.
    config.buffer_size_tx = 2048;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return fail("Cannot allocate the HTTPS connection.");
    bool ok = false;
    fail("HTTPS connection failed. Check Wi-Fi, DNS and the clock.");
    const bool headers=esp_http_client_set_header(client,"X-Freslest-Key",proof.key)==ESP_OK &&
        esp_http_client_set_header(client,"X-Freslest-Time",proof.timestamp)==ESP_OK &&
        esp_http_client_set_header(client,"X-Freslest-Nonce",proof.nonce)==ESP_OK &&
        esp_http_client_set_header(client,"X-Freslest-OS",buildProof)==ESP_OK &&
        esp_http_client_set_header(client,"X-Freslest-Version",appInfo->version)==ESP_OK &&
        esp_http_client_set_header(client,"X-Freslest-Proof",proof.signature)==ESP_OK;
    if (headers && esp_http_client_open(client, 0) == ESP_OK) {
        const int64_t bytes = esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        if (status == 403) {
            fail(denialReason(client, bytes));
            ESP_LOGE("OTA", "%s %s OS %s - %s", doom ? "doom" : "os", Profile, appInfo->version, error);
        }
        else if (status == 401) fail("Check the system clock and retry.");
        else if (status == 404 && !firmware) noUpdate=true;
        else if (status != 200) fail("Update server returned an error.");
        else if (bytes <= 0 || bytes > (int64_t)capacity ||
                 (firmware && bytes != (int64_t)capacity) || esp_http_client_is_chunked_response(client))
            fail("Invalid update response size.");
        else {
            const size_t total = bytes;
            const int64_t deadline = esp_timer_get_time() + (firmware ? 75000000 : 15000000);
            while (received < total && transfer.load() != Transfer::Cancelled && esp_timer_get_time() < deadline) {
                const int count = esp_http_client_read(client, reinterpret_cast<char *>(data + received),
                                                       std::min<size_t>(4096, total - received));
                if (count <= 0) break;
                received += count;
                percent.store((received * (firmware ? 25 : 100)) / total);
            }
            ok = received == total && esp_http_client_is_complete_data_received(client);
            if (!ok) fail("Update download interrupted. Try again.");
        }
    }
    esp_http_client_cleanup(client);
    if (transfer.load() == Transfer::Cancelled) return fail("Download cancelled.");
    return ok;
}

bool check() {
    char manifest[frestore::OsManifestBytes];
    size_t length;
    if (!download("manifest", reinterpret_cast<uint8_t *>(manifest), sizeof(manifest), length, false))
        return false;
    bool wrongLayout = false;
    if (!frestore::parseOsUpdate(manifest, length, PublisherKey, Profile, offer, doom, &wrongLayout))
        return fail(wrongLayout ? "Wrong Flash layout. Only A/B v3 is supported."
                                : "Update signature or compatibility check failed.");
    if (!frestore::newerOsVersion(offer.version, installedVersion())){
        noUpdate=true;
        return false;
    }
    return true;
}

bool install() {
    auto *image = static_cast<uint8_t *>(heap_caps_malloc(offer.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!image) return fail("Not enough PSRAM to verify this update.");
    char hash[65];
    ota::hex(offer.digest,sizeof(offer.digest),hash);
    size_t length;
    bool ok = download(hash, image, offer.size, length, true);
    if (ok) {
        Transfer expected = Transfer::Download;
        if (!transfer.compare_exchange_strong(expected, Transfer::Flash)) ok = fail("Download cancelled.");
    }
    if (ok) {
        freslest_update_package package{};
        package.target = doom?FRESLEST_UPDATE_DOOM:FRESLEST_UPDATE_OS;
        package.image_size = offer.size;
        strcpy(package.version, offer.version);
        memcpy(package.sha256, offer.digest, sizeof(package.sha256));
        ok = (doom?freslest_update_stage_doom:freslest_update_stage_os)(image, length, &package,
            [](unsigned value, const char *) { percent.store(value); }, error, sizeof(error));
    }
    heap_caps_free(image);
    return ok;
}

void worker(void *installing) {
    succeeded = installing ? install() : check();
    finished.store(true, std::memory_order_release);
    vTaskDelete(nullptr);
}

void text(int y,const char *message,int end=0) {
    if(!end)end=tft.height()-60;
    message=uiLabel(message);
    int width=tft.width()-40;
    while(*message && y+12<=end){
        fmui::mono({20,y,width,12},message,TH().text,TH().bg);
        message+=uiPrefix(message,width/6);
        y+=12;
    }
}

bool active() {return page==Page::Checking || page==Page::Installing;}

void draw() {
    tft.fillScreen(TH().bg);
    drawHeader(doom?"Doom Wi-Fi Update":"Wi-Fi Update");
    drawFooter(active() ? "Network update in progress" : uiLabel("FIRE: Doom / OS"), "BACK Close / Cancel");
    int w=tft.width()-40;
    if (page == Page::Available) {
        // Keep the complete offer between header and footer on a 320x240 LCD.
        char title[48];
        snprintf(title,sizeof(title),doom?"DOOM %s":"FRESLEST OS %s",offer.version);
        fmui::label({20,46,w,22},title,TH().text,TH().bg,fmui::Center);
#if FRESLEST_LCD_MODEL == 9341
        const char *model="ILI9341 + VGA";
#else
        const char *model="ILI9488 + VGA";
#endif
        fmui::label({20,68,w,18},model,TH().accent,TH().bg,fmui::Center);
        fmui::button({20,90,w,28},uiLabel(doom?"Update Doom":"Update"),true);
        fmui::label({20,123,w,18},uiLabel(doom?"Single Doom slot. Keep power on.":"Release notes"),TH().accent,TH().bg);
        text(144,offer.notes[0]?offer.notes:"Signed system update",tft.height()-48);
        fmui::format({20,tft.height()-46,w,20},TH().text,TH().bg,uiLabel("Installed %s  /  %u KiB"),
                     installedVersion(),unsigned((offer.size+1023)/1024));
        return;
    }
    fmui::panel({16,46,w+8,28},TH().panel);
    fmui::format({22,46,w-4,28},TH().accent,TH().panel,uiLabel(doom?"Doom %s  |  %s":"Installed OS: %s  |  Profile: %s"),installedVersion(),Profile);
    if (active()) {
        drawnPercent = percent.load();
        drawnTransfer = transfer.load();
        text(94, page == Page::Checking ? "Checking for signed updates..." :
                 drawnTransfer == Transfer::Flash ? "Verifying and installing. Keep power connected." :
                 drawnTransfer == Transfer::Cancelled ? "Cancelling download..." : "Downloading verified release...");
        fmui::meter({20,126,w,10},drawnPercent,100);
        fmui::format({20,140,w,20},TH().accent,TH().bg,"%u%%",unsigned(drawnPercent));
        return;
    }
    if (page == Page::Error) text(88, error);
    else if(page==Page::Current)text(88,"No newer signed version available.");
    else text(88,"Waiting for Wi-Fi and time sync.");

    const int y = tft.height() - 60;
    fmui::button({20,y-34,w,26},uiLabel(doom?"Freslest OS":"Doom Update"),false);
    fmui::button({20,y,w,27},uiLabel("Check for updates"),true);
}

void start(bool installing, bool background=false) {
    if(background)doom=false;
    silent=background;
    noUpdate=false;
    struct tm clock{};
    char fingerprint[17];
    if(!frestore::fingerprint(PublisherKey,fingerprint)){
        fail("Invalid publisher public key.");
        page=Page::Error;
    } else if(WiFi.status()!=WL_CONNECTED || !rtcGetLocal(clock)) {
        page=Page::Ready;
    } else if(installing && !freslest_ota_inactive_os()){
        fail("Startup check in progress. Try again shortly.");
        page=Page::Error;
    } else {
        page=installing?Page::Installing:Page::Checking;
        percent.store(0);
        transfer.store(Transfer::Download);
        finished.store(false);
        if (xTaskCreatePinnedToCore(worker, "network_ota", 14336, installing ? &offer : nullptr,
                                   2, nullptr, 0) != pdPASS) {
            fail("Not enough RAM to start the update task.");
            page = Page::Error;
        }
    }
    if(!background)draw();
}
} // namespace

void networkUpdatePoll() {
    // Only the foreground button may request an image. While idle, fetch
    // the signed manifest and refresh the card's last-seen time.
    const uint32_t now=millis();
    if(silent && active() && finished.load(std::memory_order_acquire)){
        nextCheck=now+((succeeded || noUpdate)?600000u:60000u);
        silent=false;
        page=Page::Ready;
    }
    if(app!=APP_MENU || active())return;
    if(WiFi.status()!=WL_CONNECTED){nextCheck=0;return;}
    if(now<15000 || (nextCheck && int32_t(now-nextCheck)<0))return;
    nextCheck=now+60000;
    struct tm clock{};
    if(rtcGetLocal(clock))start(false,true);
}

void networkUpdateEnter() {
    silent=false;
    if(!active()){doom=false;start(false);}
    else draw();
}

void networkUpdateLoop() {
    if (active()) {
        if (!finished.load(std::memory_order_acquire)) {
            if (bBack.pressed()) {
                Transfer expected = Transfer::Download;
                transfer.compare_exchange_strong(expected, Transfer::Cancelled);
            }
            if (drawnPercent != percent.load() || drawnTransfer != transfer.load()) draw();
            return;
        }
        if (succeeded && page == Page::Installing) {
            text(170,doom?"Doom verified. Restarting.":"Verified. Restarting to test the new OS.");
            settingsSave();
            audioStop();
            gfxPresent();
            delay(350);
            ESP.restart();
            return;
        }
        page = noUpdate?Page::Current:succeeded?Page::Available:Page::Error;
        draw();
        return;
    }
    if (bBack.pressed()) {
        if (!desktopCloseModal()) enterApp(APP_APPS);
        return;
    }
    const bool available=page==Page::Available;
    if(bFire.pressed() || (!available && usbInputHit(20,tft.height()-94,tft.width()-40,26))){
        doom=!doom;
        if(doom)readDoomVersion();
        offer={};start(false);return;
    }
    if(bOk.pressed() || usbInputHit(20,available?90:tft.height()-60,tft.width()-40,available?28:27)){
        start(page==Page::Available);
    } else if(page==Page::Ready) {
        static uint32_t last=0;
        if(millis()-last>=1200){
            last=millis();
            struct tm clock{};
            if(WiFi.status()==WL_CONNECTED && rtcGetLocal(clock))start(false);
        }
    }
}
