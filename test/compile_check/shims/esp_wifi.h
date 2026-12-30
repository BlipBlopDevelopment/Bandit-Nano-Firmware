#pragma once
constexpr int WIFI_PS_MIN_MODEM = 1;
inline int esp_wifi_set_ps(int) { return 0; }
