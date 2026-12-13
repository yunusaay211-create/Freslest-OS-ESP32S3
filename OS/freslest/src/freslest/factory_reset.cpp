#include "factory_reset.h"
#include "fl_board.h"
#include <cstdio>
#include <cstring>
#include <esp_flash.h>
#include <esp_littlefs.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freslest_ota.h>
#include <nvs.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
extern const unsigned char guideStart[] asm("_binary_PUT_NES_ROMS_HERE_txt_start");
extern const unsigned char guideEnd[] asm("_binary_PUT_NES_ROMS_HERE_txt_end");
}

namespace {
constexpr char journal[] = "fl_reset";
constexpr char intentKey[] = "pending";
constexpr uint32_t intentV1 = 0x46525301;
constexpr char mountPath[] = "/fl-reset";
constexpr char guidePath[] = "/fl-reset/games/nes/PUT_NES_ROMS_HERE.txt";

// Keep unknown namespaces, PHY calibration and the fl_update boot/rollback journal.
// The last two namespaces hold driver network configuration and Bluedroid pairing data.
constexpr const char *userNamespaces[] = {
    "freslest", "fl_ble", "fl_notice", "fl_safe", "fl_store", "fl_usb", "fl_video",
    "nvs.net80211", "bt_config.conf", "fl_setup"
};

struct Targets { const esp_partition_t *files; const esp_partition_t *saves; const esp_partition_t *board; };

const esp_partition_t *dataPartition(esp_partition_subtype_t subtype, const char *label, size_t address, size_t size) {
    const auto *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, subtype, label);
    if (!p || p->flash_chip != esp_flash_default_chip || p->readonly ||
        p->address != address || p->size != size || p->erase_size != 4096) return nullptr;
    return p;
}

