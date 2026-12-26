#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <helpers/ESP32Board.h>
#include <helpers/radiolib/CustomSX1276Wrapper.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/SensorManager.h>
#include <helpers/ui/SSD1306Display.h>
#include "variant.h"

enum JoyEvent : uint8_t {
  JOY_NONE = 0,
  JOY_UP,
  JOY_DOWN,
  JOY_LEFT,
  JOY_RIGHT,
  JOY_ENTER,
  JOY_ENTER_LONG
};

struct BanditDiagnostics {
  bool     radioOk;
  bool     oledOk;
  bool     wifiActive;
  bool     bleActive;
  bool     fanOn;
  bool     fanForced;
  uint8_t  powerIdx;        // 0=100mW, 1=250mW, 2=500mW, 3=1000mW
  uint8_t  txDbm;
  uint8_t  dacVal;
  int16_t  lastRssi;
  float    lastSnr;
  int16_t  noiseFloor;
  int      joyAdcRaw;
  uint32_t txCount;
  uint32_t rxCount;
  uint32_t freeHeap;
  uint32_t uptimeSec;
};

class BanditNanoBoard : public ESP32Board {
private:
  uint8_t  _powerIdx      = 0;
  uint8_t  _lastDbm       = 20;
  uint8_t  _lastDac       = PA_DAC_100MW;
  bool     _fanOn         = false;
  bool     _fanForced     = false;
  bool     _txActive      = false;
  uint32_t _lastJoyMs     = 0;
  uint32_t _enterDownMs   = 0;
  bool     _enterLongSent = false;
  JoyEvent _lastRawJoy    = JOY_NONE;

  JoyEvent readJoystickRaw();

public:
  void begin();
  const char* getManufacturerName() const override { return "RadioMaster Bandit Nano"; }

  void onBeforeTransmit() override;
  void onAfterTransmit() override;

  void setLed(bool on);
  void setFan(bool on, bool manualOverride = false);
  bool isFanOn() const { return _fanOn; }
  bool isFanForced() const { return _fanForced; }
  bool isTransmitting() const { return _txActive; }

  void setPowerTier(uint8_t idx);
  void updatePowerMetrics(uint8_t idx, uint8_t dbm, uint8_t dac);
  uint8_t getPowerTier() const { return _powerIdx; }
  uint8_t getCurrentDbm() const { return _lastDbm; }
  uint8_t getCurrentDac() const { return _lastDac; }
  int readJoystickAdc() const { return analogRead(PIN_JOYSTICK_ADC); }

  JoyEvent pollJoystick();
  void collectDiagnostics(BanditDiagnostics& out);
  bool runSelfTest(char* reportBuf, size_t bufLen);
};

extern BanditNanoBoard board;
extern WRAPPER_CLASS radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern SensorManager sensors;
extern SSD1306Display display;

bool radio_init();
mesh::LocalIdentity radio_new_identity();
uint32_t radio_get_rng_seed();
void radio_set_params(float freq, float bw, uint8_t sf, uint8_t cr);
void radio_set_tx_power(int8_t dbm);
bool display_init();
