#pragma once
#include "Arduino.h"
constexpr int WL_CONNECTED = 3;
struct WiFiClass {
  int status() const { return WL_CONNECTED; }
  IPAddress localIP() const { return IPAddress{{192, 168, 1, 42}}; }
};
extern WiFiClass WiFi;
