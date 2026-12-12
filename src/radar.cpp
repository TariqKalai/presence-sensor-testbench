#include "config.h"
#include "radar.h"

namespace radar {
State state;

static constexpr uint32_t HOLD_MS = 3000;   // présence maintenue 3 s après la dernière cible
static uint8_t buf[96];
static size_t n = 0;
static const uint8_t HDR_DATA[4] = { 0xF4, 0xF3, 0xF2, 0xF1 }, FTR_DATA[4] = { 0xF8, 0xF7, 0xF6, 0xF5 };
static const uint8_t HDR_ACK[4]  = { 0xFD, 0xFC, 0xFB, 0xFA }, FTR_ACK[4]  = { 0x04, 0x03, 0x02, 0x01 };
static const char *const NAMES[4] = { "personne", "mouvement", "immobile", "mouvement+immobile" };

static void hexLine(const char *tag, const uint8_t *p, size_t len) {
  char line[220];
  size_t k = snprintf(line, sizeof line, "[RADAR] %s (%u o) :", tag, (unsigned)len);
  for (size_t i = 0; i < len && k < sizeof line - 4; i++) k += snprintf(line + k, sizeof line - k, " %02X", p[i]);
  Serial.println(line);
}

static void openPort() {
  int rx = state.swapped ? cfg::PIN_RADAR_TX : cfg::PIN_RADAR_RX;
  int tx = state.swapped ? cfg::PIN_RADAR_RX : cfg::PIN_RADAR_TX;
  Serial1.setRxBufferSize(1024);
  Serial1.begin(256000, SERIAL_8N1, rx, tx);
}

void begin() {
  openPort();
  Serial.println("[RADAR] Tape 'r' dans le moniteur série : debug off -> résumé -> trames brutes");
}

void swap() {
  Serial1.end();
  state.swapped = !state.swapped;
  state.valid = state.live = state.presence = false;
  state.bytes = state.frames = state.bad = state.acks = 0;
  state.hex[0] = 0;
  n = 0;
  openPort();
  Serial.printf("[RADAR] RX/TX inversés : RX=%d TX=%d\n", state.swapped ? cfg::PIN_RADAR_TX : cfg::PIN_RADAR_RX,
                state.swapped ? cfg::PIN_RADAR_RX : cfg::PIN_RADAR_TX);
}

void shutdown() { Serial1.end(); }

void setDebug(uint8_t level) {
  state.debug = level % 3;
  Serial.printf("[RADAR] debug = %s\n", state.debug == 0 ? "off" : state.debug == 1 ? "résumé" : "trames brutes");
}

// ---------------- Commandes (FD FC FB FA, longueur, mot de commande, valeur, 04 03 02 01) ----------------
static void sendCmd(uint16_t cmd, const uint8_t *val, uint8_t vlen) {
  uint8_t f[16];
  size_t i = 0;
  uint16_t len = 2 + vlen;
  memcpy(f, HDR_ACK, 4); i = 4;
  f[i++] = len & 0xFF; f[i++] = len >> 8;
  f[i++] = cmd & 0xFF; f[i++] = cmd >> 8;
  for (uint8_t k = 0; k < vlen; k++) f[i++] = val[k];
  memcpy(f + i, FTR_ACK, 4); i += 4;
  Serial1.write(f, i);
  Serial1.flush();
  if (state.debug) hexLine("TX", f, i);
}

void setEngineering(bool on) {
  const uint8_t one[2] = { 1, 0 };
  sendCmd(0x00FF, one, 2);                  // ouvrir le mode configuration (les mesures s'arrêtent)
  delay(60);
  sendCmd(on ? 0x0062 : 0x0063, nullptr, 0);
  delay(60);
  sendCmd(0x00FE, nullptr, 0);              // fermer la configuration : les mesures reprennent
  delay(60);
}

// ---------------- Décodage ----------------
static void onData(const uint8_t *p, size_t len, const uint8_t *frame, size_t total) {
  uint8_t type = p[0];
  bool eng = type == 0x01;
  if ((type != 1 && type != 2) || len < 12 || p[1] != 0xAA || p[len - 2] != 0x55 || (eng && len < 33)) { state.bad++; return; }
  uint32_t now = millis();
  state.target = p[2] & 3;
  state.moveCm = (uint16_t)(p[3] | p[4] << 8);
  state.moveE = p[5];
  state.stillCm = (uint16_t)(p[6] | p[7] << 8);
  state.stillE = p[8];
  state.detCm = (uint16_t)(p[9] | p[10] << 8);
  state.engineering = eng;
  if (eng) {
    state.maxMoveGate = p[11];
    state.maxStillGate = p[12];
    for (int i = 0; i < 9; i++) { state.gMove[i] = p[13 + i]; state.gStill[i] = p[22 + i]; }
  }
  state.frames++;
  state.lastFrame = now;
  if (state.target) state.lastTarget = now;
  size_t k = total < 24 ? total : 24;
  for (size_t i = 0; i < k; i++) snprintf(state.hex + 3 * i, 4, "%02X ", frame[i]);

  if (!state.debug) return;
  if (state.debug >= 2) hexLine("RX", frame, total);
  static uint32_t lastPrint = 0;
  if (state.debug == 1 && now - lastPrint < 500) return;
  lastPrint = now;
  Serial.printf("[RADAR] %s | mvt %ucm E%u | fixe %ucm E%u | dist %ucm | %s | trames %lu rejetées %lu\n",
                NAMES[state.target], state.moveCm, state.moveE, state.stillCm, state.stillE, state.detCm,
                eng ? "ingénieur" : "basique", (unsigned long)state.frames, (unsigned long)state.bad);
  if (eng) {
    char line[120];
    size_t q = snprintf(line, sizeof line, "[RADAR] portes mvt :");
    for (int i = 0; i < 9; i++) q += snprintf(line + q, sizeof line - q, " %u", state.gMove[i]);
    q += snprintf(line + q, sizeof line - q, " | fixe :");
    for (int i = 0; i < 9; i++) q += snprintf(line + q, sizeof line - q, " %u", state.gStill[i]);
    Serial.println(line);
  }
}

static void onAck(const uint8_t *p, size_t len) {
  if (len < 4) { state.bad++; return; }
  state.acks++;
  if (state.debug) Serial.printf("[RADAR] ack commande 0x%02X : %s\n", p[0], (p[2] | p[3]) == 0 ? "OK" : "REFUSÉE");
}

static void consume(size_t k) { memmove(buf, buf + k, n - k); n -= k; }

static void parse() {
  for (;;) {
    while (n >= 4 && memcmp(buf, HDR_DATA, 4) && memcmp(buf, HDR_ACK, 4)) consume(1);   // resynchronisation
    if (n < 6 || n < 4) return;
    uint16_t len = buf[4] | buf[5] << 8;
    if (len < 4 || len > 80) { state.bad++; consume(1); continue; }
    size_t total = len + 10;
    if (n < total) return;
    bool data = !memcmp(buf, HDR_DATA, 4);
    if (memcmp(buf + total - 4, data ? FTR_DATA : FTR_ACK, 4)) { state.bad++; consume(1); continue; }
    if (data) onData(buf + 6, len, buf, total); else onAck(buf + 6, len);
    consume(total);
  }
}

void update() {
  uint32_t now = millis();
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'r' || c == 'R') setDebug(state.debug + 1);
  }
  int budget = 512;
  while (Serial1.available() && budget--) {
    if (n == sizeof(buf)) n = 0;
    buf[n++] = Serial1.read();
    state.bytes++;
    state.lastByte = now;
    parse();
  }
  state.live = state.bytes && now - state.lastByte < 1000;
  state.valid = state.frames && now - state.lastFrame < 1500;
  state.presence = state.valid && state.lastTarget && now - state.lastTarget < HOLD_MS;

  // Tendance : comparaison de la distance avec celle d'il y a 1 s
  static uint32_t lastTrend = 0;
  static uint16_t prev = 0;
  static bool prevOk = false;
  if (now - lastTrend >= 1000) {
    lastTrend = now;
    bool now_ok = state.valid && state.target;
    int d = (int)state.detCm - (int)prev;
    state.trend = (now_ok && prevOk) ? (d <= -20 ? 1 : d >= 20 ? 2 : 0) : 0;
    prev = state.detCm;
    prevOk = now_ok;
  }
}
}
