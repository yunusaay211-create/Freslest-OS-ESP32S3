#pragma once
#include "host_idf.h"
#define ESP_PARTITION_TYPE_DATA 1
#define heap_caps_free free
typedef struct { size_t size; } esp_partition_t;
const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name);
int esp_partition_read(const esp_partition_t *p, size_t pos, void *target, size_t n);
int esp_partition_write(const esp_partition_t *p, size_t pos, const void *src, size_t n);
int esp_partition_erase_range(const esp_partition_t *p, size_t pos, size_t n);
