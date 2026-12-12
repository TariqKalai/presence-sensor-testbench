#pragma once
#include <Arduino.h>

namespace sensors {
struct State {
  bool pir = false, presence = false;     // signal brut / présence confirmée
  uint32_t pulseMs = 0;                    // durée de la dernière impulsion
  uint32_t pirCount = 0, pirLast = 0;
  bool micPresent = false, micEnabled = true;
  float micDb = -90, micPeak = -90;
};
extern State state;
constexpr uint32_t PIR_LONG_MS = 4000;     // signal haut aussi longtemps = confirmé
uint8_t pirNeed();                         // impulsions exigées (1 = sans filtre)
uint32_t pirWindow();                      // fenêtre en secondes
void setPirNeed(uint8_t n);
void setPirWindow(uint32_t s);
void begin();
void update();
void shutdown();
}
