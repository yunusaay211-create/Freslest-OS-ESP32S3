#pragma once
#include <stdint.h>
struct freslest_hid_snapshot;
struct UsbPointer {
  int x = 240, y = 160;
  bool visible = false, left = false, click = false, rightClick = false;
  int wheel = 0;
};
extern UsbPointer usbPointer;
void usbInputBegin();
void usbInputUpdate(uint32_t now);
void usbInputViewport(int width, int height);
bool usbInputAttached();
void usbInputPeek(freslest_hid_snapshot &snapshot);
uint8_t usbInputHeld();
uint8_t usbInputPressed();
uint32_t usbInputLastActivity();
uint8_t usbInputNesPad();
bool usbInputTasks();
void usbInputTextMode(bool);
int usbInputCharacter();
const char *usbInputSpecialKey();
bool usbInputHit(int x, int y, int w, int h);
bool usbInputDeviceMode();
bool usbInputResumeNes();
bool usbInputDoomExportMode();
bool usbInputResumeDoom();
bool usbInputSwitchMode(bool pc);
bool usbInputSwitchDoomExport();

bool usbInputViewerMode();
bool usbInputHostMode();
bool usbInputSwitchViewer(bool enabled);

// PC input belongs to the UI task and never occupies a USB/BLE source slot.
void usbInputPcKeys(const uint8_t keys[32]);
void usbInputPcMouse(int x,int y,uint8_t buttons);
void usbInputPcRelease();
