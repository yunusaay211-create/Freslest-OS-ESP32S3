#pragma once
#include <Arduino.h>

#include "../../common/board/fl_board.h"
#define BTN_UP FL_PIN(UP)
#define BTN_DOWN FL_PIN(DOWN)
#define BTN_LEFT FL_PIN(LEFT)
#define BTN_RIGHT FL_PIN(RIGHT)
#define BTN_OK FL_PIN(OK)
#define BTN_BACK FL_PIN(BACK)
#define BTN_FIRE FL_PIN(FIRE)

struct Button {
  int pin = -1;
  bool stable = HIGH;
  bool lastRead = HIGH;
  uint32_t lastChange = 0;
  bool pressedEdge = false;

  void begin(int p);
  void update(uint32_t now, uint16_t db = 25);

  bool pressed() const { return pressedEdge; }
  bool down() const { return stable == LOW; }
};

extern Button bUp, bDown, bLeft, bRight, bOk, bBack, bFire;

void inputBegin();
void inputUpdate(uint32_t now);
uint8_t inputPhysicalHeld();
void inputNesBegin();
uint8_t inputNesPad();

