#pragma once
#include "coreboost_policy.h"

namespace boost {
struct Sample {
    Pool internal, external, heap;
    int cpu[2] = {-1, -1};
    uint32_t sequence = 0, at = 0, serviceUs = 0, windowUs = 0, stackFree = 0;
    bool critical = false;
};
constexpr unsigned ServiceStack = 3072;
constexpr unsigned checkpointHours[] = {1, 6, 24};
constexpr unsigned checkpointCount = sizeof(checkpointHours)/sizeof(checkpointHours[0]);
struct MemoryCheckpoint {
    uint16_t minute;
    struct { uint16_t free, minimum, largest; } internalKiB, externalKiB;
};
MemoryCheckpoint memoryCheckpoint(unsigned index);
const char *name(Mode mode);
void begin();
void diagnostics();
void context(Work work, bool monitor);
void applyClock(bool quietLcd);
void setMode(Mode mode);
Mode selected();
Mode effective();
bool active();
bool enabledProfile();
void enableProfile(bool enabled);
bool healthy(uint32_t now);
Sample sample();
unsigned sensorInterval();
unsigned ioBlock();
int ioCore();
bool ioHeadroom(unsigned stackBytes);
unsigned uiInterval();
struct TaskRow {
    unsigned id, priority, stackBytes;
    int affinity;
    uint64_t runtimeUs;
    const char *state;
    const char *label;
};
unsigned captureTasks();
TaskRow task(unsigned index);
void releaseTasks();
}
