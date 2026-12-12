#include "game.h"
#include "../../gfx.h"
#include "settings.h"
#include "apps.h"   // for footer/header helpers
#include "fmui_controls.h"
#include "audio_manager.h"
static bool gameOverSoundPlayed = false;
DinoGame game;

void DinoGame::reset() {
  running = true;
  gameOverSoundPlayed = false;
  dinoY = groundY;
  v = 0;
  obsX = 480;
  score = 0;
  lastTick = millis();
  prevDinoY = dinoY;
  prevObsX  = obsX;
  prevScore = -1;
}

void DinoGame::jump() {
  if (!running) { reset(); drawStatic(); return; }

  if (dinoY >= groundY) {
    v = -14;
    audioDino();   
  }
}

void DinoGame::drawStatic() {
  tft.fillScreen(TH().bg);
  drawHeader("Game: Dino");
  drawFooter("OK Jump/Start", "BACK Menu");
  clearBody();

  tft.drawLine(0, groundY + 28, 479, groundY + 28, TH().dim);
  prevScore = -1;
}

void DinoGame::updatePhysics() {
  uint32_t now = millis();
  if (now - lastTick < 28) return;
  lastTick = now;

  v += 1;
  dinoY += v;
  if (dinoY > groundY) { dinoY = groundY; v = 0; }

  obsX -= 5;
  if (obsX < -30) { obsX = 480 + random(0, 140); score++; }

  int dX = 70, dW = 26, dH = 26;
  int oY = groundY + 6, oW = 14, oH = 20;

  bool hit = !(dX + dW < obsX || obsX + oW < dX ||
               dinoY + dH < oY || oY + oH < dinoY);

  if (hit) running = false;
}

void DinoGame::drawFramePartial() {
  // erase previous dino
  tft.fillRect(70, prevDinoY, 26, 26, TH().bg);
  // erase previous obstacle
  tft.fillRect(prevObsX, groundY + 6, 14, 20, TH().bg);

  // redraw ground line
  tft.drawLine(0, groundY + 28, 479, groundY + 28, TH().dim);

  // draw current dino & obstacle
  tft.fillRoundRect(70, dinoY, 26, 26, 6, TH().accent);
  tft.fillRect(obsX, groundY + 6, 14, 20, TH().text);

  // score update
  if (score != prevScore) {
    char value[18];snprintf(value,sizeof(value),"%d",int(score));
    fmui::panel({330,60,138,32},TH().panel);
    fmui::readout({330,60,138,32},value,TH().text,TH().panel);
    prevScore = score;
  }

  // game over overlay
  if (!running) {
    fmui::panel({110,120,260,90},TH().panel);
    fmui::label({110,130,260,28},"Game over",TH().text,TH().panel,fmui::Center);
    fmui::button({144,166,192,30},"OK to restart",true);
    if (!gameOverSoundPlayed) {
      audioGameOver();
      gameOverSoundPlayed = true;
    }
  }

  prevDinoY = dinoY;
  prevObsX  = obsX;
}
