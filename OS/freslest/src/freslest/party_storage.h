#pragma once
#include "party_policy.h"
#include <cstdio>
#include <mbedtls/sha256.h>

namespace party {
struct Publisher {
    const char *key;
    char fingerprint[17];
};
struct Location {
    uint8_t volume, owner;
    bool legacy;
    uint64_t media;
    char id[25];
    uint32_t version;
};
struct Item { Location where; char name[35]; uint8_t category; };
const char *centralOrigin();
bool saveServer(const FreStoreTrust &server);
bool proposeServer(const char *origin,const char *key);
const Publisher &publisher(unsigned which);
void loadPublishers();
bool isConfigured();
Plan currentPlan(uint32_t card, uint32_t asset, unsigned mask);
bool scanRegistry();
unsigned registryPage(bool games, unsigned offset, Item *out, unsigned capacity);
unsigned volumePage(unsigned volume, unsigned offset, Item *out, unsigned capacity);
bool findInstalled(const char *id, Item &out, int volume=-1);
bool readInstalled(const Location &where, frestore::Card &out);
bool removeInstalled(const Location &where);
uint32_t registryGeneration();
uint64_t mediaIdentity(unsigned volume, bool create);
class Install {
public:
    const char *begin(unsigned volume, const char *envelope, size_t size, const char *expectedId,
                      uint32_t expectedVersion, uint32_t expectedAsset, uint64_t expectedMount);
    const char *append(const uint8_t *data, size_t size);
    const char *commit();
    void cancel();
    bool active() const { return staged; }
private:
    unsigned target=0;
    uint64_t media=0;
    bool locked=false, staged=false, hashReady=false;
    uint32_t written=0;
    FILE *asset=nullptr;
    frestore::Card card{};
    mbedtls_sha256_context sha{};
    char pending[112]{}, pendingAsset[112]{}, finalCard[112]{}, finalAsset[112]{};
    const char *fail(const char *reason);
};
}
