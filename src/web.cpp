#include <Network.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "config.h"
#include "web.h"
#include "web_page.h"
#include "uwb.h"
#include "i2cbus.h"
#include "sensors.h"
#include "radar.h"
#include "power.h"

namespace web {
static WebServer server(80);
static WiFiServer streamServer(81);     // flux caméra continu (une seule connexion TCP)

static volatile uint32_t sentFrames = 0;

// ---------------- Performances (recalculées chaque seconde) ----------------
static char perf[1400] = "{}";
static uint32_t flashUsed = 0;

static void computePerf(uint32_t elapsedMs, uint32_t loopMaxUs) {
  static TaskStatus_t tasks[32];
  static UBaseType_t prevId[32];
  static uint32_t prevRun[32], prevTotal = 0, prevSent = 0, prevUwb = 0;
  static UBaseType_t prevCount = 0;

  configRUN_TIME_COUNTER_TYPE total = 0;
  UBaseType_t n = uxTaskGetSystemState(tasks, 32, &total);
  uint32_t dt = (uint32_t)total - prevTotal;
  prevTotal = total;
  if (!dt) return;

  char list[700] = "";
  size_t len = 0;
  float idle = 0;
  for (UBaseType_t k = 0; k < n; k++) {
    uint32_t before = 0;
    for (UBaseType_t q = 0; q < prevCount; q++)
      if (prevId[q] == tasks[k].xTaskNumber) before = prevRun[q];
    float pct = 100.0f * ((uint32_t)tasks[k].ulRunTimeCounter - before) / dt;
    if (!strncmp(tasks[k].pcTaskName, "IDLE", 4)) idle += pct;
    else if (len < sizeof(list) - 48)
      len += snprintf(list + len, sizeof(list) - len, "%s[\"%s\",%.1f,%u]", len ? "," : "",
                      tasks[k].pcTaskName, pct, (unsigned)tasks[k].usStackHighWaterMark);
  }
  for (UBaseType_t k = 0; k < n; k++) { prevId[k] = tasks[k].xTaskNumber; prevRun[k] = tasks[k].ulRunTimeCounter; }
  prevCount = n;

  volatile auto &i = i2cbus::state;
  uint32_t sent = sentFrames, ok = uwb::state.ok;
  float sec = elapsedMs / 1000.0f;
  float sentHz = (sent - prevSent) / sec, uwbHz = (ok - prevUwb) / sec;
  prevSent = sent;
  prevUwb = ok;

  snprintf(perf, sizeof(perf),
    "{\"cpu\":%.1f,\"mhz\":%lu,\"loop\":%.1f,\"heap\":%lu,\"min\":%lu,\"block\":%lu,"
    "\"flash\":%lu,\"flashMax\":%lu,\"bus\":%.0f,\"got\":%.1f,\"want\":%.1f,"
    "\"sent\":%.1f,\"kbs\":%.0f,\"uwbHz\":%.1f,\"uwbMs\":%.1f,\"tasks\":[%s]}",
    constrain(100.0f - idle, 0.0f, 100.0f), (unsigned long)getCpuFrequencyMhz(), loopMaxUs / 1000.0f,
    (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(ESP.getMinFreeHeap() / 1024),
    (unsigned long)(ESP.getMaxAllocHeap() / 1024), (unsigned long)(flashUsed / 1024),
    (unsigned long)(ESP.getFreeSketchSpace() / 1024),
    i.readUs * i.subFps / 10000.0f, i.subFps, i.camPresent ? 0.5f * (1 << i.rate) : 0.0f,
    sentHz, sentHz * sizeof(i2cbus::Packet) / 1024.0f, uwbHz, uwb::state.us / 1000.0f, list);
}

static void streamTask(void *) {
  static i2cbus::Packet pkt;
  WiFiClient client;
  uint16_t seq = 0;
  for (;;) {
    WiFiClient next = streamServer.accept();
    if (next) {
      client.stop();
      client = next;
      client.setNoDelay(true);
      vTaskDelay(pdMS_TO_TICKS(20));
      while (client.available()) client.read();
      client.print("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                   "Access-Control-Allow-Origin: *\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
    }
    if (client.connected() && i2cbus::copyFrame(pkt, seq)) {
      if (client.write((const uint8_t *)&pkt, sizeof(pkt)) != sizeof(pkt)) client.stop();
      else sentFrames = sentFrames + 1;
    }
    vTaskDelay(2);
  }
}

static void handleStatus() {
  auto &u = uwb::state;
  auto &s = sensors::state;
  volatile auto &i = i2cbus::state;
  char scan[sizeof(i2cbus::State::scan)];
  for (size_t k = 0; k < sizeof(scan); k++) scan[k] = i.scan[k];
  uint32_t now = millis();
  static char j[1200];
  snprintf(j, sizeof(j),
    "{\"cam\":{\"ok\":%d,\"on\":%d,\"fps\":%.1f,\"ms\":%.1f,\"khz\":%lu,\"err\":%lu,\"rate\":%u},"
    "\"uwb\":{\"ok\":%d,\"on\":%d,\"link\":%d,\"d\":%.2f,\"n\":%lu,\"fail\":%lu},"
    "\"pir\":{\"v\":%d,\"n\":%lu,\"ago\":%ld,\"p\":%d,\"ms\":%lu,\"need\":%u,\"win\":%lu,\"false\":%lu},"
    "\"mic\":{\"ok\":%d,\"on\":%d,\"db\":%.1f,\"peak\":%.1f},"
    "\"scd\":{\"ok\":%d,\"on\":%d,\"data\":%d,\"co2\":%u,\"t\":%.1f,\"h\":%.0f,\"age\":%lu},"
    "\"sys\":{\"heap\":%lu,\"temp\":%.1f,\"up\":%lu,\"rssi\":%d,\"scan\":\"%s\"}}",
    i.camPresent, i.camEnabled, i.subFps, i.readUs / 1000.0f, (unsigned long)(i.clock / 1000), (unsigned long)i.errors, i.rate,
    u.ready, u.enabled, uwb::linked(), u.dist, (unsigned long)u.ok, (unsigned long)u.fail,
    s.pir, (unsigned long)s.pirCount, s.pirCount ? (long)((now - s.pirLast) / 1000) : -1L,
    s.presence, (unsigned long)s.pulseMs, sensors::pirNeed(), (unsigned long)sensors::pirWindow(),
    (unsigned long)power::falseCount(),
    s.micPresent, s.micEnabled, s.micDb, s.micPeak,
    i.scdPresent, i.scdEnabled, i.scdData, i.co2, i.temp, i.hum, (unsigned long)((now - i.lastScd) / 1000),
    (unsigned long)(ESP.getFreeHeap() / 1024), temperatureRead(), (unsigned long)(now / 1000),
    (int)WiFi.RSSI(), scan);
  server.send(200, "application/json", j);
}

static void handleRadar() {
  auto &r = radar::state;
  uint32_t now = millis();
  static char j[780];
  int n = snprintf(j, sizeof(j),
    "{\"live\":%d,\"valid\":%d,\"pres\":%d,\"eng\":%d,\"swap\":%d,\"dbg\":%u,\"bytes\":%lu,\"frames\":%lu,\"bad\":%lu,\"acks\":%lu,"
    "\"target\":%u,\"move\":%u,\"still\":%u,\"det\":%u,\"me\":%u,\"se\":%u,\"trend\":%u,\"ago\":%ld,\"mg\":%u,\"sg\":%u,\"hex\":\"%s\",\"gm\":[",
    r.live, r.valid, r.presence, r.engineering, r.swapped, r.debug,
    (unsigned long)r.bytes, (unsigned long)r.frames, (unsigned long)r.bad, (unsigned long)r.acks,
    r.target, r.moveCm, r.stillCm, r.detCm, r.moveE, r.stillE, r.trend,
    r.lastTarget ? (long)((now - r.lastTarget) / 1000) : -1L, r.maxMoveGate, r.maxStillGate, r.hex);
  for (int i = 0; i < 9; i++) n += snprintf(j + n, sizeof(j) - n, "%s%u", i ? "," : "", r.gMove[i]);
  n += snprintf(j + n, sizeof(j) - n, "],\"gs\":[");
  for (int i = 0; i < 9; i++) n += snprintf(j + n, sizeof(j) - n, "%s%u", i ? "," : "", r.gStill[i]);
  snprintf(j + n, sizeof(j) - n, "]}");
  server.send(200, "application/json", j);
}

static void handleControl() {
  String k = server.arg("k");
  long v = server.arg("v").toInt();
  if (k == "cam") i2cbus::state.camEnabled = v;
  else if (k == "scd") i2cbus::state.scdEnabled = v;
  else if (k == "uwb") uwb::state.enabled = v;
  else if (k == "mic") sensors::state.micEnabled = v;
  else if (k == "rate") i2cbus::requestRate(v);
  else if (k == "clk") i2cbus::requestClock(v);
  else if (k == "scan") i2cbus::requestScan();
  else if (k == "led") uwb::ledsTest(v, 2000);
  else if (k == "swap") radar::swap();
  else if (k == "radardbg") radar::setDebug(v);
  else if (k == "radareng") radar::setEngineering(v);
  else if (k == "uwbinit") uwb::begin();
  else if (k == "pirneed") sensors::setPirNeed(v);
  else if (k == "pirwin") sensors::setPirWindow(v);
  else if (k == "autosleep") power::setAuto(v);
  else if (k == "sleepdelay") power::setDelay(v);
  else if (k == "sleep") power::requestSleep();
  server.send(200, "text/plain", "OK");
}

static void handleCalib() {
  const float *c = i2cbus::calib();
  if (!c) { server.send(503, "text/plain", "camera absente"); return; }
  server.send_P(200, "application/octet-stream", (const char *)c, i2cbus::CALIB_FLOATS * sizeof(float));
}

void begin() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
  WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) delay(250);
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_AP);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    WiFi.softAP(cfg::AP_SSID, cfg::AP_PASS, 6);
  }
  MDNS.begin("uwb-tracker");
  server.on("/", [] { server.send_P(200, "text/html", PAGE); });
  server.on("/status", handleStatus);
  server.on("/radar", handleRadar);
  server.on("/power", [] {
    char j[96];
    snprintf(j, sizeof(j), "{\"auto\":%d,\"delay\":%lu,\"left\":%lu,\"wakes\":%lu}", power::autoSleep(),
             (unsigned long)power::delaySeconds(), (unsigned long)power::secondsLeft(), (unsigned long)power::wakeCount());
    server.send(200, "application/json", j);
  });
  server.on("/stats", [] { server.send(200, "application/json", perf); });
  flashUsed = ESP.getSketchSize();
  server.on("/ctl", handleControl);
  server.on("/calib", handleCalib);
  server.begin();
  streamServer.begin();
  xTaskCreate(streamTask, "stream", 4096, nullptr, 1, nullptr);
}

void update() {
  server.handleClient();

  static uint32_t prevUs = micros(), loopMax = 0, lastPerf = millis();
  uint32_t us = micros(), ms = millis();
  loopMax = max(loopMax, us - prevUs);
  prevUs = us;
  if (ms - lastPerf >= 1000) {
    computePerf(ms - lastPerf, loopMax);
    lastPerf = ms;
    loopMax = 0;
  }
  static uint32_t last = 0;
  if (millis() - last >= 5000) {
    last = millis();
    bool ap = WiFi.getMode() == WIFI_AP;
    Serial.printf("[WIFI] %s http://%s\n", ap ? "Point d'accès" : "Connecté",
                  (ap ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str());
  }
}
}
