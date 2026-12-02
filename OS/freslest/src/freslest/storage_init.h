#pragma once
#include <stdint.h>
bool freslestStorageEnsure();
const char* freslestStorageStatus();
void freslestSdBegin();
bool freslestSdMounted();
uint64_t freslestSdIdentity();
bool freslestSdAcquire();
void freslestSdRelease();
bool freslestSdVerify(uint64_t expected);
void freslestSdPoll(uint32_t now);
const char* freslestSdRoot();
