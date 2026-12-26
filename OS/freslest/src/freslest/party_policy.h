#pragma once
#include "frestore.h"
#include "frestore_package.h"

namespace party {
constexpr unsigned Volumes = 3;
enum Target : uint8_t { Internal, Sd, Usb };
inline const char *targetName(unsigned i) {
    constexpr const char *names[] = {"Internal Storage","SD Card","USB Storage"};
    return i < Volumes ? names[i] : "Unknown";
}
struct Plan { unsigned enabled = 0; int preferred = -1; uint64_t required[Volumes]{}; };
inline Plan plan(uint32_t card, uint32_t asset, unsigned mask, const PartyVolume (&vol)[Volumes], bool device) {
    Plan out;
    const uint64_t data = static_cast<uint64_t>(card) + asset;
    for (unsigned i=0; i<Volumes; ++i) {
        // The old release already occupies space. Reserve new files and directory/allocation overhead.
        out.required[i] = data + (i == Internal ? 8192 : 3u * 32768);
        if (!(mask & (1u << i)) || !vol[i].mounted || vol[i].readOnly || vol[i].free < out.required[i] ||
            (i == Internal && data > frestore::InternalPackageLimit) || (i == Usb && device)) continue;
        out.enabled |= 1u << i;
        if (out.preferred < 0) out.preferred = i;
    }
    return out;
}
}
