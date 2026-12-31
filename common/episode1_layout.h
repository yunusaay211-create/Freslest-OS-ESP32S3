// Serialized metadata only. The installer converts the owner's IWAD locally.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "esp_partition.h"
#include "flash_layout.h"

#define FRESLEST_E1_BYTES 4042224u
#define FRESLEST_E1_LUMPS 1343u
#define FRESLEST_E1_CRC 0x7d50b44bu

static inline const esp_partition_t *freslest_episode1_partition(void) {
    const esp_partition_t *p = esp_partition_find_first(
        (esp_partition_type_t)0x42, (esp_partition_subtype_t)0x06, "wad");
    uint32_t header[3];
    // Both ESP32-S3 and the IWAD header use little-endian integers.
    if (!p || p->address != FRESLEST_WAD_ADDR || p->size != FRESLEST_WAD_SIZE ||
        esp_partition_read(p, 0, header, sizeof header) != ESP_OK ||
        memcmp(header, "IWAD", 4) || header[1] != FRESLEST_E1_LUMPS ||
        header[2] != FRESLEST_E1_BYTES - 16u * FRESLEST_E1_LUMPS)
        return NULL;
    return p;
}
