// The recovery UI reads this record before the OTA component starts.
#pragma once
#include <stdint.h>
#define FRESLEST_JOURNAL_KEY "journal3"
#define FRESLEST_JOURNAL_SCHEMA 3
#define FRESLEST_JOURNAL_MAGIC 0x46524f54u
typedef struct {
  uint32_t magic;
  uint8_t schema, mode, source, target, active, previous, reserved[2];
} freslest_ota_journal;
