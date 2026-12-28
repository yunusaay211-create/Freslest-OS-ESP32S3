#pragma once
#include <cerrno>
#include <cstdint>
#include <dirent.h>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <cstdio>
#else
#include <mutex>
#endif

namespace storage {
// Drive selection + registration in IDF 5.4 aren't atomic. Take a volume
// lease first, this mutex only for FatFs lifecycle, then the SPI transaction
// lock inside the driver. Never wait here with a portMUX or in a USB callback.
class FatLifecycle {
#ifdef ESP_PLATFORM
    static SemaphoreHandle_t gate() {
        static StaticSemaphore_t buffer;
        static SemaphoreHandle_t handle=xSemaphoreCreateMutexStatic(&buffer);
        return handle;
    }
public:
    FatLifecycle() { xSemaphoreTake(gate(),portMAX_DELAY); }
    ~FatLifecycle() { xSemaphoreGive(gate()); }
#else
    static std::mutex &gate() { static std::mutex m; return m; }
    std::lock_guard<std::mutex> hold{gate()};
public:
    FatLifecycle()=default;
#endif
    FatLifecycle(const FatLifecycle&)=delete;
    FatLifecycle &operator=(const FatLifecycle&)=delete;
};

inline int probeRoot(const char *root) {
    errno=0;
    DIR *dir=opendir(root);
    if(!dir)return errno?errno:EIO;
    errno=0;
    // End of an empty directory is success. A read error is not.
    int error=readdir(dir)?0:errno;
    if(closedir(dir)!=0 && !error)error=errno?errno:EIO;
    return error;
}

#ifdef ESP_PLATFORM
inline void trace(const char *path,uint32_t generation,const char *op,int code=0) {
    constexpr uint32_t mem=MALLOC_CAP_8BIT;
    printf("[STORAGE %lu] %s g%lu %s rc=%d heap=%u min=%u max=%u dma=%u psram=%u\n",
           (unsigned long)(esp_timer_get_time()/1000),path,(unsigned long)generation,op,code,
           (unsigned)heap_caps_get_free_size(mem),(unsigned)heap_caps_get_minimum_free_size(mem),
           (unsigned)heap_caps_get_largest_free_block(mem),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
#else
inline void trace(const char*,uint32_t,const char*,int=0) {}
#endif
}
