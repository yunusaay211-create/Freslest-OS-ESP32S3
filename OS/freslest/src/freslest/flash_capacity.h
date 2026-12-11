#pragma once

#include <stdint.h>

#ifdef ESP_PLATFORM
#include <esp_flash.h>
#endif

inline uint32_t systemFlashBytes() {
#ifdef ESP_PLATFORM
    static const uint32_t detected=[] {
        uint32_t bytes=0;
        return esp_flash_get_physical_size(nullptr,&bytes)==ESP_OK ? bytes : 0u;
    }();
    return detected;
#else
    return 0;
#endif
}
