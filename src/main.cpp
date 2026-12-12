// Tracker = carte capteurs complète | Anchor = répondeur UWB seul (voir platformio.ini)
#include <Arduino.h>
#include "config.h"
#include "uwb.h"
#if !ROLE_ANCHOR
#include "i2cbus.h"
#include "sensors.h"
#include "web.h"
#include "power.h"
#endif

void setup() {
  Serial.begin(115200);
  delay(600);
#if !ROLE_ANCHOR
  power::begin();          // avant tout le reste
#endif
  uwb::begin();
#if !ROLE_ANCHOR
  sensors::begin();
  i2cbus::begin();
  web::begin();
#endif
}

void loop() {
  uwb::ledsUpdate();
#if ROLE_ANCHOR
  uwb::anchorStep();
#else
  uwb::trackerStep();
  sensors::update();
  web::update();
  power::update();
#endif
  delay(1);
}
