#include "fmui_atlas.h"

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "miniz.h"
#else
#include <zlib.h>
#define EXT_RAM_BSS_ATTR
#endif

namespace fmui {
EXT_RAM_BSS_ATTR uint8_t masks[MaskBytes];

// Each tile is indexed randomly while painting. Inflate the masks once before
// the first frame, and release the ROM decoder's work area before opening apps.
bool prepareAtlas() {
#ifdef ESP_PLATFORM
    auto *state = static_cast<tinfl_decompressor *>(
        heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!state) return false;
    size_t in = sizeof(compressedMasks), out = sizeof(masks);
    tinfl_init(state);
    auto result = tinfl_decompress(state, compressedMasks, &in, masks, masks, &out,
                                   TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    heap_caps_free(state);
    return result == TINFL_STATUS_DONE && out == sizeof(masks);
#else
    uLongf out = sizeof(masks);
    return uncompress(masks, &out, compressedMasks, sizeof(compressedMasks)) == Z_OK && out == sizeof(masks);
#endif
}
}
