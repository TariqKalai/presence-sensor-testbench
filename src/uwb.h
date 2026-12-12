#pragma once
#include <Arduino.h>

namespace uwb {
struct State { bool ready = false; bool enabled = true; float dist = 0; uint32_t ok = 0, fail = 0, lastOk = 0, us = 0; };
extern State state;
bool begin();
void anchorStep();                          // rôle Anchor : répondre
void trackerStep();                         // rôle Tracker : mesurer (~10 Hz)
void standby();                             // BU03 en deep sleep
bool linked();                              // échange réussi depuis moins d'1 s
void ledsUpdate();
void ledsTest(uint32_t mask, uint32_t ms);  // bit0=D1, bit1=D2, bit2=D3
}
