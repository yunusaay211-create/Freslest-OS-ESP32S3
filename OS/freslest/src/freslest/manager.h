#pragma once
#include <stdint.h>
// Sampled synchronously by the UI task, in bytes.
struct AppHeap { int32_t internal, external; };
AppHeap managerFreeHeap();
void managerRecordHeap(const char *name, bool opening, AppHeap before);
void managerEnter();
void managerLoop(uint32_t now);
void managerExit();
void buttonTesterEnter();
void buttonTesterLoop(uint32_t now);
