#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include "config.h"
#include "power.h"
#include "uwb.h"
#include "i2cbus.h"
#include "sensors.h"

namespace power {
// Conservés pendant le deep sleep, remis à zéro par le bouton reset
RTC_DATA_ATTR static bool autoOn = false;
RTC_DATA_ATTR static uint32_t idleS = 120;
RTC_DATA_ATTR static uint32_t wakes = 0;
RTC_DATA_ATTR static uint32_t falseWakes = 0;

static uint32_t lastMotion = 0;
static bool pending = false;

bool autoSleep() { return autoOn; }
uint32_t delaySeconds() { return idleS; }
uint32_t wakeCount() { return wakes; }
uint32_t falseCount() { return falseWakes; }
void setAuto(bool on) { autoOn = on; lastMotion = millis(); }
void setDelay(uint32_t s) { if (s >= 10 && s <= 3600) { idleS = s; lastMotion = millis(); } }
void requestSleep() { pending = true; lastMotion = millis(); }

uint32_t secondsLeft() {
  uint32_t limit = pending ? 5 : idleS, idle = (millis() - lastMotion) / 1000;
  return (autoOn || pending) && idle < limit ? limit - idle : 0;
}

static void enterSleep() {
  pinMode(cfg::PIN_PIR, INPUT_PULLDOWN);
  esp_sleep_enable_ext1_wakeup_io(1ULL << cfg::PIN_PIR, ESP_EXT1_WAKEUP_ANY_HIGH);
  Serial.flush();
  delay(100);
  esp_deep_sleep_start();
}

// Au réveil, rien n'est encore allumé : on observe le PIR avant de démarrer le reste.
// L'impulsion qui a réveillé la carte compte pour la première.
static bool confirmWake() {
  pinMode(cfg::PIN_PIR, INPUT_PULLDOWN);
  uint32_t t0 = millis(), highSince = t0;
  bool last = digitalRead(cfg::PIN_PIR);
  uint8_t pulses = 1;
  while (millis() - t0 < sensors::pirWindow() * 1000) {
    bool v = digitalRead(cfg::PIN_PIR);
    if (v && !last) { pulses++; highSince = millis(); }
    last = v;
    if (pulses >= sensors::pirNeed() || (v && millis() - highSince >= sensors::PIR_LONG_MS)) return true;
    delay(20);
  }
  return false;
}

static void sleepNow() {
  Serial.println("[VEILLE] Deep sleep, réveil par le PIR");
  i2cbus::shutdown();          // SCD40 à l'arrêt, plus de trafic I2C
  uwb::standby();              // LEDs éteintes, BU03 en deep sleep
  sensors::shutdown();         // horloge du micro coupée, UART radar fermé
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  pinMode(cfg::PIN_UWB_WAKEUP, OUTPUT);
  digitalWrite(cfg::PIN_UWB_WAKEUP, LOW);
  gpio_hold_en((gpio_num_t)cfg::PIN_UWB_WAKEUP);     // reste à 0 pendant le sommeil
  enterSleep();
}

void begin() {
  if (esp_reset_reason() == ESP_RST_DEEPSLEEP) {
    if (!confirmWake()) {
      falseWakes++;
      Serial.println("[VEILLE] Fausse alerte, je me rendors");
      enterSleep();            // WAKEUP du BU03 est toujours maintenu à 0
    }
    wakes++;
    Serial.printf("[VEILLE] Réveil n°%lu par le PIR\n", (unsigned long)wakes);
  }
  lastMotion = millis();
}

void update() {
  if (sensors::state.presence) lastMotion = millis();
  else if (sensors::state.pir) return;      // ne pas s'endormir signal haut
  else if ((autoOn || pending) && secondsLeft() == 0) sleepNow();
}
}
