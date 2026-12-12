#include <Wire.h>
#include <math.h>
#include "config.h"
#include "i2cbus.h"

namespace i2cbus {
volatile State state;

static constexpr uint8_t MLX = 0x33, SCD = 0x62;
static uint16_t ee[832];
static float blob[CALIB_FLOATS];
static Packet work, shared;
static SemaphoreHandle_t lock;
static volatile int reqRate = -1;
static volatile uint32_t reqClock = 0;
static volatile bool reqScan = false, reqStop = false, stopped = false;

void requestRate(uint8_t c) { if (c <= 7) reqRate = c; }
void requestClock(uint32_t hz) { if (hz == 400000 || hz == 800000 || hz == 1000000) reqClock = hz; }
void requestScan() { reqScan = true; }
const float *calib() { return state.camPresent ? blob : nullptr; }

bool copyFrame(Packet &out, uint16_t &lastSeq) {
  bool fresh = false;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (shared.seq != lastSeq) { memcpy(&out, &shared, sizeof(Packet)); lastSeq = shared.seq; fresh = true; }
  xSemaphoreGive(lock);
  return fresh;
}

// ---------------- MLX90640 ----------------
static bool mlxRead(uint16_t addr, uint16_t *dst, size_t words) {
  Wire.beginTransmission(MLX);
  Wire.write(addr >> 8); Wire.write(addr & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MLX, (size_t)(words * 2), true) != words * 2) return false;   // une seule transaction
  for (size_t i = 0; i < words; i++) {
    uint8_t h = Wire.read(), l = Wire.read();
    dst[i] = (h << 8) | l;
  }
  return true;
}

static bool mlxWrite(uint16_t addr, uint16_t v) {
  Wire.beginTransmission(MLX);
  Wire.write(addr >> 8); Wire.write(addr & 0xFF);
  Wire.write(v >> 8); Wire.write(v & 0xFF);
  return Wire.endTransmission() == 0;
}

static bool mlxSetRate(uint8_t code) {
  uint16_t c;
  if (!mlxRead(0x800D, &c, 1)) return false;
  c = (c & ~0x0F81) | (2 << 10) | (code << 7) | 1;      // 18 bits, sous-pages
  if (!mlxWrite(0x800D, c)) return false;
  mlxWrite(0x8000, 0x0030);
  state.rate = code;
  return true;
}

static int sx(int v, int bits) { return v >= (1 << (bits - 1)) ? v - (1 << bits) : v; }

