#pragma once
#include <Arduino.h>
void audioInit();
void audioUpdate(uint32_t now);
void audioStop();
void audioBootMelody();
void audioClick();
void audioDino();
void audioSnake();
void audioTetris();
void audioBoot();
void audioGame();
void audioGameOver();
void audioWin();
void soundApply();
void handleGlobalClick();

struct AudioDiagnostics {
  bool ready=false,replySeen=false,cardKnown=false,cardPresent=false;
  uint16_t fileCount=0,lastError=0,lastTrack=0;
  uint32_t txPackets=0,rxPackets=0,txFailures=0,invalidPackets=0,recoveries=0;
};
AudioDiagnostics audioGetDiagnostics();
void audioPrintDiagnostics();
void audioTest();

// DFPlayer SD, never the ESP32's SPI/USB volumes. State is based on validated RX frames.
enum class MusicAction : uint8_t { Previous, Toggle, Next, Stop };
enum class MusicStatus : uint8_t { Disabled, Connecting, NoReply, Empty, Error, Stopped, Playing, Paused };
struct MusicInfo {
  MusicStatus status;
  uint16_t track, tracks;
};
void musicOwn(bool on);
bool musicCommand(MusicAction action);
MusicInfo musicInfo();
