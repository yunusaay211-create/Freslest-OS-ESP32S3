#pragma once
#include <stdint.h>
bool freslestStorageEnsure();
const char* freslestStorageStatus();
void freslestSdBegin();
bool freslestSdMounted();
bool freslestSdReadOnly();
uint64_t freslestSdIdentity();
bool freslestSdProbing();
bool freslestSdAcquire();
void freslestSdRelease();
bool freslestSdVerify(uint64_t expected);
void freslestSdPoll(uint32_t now);
const char* freslestSdRoot();
