#pragma once
#include <stdint.h>
struct FreStoreTrust { char origin[145], key[145]; };
bool frestoreReadTrust(FreStoreTrust &out); // Existing signed OTA publisher.
bool frestoreBusy();
void frestoreEnter(bool installedOnly);
void frestoreExit();
void frestoreLoop();
unsigned frestoreInstalledPage(bool gamesOnly, unsigned offset, char names[][35], char ids[][25], unsigned capacity);
bool frestoreOpenInstalled(const char *id);
struct PartyVolume { uint64_t total, free; bool mounted; bool readOnly=false; };
PartyVolume fres3Volume(unsigned index);
// Non-blocking view for repaint. Capacity is populated by the storage worker.
PartyVolume fres3Snapshot(unsigned index);
const char *fres3Activity();
unsigned fres3Progress();

const char *fres3Connection();

// The caller must already own the corresponding volume lease.
uint64_t fres3LockedFree(unsigned volume);
