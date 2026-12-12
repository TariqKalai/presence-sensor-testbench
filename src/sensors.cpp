#include <driver/i2s_std.h>
#include <math.h>
#include "config.h"
#include "sensors.h"
#include "radar.h"

namespace sensors {
State state;
static i2s_chan_handle_t mic = nullptr;

static void micBegin() {
  i2s_chan_config_t ch = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  ch.dma_desc_num = 4;
  ch.dma_frame_num = 256;
  if (i2s_new_channel(&ch, nullptr, &mic) != ESP_OK) return;
  i2s_std_config_t c = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)cfg::PIN_BCLK,
      .ws   = (gpio_num_t)cfg::PIN_WS,
      .dout = I2S_GPIO_UNUSED,
      .din  = (gpio_num_t)cfg::PIN_DIN,
      .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false },
    },
  };
  state.micPresent = i2s_channel_init_std_mode(mic, &c) == ESP_OK && i2s_channel_enable(mic) == ESP_OK;
}

static void micUpdate() {
  if (!state.micPresent || !state.micEnabled) return;
  int32_t s[256];
  size_t got = 0;
  if (i2s_channel_read(mic, s, sizeof(s), &got, 0) != ESP_OK || got < 16) return;
  int n = got / 8;
  int64_t sum[2] = { 0, 0 };
  for (int i = 0; i < n; i++) { sum[0] += s[2 * i] >> 8; sum[1] += s[2 * i + 1] >> 8; }
  int ch = llabs(sum[0]) >= llabs(sum[1]) ? 0 : 1;
  float dc = (float)sum[ch] / n, sq = 0;
  for (int i = 0; i < n; i++) { float v = (s[2 * i + ch] >> 8) - dc; sq += v * v; }
  float rms = sqrtf(sq / n);
  float db = rms > 1 ? constrain(20.0f * log10f(rms / 8388608.0f), -90.0f, 0.0f) : -90.0f;
  state.micDb += 0.35f * (db - state.micDb);
  state.micPeak = max(db, state.micPeak - 0.3f);
}

// Réglages conservés pendant le deep sleep (utilisés aussi au réveil)
RTC_DATA_ATTR static uint8_t need = 2;
RTC_DATA_ATTR static uint32_t windowS = 10;

uint8_t pirNeed() { return need; }
uint32_t pirWindow() { return windowS; }
void setPirNeed(uint8_t n) { if (n >= 1 && n <= 4) need = n; }
void setPirWindow(uint32_t s) { if (s >= 5 && s <= 60) windowS = s; }

static void pirUpdate() {
  static bool lastRaw = false;
  static uint32_t changed = 0, rise[4] = {}, lastSignal = 0;
  static uint8_t seen = 0;
  uint32_t now = millis();
  bool raw = digitalRead(cfg::PIN_PIR);
  if (raw != lastRaw) { lastRaw = raw; changed = now; }
  else if (raw != state.pir && now - changed >= 20) {
    state.pir = raw;
    if (raw) {
      state.pirCount++;
      state.pirLast = now;
      memmove(rise + 1, rise, 3 * sizeof(rise[0]));   // rise[0] = la plus récente
      rise[0] = now;
      if (seen < 4) seen++;
    } else state.pulseMs = now - state.pirLast;
  }

  if (state.pir) lastSignal = now;
  bool repeated = state.pir && seen >= need && now - rise[need - 1] <= windowS * 1000;
  bool held = state.pir && now - state.pirLast >= PIR_LONG_MS;
  if (!state.presence && (repeated || held)) {
    state.presence = true;
    Serial.println("[PIR] Présence confirmée");
  } else if (state.presence && now - lastSignal > windowS * 1000) {
    state.presence = false;
    Serial.println("[PIR] Calme");
  }
}

void begin() {
  pinMode(cfg::PIN_PIR, INPUT_PULLDOWN);
  micBegin();
  radar::begin();
}

void shutdown() {
  if (state.micPresent) i2s_channel_disable(mic);
  state.micPresent = false;
  radar::shutdown();
}

void update() { pirUpdate(); micUpdate(); radar::update(); }
}
