#pragma once
#include <Arduino.h>
#ifndef ROLE_ANCHOR
#define ROLE_ANCHOR 0
#endif

namespace cfg {
// Wi-Fi : STA, puis point d'accès de secours
constexpr const char *WIFI_SSID = "SSID";
constexpr const char *WIFI_PASS = "PASSWORD";
constexpr const char *AP_SSID   = "ESP32-C6-Hub";
constexpr const char *AP_PASS   = "12345678";
// Broches (schéma du PCB). Les broches SPI du BU03 sont dans platformio.ini.
constexpr int PIN_SDA = 0, PIN_SCL = 1, PIN_PIR = 2;
constexpr int PIN_BCLK = 18, PIN_WS = 19, PIN_DIN = 20;
constexpr int PIN_RADAR_RX = 10, PIN_RADAR_TX = 11;   // inversables depuis la page
constexpr int PIN_UWB_WAKEUP = 23;
constexpr float SCD40_TEMP_OFFSET = 6.5f;
}
