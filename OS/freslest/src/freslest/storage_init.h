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

enum class SdState : uint8_t { Disabled, Absent, Mounting, Ready, Error, Ejecting, Ejected };
struct SdInfo {
  SdState state=SdState::Disabled;
  uint64_t identity=0;
  uint32_t generation=0, clockHz=0;
  unsigned users=0, retries=0;
  int error=0;
  const char *message="SD disabled";
  bool probing=false;
};
SdInfo freslestSdInfo();
bool freslestSdEject();
bool freslestSdRetry();
bool freslestSdBusy();
