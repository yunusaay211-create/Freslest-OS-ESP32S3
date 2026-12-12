#pragma once
#include <esp_err.h>

// After confirmation and a confirmed OTA boot, persist intent and restart cleanly.
esp_err_t factoryResetRequest();
// Boot only, after NVS initialization and before user services or mounts. A
// completed reset restarts the chip. An error must keep normal startup blocked.
esp_err_t factoryResetResume();
