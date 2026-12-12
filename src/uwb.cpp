#include <SPI.h>
#include <driver/gpio.h>
#include "config.h"
#include "uwb.h"
#include "DW3000.h"

namespace uwb {
State state;

static constexpr uint8_t  ID_ANCHOR = 1, ID_TRACKER = 2;
static constexpr int      ANTENNA_DELAY = 0x3FCA;
static constexpr float    DIST_OFFSET_M = 0.0f;   // calibration : (affiché - réel)
static constexpr uint32_t RX_TIMEOUT_MS = 20;

// ---------------- LEDs (GPIO du DW3000) ----------------
// D1 (IO0) : battement, bascule toutes les 500 ms
// D2 (IO2) : impulsion de 15 ms à chaque échange reçu
// D3 (IO3) : allumée tant qu'aucun pair n'est trouvé
static constexpr uint32_t LED1 = 1 << 0, LED2 = 1 << 2, LED3 = 1 << 3;
static constexpr uint32_t D1_DIVIDER = 2;   // luminosité de D1 : 2 = 50 %, 4 = 25 %, 8 = 12 %
static uint32_t ledState = 0, pulseStart = 0, testMask = 0, testEnd = 0;

static void ledsWrite(uint32_t s) { ledState = s; DW3000.write(0x05, 0x0C, s, 2); }

bool linked() { return state.ok && millis() - state.lastOk < 1000; }

void ledsTest(uint32_t m, uint32_t ms) {
  testMask = ((m & 1) ? LED1 : 0) | ((m & 2) ? LED2 : 0) | ((m & 4) ? LED3 : 0);
  testEnd = millis() + ms;
}

void ledsUpdate() {
  if (!state.ready) return;
  uint32_t now = millis(), s = 0;
  if ((int32_t)(testEnd - now) > 0) s = testMask;
  else if (state.enabled) {                  // UWB décoché : LEDs éteintes
    if ((now / 500) & 1) s |= LED1;
    if (!linked()) s |= LED3;
    if (state.ok && now - pulseStart < 15) s |= LED2;
  }
  if (now % D1_DIVIDER) s &= ~LED1;          // D1 atténuée par découpage rapide
  if (s != ledState) ledsWrite(s);
}

static void success() {
  state.lastOk = pulseStart = millis();
  state.ok++;
}

// ---------------- Radio ----------------
static void radioOff() {            // commande rapide TXRXOFF, non exposée par la lib
  digitalWrite(CHIP_SELECT_PIN, LOW);
  SPI.transfer(0x81);
  digitalWrite(CHIP_SELECT_PIN, HIGH);
}

static void listen() { radioOff(); DW3000.clearSystemStatus(); DW3000.standardRX(); }

static bool waitFrame() {
  uint32_t t0 = millis();
  do {
    int s = DW3000.receivedFrameSucc();
    if (s == 1) return true;
    if (s == 2) return false;
    ledsUpdate();                            // pas de scintillement pendant l'attente
  } while (millis() - t0 < RX_TIMEOUT_MS);
  return false;
}

static bool frameIs(int stage, int from, int to) {
  return !DW3000.ds_isErrorFrame() && DW3000.ds_getStage() == stage &&
         DW3000.getSenderID() == from && DW3000.getDestinationID() == to;
}

void standby() {
  if (!state.ready) return;
  state.ready = false;
  radioOff();
  ledsWrite(0);
  DW3000.write(0x0A, 0x14, 0x11, 1);         // ANA_CFG : SLP_EN + réveil par WAKEUP
  DW3000.write(0x0A, 0x04, 0x00, 1);         // AON_CTRL
  DW3000.write(0x0A, 0x04, 0x02, 1);         // enregistre et entre en veille
}

bool begin() {
  state.ready = false;
  gpio_hold_dis((gpio_num_t)cfg::PIN_UWB_WAKEUP);
  pinMode(cfg::PIN_UWB_WAKEUP, OUTPUT);
  digitalWrite(cfg::PIN_UWB_WAKEUP, HIGH);   // réveille le BU03 s'il dormait
  delay(1);
  digitalWrite(cfg::PIN_UWB_WAKEUP, LOW);
  delay(2);
  SPI.begin(PIN_UWB_SCK, PIN_UWB_MISO, PIN_UWB_MOSI, -1);   // avant DW3000.begin()
  DW3000.begin();
  SPI.setFrequency(4000000);
  DW3000.hardReset();
  delay(200);
  if (!DW3000.checkSPI()) { Serial.println("[UWB] DEV_ID illisible"); return false; }
  uint32_t t0 = millis();
  while (!DW3000.checkForIDLE()) {
    if (millis() - t0 > 2000) { Serial.println("[UWB] Pas d'état IDLE"); return false; }
    delay(10);
  }
  DW3000.softReset();
  delay(200);
  DW3000.init();
  DW3000.setTXAntennaDelay(ANTENNA_DELAY);
  DW3000.configureAsTX();
  DW3000.clearSystemStatus();
  DW3000.setSenderID(ROLE_ANCHOR ? ID_ANCHOR : ID_TRACKER);
  DW3000.setDestinationID(ROLE_ANCHOR ? ID_TRACKER : ID_ANCHOR);
  DW3000.write(0x05, 0x08, 0x1FF & ~(LED1 | LED2 | LED3), 2);     // GPIO_DIR : 0 = sortie
  ledsWrite(0);
  state.ready = true;
  if (ROLE_ANCHOR) listen();
  Serial.println("[UWB] OK");
  return true;
}

// 4 octets toujours écrits (ds_sendRTInfo() de la lib tronque les octets nuls)
static void sendReport(uint32_t roundB, uint32_t replyB) {
  DW3000.setMode(1);
  DW3000.write(0x14, 0x01, ID_ANCHOR);
  DW3000.write(0x14, 0x02, ID_TRACKER);
  DW3000.write(0x14, 0x03, 4);
  DW3000.write(0x14, 0x04, roundB, 4);
  DW3000.write(0x14, 0x08, replyB, 4);
  DW3000.setFrameLength(12);
  DW3000.TXInstantRX();
}

void anchorStep() {
  if (!state.ready) return;
  int s = DW3000.receivedFrameSucc();
  if (s == 0) return;
  if (s != 1 || !frameIs(1, ID_TRACKER, ID_ANCHOR)) { listen(); return; }
  uint32_t rx1 = (uint32_t)DW3000.readRXTimestamp();
  DW3000.clearSystemStatus();
  DW3000.ds_sendFrame(2);
  uint32_t tx1 = (uint32_t)DW3000.readTXTimestamp();
  if (!waitFrame() || !frameIs(3, ID_TRACKER, ID_ANCHOR)) { listen(); return; }
  uint32_t rx2 = (uint32_t)DW3000.readRXTimestamp();
  DW3000.clearSystemStatus();
  sendReport(rx2 - tx1, tx1 - rx1);
  uint32_t t0 = millis();
  while (!DW3000.sentFrameSucc() && millis() - t0 < 5) {}
  listen();
  success();
}

static bool measure(float &m) {
  radioOff();
  DW3000.clearSystemStatus();
  DW3000.ds_sendFrame(1);
  uint32_t tx1 = (uint32_t)DW3000.readTXTimestamp();
  if (!waitFrame() || !frameIs(2, ID_ANCHOR, ID_TRACKER)) return false;
  uint32_t rx1 = (uint32_t)DW3000.readRXTimestamp();
  DW3000.clearSystemStatus();
  DW3000.ds_sendFrame(3);
  uint32_t tx2 = (uint32_t)DW3000.readTXTimestamp();
  if (!waitFrame() || !frameIs(4, ID_ANCHOR, ID_TRACKER)) return false;
  double roundB = DW3000.read(0x12, 0x04), replyB = DW3000.read(0x12, 0x08);
  double roundA = (uint32_t)(rx1 - tx1), replyA = (uint32_t)(tx2 - rx1);
  double tof = (roundA * roundB - replyA * replyB) / (roundA + roundB + replyA + replyB);
  m = (float)(tof * PS_UNIT * SPEED_OF_LIGHT / 100.0) - DIST_OFFSET_M;
  return m > -2.0f && m < 300.0f;
}

void trackerStep() {
  static uint32_t last = 0;
  if (!state.ready || !state.enabled || millis() - last < 100) return;
  last = millis();
  float m;
  uint32_t t0 = micros();
  if (!measure(m)) { state.fail++; return; }
  state.us = micros() - t0;                // durée d'un échange complet
  state.dist = linked() ? state.dist + 0.3f * (m - state.dist) : m;
  success();
}
}
