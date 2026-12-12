#pragma once
#include <Arduino.h>

// Deep sleep : le PIR (GPIO2) réveille la carte, qui redémarre entièrement.
namespace power {
void begin();                 // en premier : vérifie le réveil, se rendort si fausse alerte
void update();
void setAuto(bool on);
void setDelay(uint32_t seconds);
void requestSleep();          // dort dès que le PIR est calme depuis 5 s
bool autoSleep();
uint32_t delaySeconds();
uint32_t secondsLeft();
uint32_t wakeCount();
uint32_t falseCount();
}
