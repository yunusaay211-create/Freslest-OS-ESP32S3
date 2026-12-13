#pragma once
#include <Arduino.h>

// ESP32-S3 ADC pin for battery divider midpoint
#include "../../common/board/fl_board.h"
#define ADC_BAT FL_PIN(BAT)

float readBatteryVoltage();
int batteryPercent(float v);
void drawBatteryTopBar(bool force=false);
