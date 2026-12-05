#pragma once
#include <stddef.h>
#include <stdint.h>
bool partyLinkBusy();
unsigned partyLinkProgress();
void partyLinkPoll(bool connected);
void partyLinkCommand(const char *line,char *reply,size_t capacity);
void partyStoreTick(uint32_t now);
bool partyLocalBusy();
void partyRefreshRegistry();