esp_err_t targets(Targets &out) {
    if (!freslest_ota_layout_valid() ||
        !dataPartition(ESP_PARTITION_SUBTYPE_DATA_NVS, NVS_DEFAULT_PART_NAME, 0x9000, 0x6000))
        return ESP_ERR_INVALID_STATE;
    out.files = dataPartition(ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs", 0xdb0000, 0x50000);
    out.saves = dataPartition(static_cast<esp_partition_subtype_t>(0x40), "saves", 0xe00000, 0x200000);
    // Earlier A/B v2 tables do not have this sector.
    if (esp_partition_find_first(ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(FB_SUBTYPE), FB_NAME)) {
        out.board = dataPartition(static_cast<esp_partition_subtype_t>(FB_SUBTYPE), FB_NAME, FB_ADDRESS, FB_SECTOR);
        if (!out.board) return ESP_ERR_INVALID_STATE;
    }
    return out.files && out.saves ? ESP_OK : ESP_ERR_INVALID_STATE;
}

esp_err_t pending(bool &present) {
    present = false;
    nvs_handle_t h;
    esp_err_t e = nvs_open(journal, NVS_READONLY, &h);
    if (e == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (e != ESP_OK) return e;
    uint32_t value = 0;
    e = nvs_get_u32(h, intentKey, &value);
    nvs_close(h);
    if (e == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (e != ESP_OK) return e;
    if (value != intentV1) return ESP_ERR_INVALID_VERSION;
    present = true;
    return ESP_OK;
}

esp_err_t mark(bool set) {
    nvs_handle_t h;
    esp_err_t e = nvs_open(journal, NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    e = set ? nvs_set_u32(h, intentKey, intentV1) : nvs_erase_key(h, intentKey);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) return e;
    bool present;
    e = pending(present);
    return e == ESP_OK && present != set ? ESP_ERR_INVALID_STATE : e;
}

esp_err_t firstEntry(const char *name) {
    nvs_iterator_t it = nullptr;
    esp_err_t e = nvs_entry_find(NVS_DEFAULT_PART_NAME, name, NVS_TYPE_ANY, &it);
    nvs_release_iterator(it);
    return e;
}

esp_err_t clearNamespace(const char *name) {
    esp_err_t e = firstEntry(name);
    if (e == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (e != ESP_OK) return e;
    nvs_handle_t h;
    e = nvs_open(name, NVS_READWRITE, &h);
    if (e != ESP_OK) return e;
    e = nvs_erase_all(h);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) return e;
    e = firstEntry(name);
    if (e == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    return e == ESP_OK ? ESP_ERR_INVALID_STATE : e;
}

esp_err_t eraseAndVerify(const esp_partition_t *part) {
    constexpr size_t group = 0x10000;
    uint8_t bytes[1024];
    for (size_t start = 0; start < part->size; start += group) {
        size_t size = part->size - start;
        if (size > group) size = group;
        esp_err_t e = esp_partition_erase_range(part, start, size);
        if (e != ESP_OK) return e;
        for (size_t pos = 0; pos < size; pos += sizeof(bytes)) {
            e = esp_partition_read_raw(part, start + pos, bytes, sizeof(bytes));
            if (e != ESP_OK) return e;
            for (uint8_t byte : bytes) if (byte != 0xff) return ESP_ERR_INVALID_CRC;
        }
        vTaskDelay(1);
    }
    return ESP_OK;
}

esp_err_t writeGuide() {
    if (mkdir("/fl-reset/games", 0755) != 0 || mkdir("/fl-reset/games/nes", 0755) != 0)
        return ESP_FAIL;
    FILE *f = fopen(guidePath, "wb");
    if (!f) return ESP_FAIL;
    const size_t size = guideEnd - guideStart;
    bool ok = fwrite(guideStart, 1, size, f) == size && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = false;
    return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t verifyGuide() {
    FILE *f = fopen(guidePath, "rb");
    if (!f) return ESP_FAIL;
    bool ok = true;
    for (const unsigned char *p = guideStart; p != guideEnd && ok; ++p) ok = fgetc(f) == *p;
    ok = ok && fgetc(f) == EOF && !ferror(f);
    if (fclose(f) != 0) ok = false;
    return ok ? ESP_OK : ESP_ERR_INVALID_CRC;
}

esp_err_t factoryFiles(const esp_partition_t *files) {
    esp_err_t e = esp_littlefs_format_partition(files);
    if (e != ESP_OK) return e;
    esp_vfs_littlefs_conf_t conf{};
    conf.base_path = mountPath;
    conf.partition = files;
    for (unsigned pass = 0; pass < 2; ++pass) {
        conf.read_only = pass == 1;
        e = esp_vfs_littlefs_register(&conf);
        if (e != ESP_OK) return e;
        e = pass == 0 ? writeGuide() : verifyGuide();
        esp_err_t unmount = esp_vfs_littlefs_unregister_partition(files);
        if (e != ESP_OK) return e;
        if (unmount != ESP_OK) return unmount;
    }
    return ESP_OK;
}
} // namespace

esp_err_t factoryResetRequest() {
    Targets t{};
    if (!freslest_ota_ready()) return ESP_ERR_INVALID_STATE;
    esp_err_t e = targets(t);
    if (e != ESP_OK) return e;
    bool already;
    e = pending(already);
    if (e != ESP_OK || already) return e;
    return mark(true);
}

esp_err_t factoryResetResume() {
    bool requested;
    esp_err_t e = pending(requested);
    if (e != ESP_OK || !requested) return e;
    Targets t{};
    e = targets(t);
    if (e != ESP_OK) return e;
    if (esp_littlefs_partition_mounted(t.files)) return ESP_ERR_INVALID_STATE;
    e = eraseAndVerify(t.saves);
    if (e == ESP_OK) e = eraseAndVerify(t.files);
    if (e == ESP_OK) e = factoryFiles(t.files);
    if (e != ESP_OK) return e;
    for (const char *name : userNamespaces) {
        e = clearNamespace(name);
        if (e != ESP_OK) return e;
    }
    if (t.board && (e = eraseAndVerify(t.board)) != ESP_OK) return e;
    e = mark(false);
    if (e == ESP_OK) esp_restart();
    return e;
}