// blob : 17 scalaires puis alpha[768], offset[768], kta[768], kv[768]
static void extractCalib() {
  float *s = blob, *alpha = blob + 17, *offs = alpha + 768, *kta = offs + 768, *kv = kta + 768;
  int ktaScale1 = ((ee[56] >> 4) & 0xF) + 8, ktaScale2 = ee[56] & 0xF, kvScale = (ee[56] >> 8) & 0xF;
  s[0] = sx(ee[51] >> 8, 8) * 32;                          // kVdd
  s[1] = (((int)(ee[51] & 0xFF) - 256) * 32) - 8192;       // vdd25
  s[2] = sx(ee[50] >> 10, 6) / 4096.0f;                    // KvPTAT
  s[3] = sx(ee[50] & 0x3FF, 10) / 8.0f;                    // KtPTAT
  s[4] = ee[49];                                           // vPTAT25
  s[5] = (ee[16] >> 12) / 4.0f + 8.0f;                     // alphaPTAT
  s[6] = (int16_t)ee[48];                                  // gain
  s[7] = sx(ee[60] & 0xFF, 8) / 32.0f;                     // tgc
  s[8] = sx(ee[59] >> 8, 8) / (float)(1 << kvScale);       // cpKv
  s[9] = sx(ee[59] & 0xFF, 8) / ldexpf(1.0f, ktaScale1);   // cpKta
  s[10] = (ee[56] >> 12) & 0x3;                            // résolution
  s[11] = sx(ee[60] >> 8, 8) / 8192.0f;                    // ksTa
  s[12] = sx(ee[61] >> 8, 8) / (float)(1 << ((ee[63] & 0xF) + 8));   // ksTo2
  s[13] = (ee[57] & 0x3FF) / ldexpf(1.0f, (ee[32] >> 12) + 27);      // cpAlpha0
  s[14] = s[13] * (1.0f + sx(ee[57] >> 10, 6) / 128.0f);             // cpAlpha1
  s[15] = sx(ee[58] & 0x3FF, 10);                                    // cpOffset0
  s[16] = s[15] + sx(ee[58] >> 10, 6);                               // cpOffset1

  int ktaRC[4] = { sx(ee[54] >> 8, 8), sx(ee[55] >> 8, 8), sx(ee[54] & 0xFF, 8), sx(ee[55] & 0xFF, 8) };
  int kvRC[4]  = { sx(ee[52] >> 12, 4), sx((ee[52] >> 4) & 0xF, 4), sx((ee[52] >> 8) & 0xF, 4), sx(ee[52] & 0xF, 4) };

  for (int r = 0; r < 24; r++) {
    int occR = sx((ee[18 + r / 4] >> ((r % 4) * 4)) & 0xF, 4);
    int accR = sx((ee[34 + r / 4] >> ((r % 4) * 4)) & 0xF, 4);
    for (int c = 0; c < 32; c++) {
      int p = r * 32 + c, rc = ((r & 1) << 1) | (c & 1);
      int occC = sx((ee[24 + c / 4] >> ((c % 4) * 4)) & 0xF, 4);
      int accC = sx((ee[40 + c / 4] >> ((c % 4) * 4)) & 0xF, 4);
      uint16_t w = ee[64 + p];
      offs[p] = (int16_t)ee[17] + occR * (1 << ((ee[16] >> 8) & 0xF)) + occC * (1 << ((ee[16] >> 4) & 0xF))
                + sx(w >> 10, 6) * (1 << (ee[16] & 0xF));
      alpha[p] = (ee[33] + accR * (1 << ((ee[32] >> 8) & 0xF)) + accC * (1 << ((ee[32] >> 4) & 0xF))
                  + sx((w >> 4) & 0x3F, 6) * (1 << (ee[32] & 0xF))) / ldexpf(1.0f, (ee[32] >> 12) + 30);
      kta[p] = (ktaRC[rc] + sx((w >> 1) & 0x7, 3) * (1 << ktaScale2)) / ldexpf(1.0f, ktaScale1);
      kv[p] = kvRC[rc] / (float)(1 << kvScale);
    }
  }
}

static bool mlxDetect() {
  Wire.setClock(400000);                   // EEPROM lue à 400 kHz
  bool ok = true;
  for (int i = 0; i < 832 && ok; i += 64) ok = mlxRead(0x2400 + i, ee + i, 64);
  if (ok) { extractCalib(); ok = mlxSetRate(state.rate); }
  Wire.setClock(state.clock);
  return ok;
}

// ---------------- SCD40 (400 kHz maximum) ----------------
static bool scdCmd(uint16_t cmd) {
  Wire.beginTransmission(SCD);
  Wire.write(cmd >> 8); Wire.write(cmd & 0xFF);
  return Wire.endTransmission() == 0;
}

static uint8_t scdCrc(uint8_t a, uint8_t b) {
  uint8_t crc = 0xFF, d[2] = { a, b };
  for (uint8_t x : d) { crc ^= x; for (int i = 0; i < 8; i++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1; }
  return crc;
}

static void scdInit() {
  Wire.setClock(400000);
  scdCmd(0x3F86);                          // stop
  vTaskDelay(pdMS_TO_TICKS(500));
  uint16_t raw = cfg::SCD40_TEMP_OFFSET * 65536.0f / 175.0f;
  Wire.beginTransmission(SCD);
  Wire.write(0x24); Wire.write(0x1D);
  Wire.write(raw >> 8); Wire.write(raw & 0xFF); Wire.write(scdCrc(raw >> 8, raw & 0xFF));
  Wire.endTransmission();
  vTaskDelay(pdMS_TO_TICKS(5));
  state.scdPresent = scdCmd(0x21B1);       // mesure périodique
  Wire.setClock(state.clock);
}

static void scdPoll() {
  Wire.setClock(400000);
  if (scdCmd(0xE4B8)) {
    vTaskDelay(pdMS_TO_TICKS(2));
    if (Wire.requestFrom(SCD, (size_t)3, true) == 3) {
      uint16_t st = Wire.read() << 8; st |= Wire.read(); Wire.read();
      if ((st & 0x07FF) && scdCmd(0xEC05)) {
        vTaskDelay(pdMS_TO_TICKS(2));
        if (Wire.requestFrom(SCD, (size_t)9, true) == 9) {
          uint16_t v[3];
          for (auto &x : v) { x = Wire.read() << 8; x |= Wire.read(); Wire.read(); }
          state.co2 = v[0];
          state.temp = -45.0f + 175.0f * v[1] / 65535.0f;
          state.hum = 100.0f * v[2] / 65535.0f;
          state.scdData = true;
          state.lastScd = millis();
        }
      }
    }
  }
  Wire.setClock(state.clock);
}

static void scan() {
  Wire.setClock(100000);
  char out[sizeof(State::scan)] = "";
  size_t n = 0;
  for (uint8_t a = 8; a < 0x78 && n < sizeof(out) - 6; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) n += snprintf(out + n, sizeof(out) - n, "0x%02X ", a);
  }
  if (!n) strcpy(out, "aucun");
  for (size_t i = 0; i < sizeof(out); i++) state.scan[i] = out[i];
  Wire.setClock(state.clock);
}

