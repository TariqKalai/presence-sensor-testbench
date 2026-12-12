#pragma once
#include <Arduino.h>

// Radar HLK-LD2410C (UART 256000 bauds) : décodage des trames, mode ingénieur, debug série.
namespace radar {
struct State {
  bool live = false, valid = false, presence = false, engineering = false, swapped = false;
  uint8_t debug = 0;                        // 0 = off, 1 = résumé 2 Hz, 2 = trames brutes
  uint8_t target = 0;                       // 0 personne, 1 mouvement, 2 immobile, 3 les deux
  uint8_t trend = 0;                        // 0 stable, 1 se rapproche, 2 s'éloigne
  uint8_t maxMoveGate = 0, maxStillGate = 0;
  uint16_t moveCm = 0, stillCm = 0, detCm = 0;
  uint8_t moveE = 0, stillE = 0, gMove[9] = {}, gStill[9] = {};
  uint32_t bytes = 0, frames = 0, bad = 0, acks = 0, lastByte = 0, lastFrame = 0, lastTarget = 0;
  char hex[73] = "";                        // début de la dernière trame
};
extern State state;
void begin();
void update();
void swap();
void shutdown();
void setDebug(uint8_t level);               // 'r' dans le moniteur série fait tourner 0 -> 1 -> 2
void setEngineering(bool on);
}
