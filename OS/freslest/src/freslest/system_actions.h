#pragma once
#include "flash_capacity.h"

enum class SystemAction { Sleep, Restart, FactoryReset };
void requestSystemAction(SystemAction action);
void systemPowerMenu();
void systemLanguageMenu();
bool systemSetupBegin();
void systemActionLoop();
bool systemTurkish();
bool systemSetTurkish(bool turkish);
const char *systemText(const char *english,const char *turkish);
