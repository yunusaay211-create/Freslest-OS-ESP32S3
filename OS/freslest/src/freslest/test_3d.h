#pragma once
#include <Arduino.h>

void test3dPresented(uint32_t presentation);

// State-based 3D Tester (no while loops)
void test3dEnter();
void test3dLoop(uint32_t now);
void test3dExit();
bool test3dWantsExit();