static void task(void *) {
  scdInit();
  uint32_t lastScdTry = millis(), lastDetect = 0, lastPoll = 0, lastFps = millis(), frames = 0;
  int errStreak = 0;
  for (;;) {
    uint32_t now = millis();
    if (reqStop) {
      Wire.setClock(400000);
      scdCmd(0x3F86);                      // SCD40 : arrêt des mesures
      vTaskDelay(pdMS_TO_TICKS(500));
      stopped = true;
      vTaskSuspend(nullptr);
    }
    if (reqClock) { state.clock = reqClock; reqClock = 0; Wire.setClock(state.clock); errStreak = 0; }
    if (reqRate >= 0) { if (state.camPresent) mlxSetRate(reqRate); else state.rate = reqRate; reqRate = -1; }
    if (reqScan) { reqScan = false; scan(); }
    if (!state.scdPresent && now - lastScdTry >= 5000) {      // nouvel essai toutes les 5 s
      lastScdTry = now;
      Wire.setClock(100000);
      Wire.beginTransmission(SCD);
      bool here = Wire.endTransmission() == 0;
      Wire.setClock(state.clock);
      if (here) { scdInit(); Serial.printf("[SCD40] %s\n", state.scdPresent ? "détecté" : "répond mais refuse de démarrer"); }
    }
    if (state.scdPresent && state.scdEnabled && now - lastPoll >= 2000) { lastPoll = now; scdPoll(); }
    if (now - lastFps >= 1000) { state.subFps = frames * 1000.0f / (now - lastFps); frames = 0; lastFps = now; }

    if (!state.camPresent) {
      if (now - lastDetect >= 2000) { lastDetect = now; state.camPresent = mlxDetect(); }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    if (!state.camEnabled) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }

    uint16_t st;
    bool ok = mlxRead(0x8000, &st, 1);
    if (ok && (st & 0x0008)) {
      mlxWrite(0x8000, 0x0030);            // acquitter AVANT de lire
      uint32_t t0 = micros();
      ok = mlxRead(0x0400, work.ram, 832);
      if (ok) {
        state.readUs = micros() - t0;
        work.subpage = st & 1;
        work.seq++;
        xSemaphoreTake(lock, portMAX_DELAY);
        memcpy(&shared, &work, sizeof(Packet));
        xSemaphoreGive(lock);
        frames++;
        errStreak = 0;
      }
    }
    if (!ok) {
      state.errors = state.errors + 1;
      if (++errStreak >= 5 && state.clock > 400000) {      // repli automatique
        state.clock = state.clock > 800000 ? 800000 : 400000;
        Wire.setClock(state.clock);
        Serial.printf("[I2C] Erreurs : repli à %lu kHz\n", (unsigned long)state.clock / 1000);
        errStreak = 0;
      }
    }
    vTaskDelay(1);
  }
}

void shutdown() {
  reqStop = true;
  uint32_t t0 = millis();
  while (!stopped && millis() - t0 < 2000) delay(10);
}

void begin() {
  lock = xSemaphoreCreateMutex();
  Wire.setBufferSize(1700);
  Wire.begin(cfg::PIN_SDA, cfg::PIN_SCL);
  Wire.setClock(400000);
  xTaskCreate(task, "i2c", 6144, nullptr, 2, nullptr);
}
}
