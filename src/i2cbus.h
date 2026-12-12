#pragma once
#include <Arduino.h>

// Tout le bus I2C (MLX90640 + SCD40) est géré par une seule tâche : pas de conflit.
namespace i2cbus {
struct Packet { uint16_t subpage, seq, ram[832]; };
constexpr size_t CALIB_FLOATS = 17 + 4 * 768;

struct State {
  bool camPresent = false, camEnabled = true, scdPresent = false, scdEnabled = true, scdData = false;
  uint8_t rate = 7;                      // 7 = 64 Hz
  uint32_t clock = 1000000, readUs = 0, errors = 0, lastScd = 0;
  float subFps = 0, temp = 0, hum = 0;
  uint16_t co2 = 0;
  char scan[96] = "";
};
extern volatile State state;

void begin();
void shutdown();                          // avant le deep sleep
void requestRate(uint8_t code);
void requestClock(uint32_t hz);
void requestScan();
const float *calib();                    // nullptr tant que la caméra est absente
bool copyFrame(Packet &out, uint16_t &lastSeq);
}
