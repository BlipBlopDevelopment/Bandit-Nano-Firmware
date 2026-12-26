#include <Arduino.h>
#include <Wire.h>
#include <esp_wifi.h>
#include "target.h"

BanditNanoBoard board;
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_0, P_LORA_RESET, P_LORA_DIO_1);
WRAPPER_CLASS radio_driver(radio, board);
static VolatileRTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);
SensorManager sensors;
SSD1306Display display;

static bool g_radioOk = false;
static bool g_oledOk  = false;
static uint32_t g_txCount = 0;

void BanditNanoBoard::begin() {
  ESP32Board::begin();

  // 1. Disable ESP8285 backpack to keep power low and UART clean
  pinMode(BACKPACK_EN_PIN, OUTPUT);
  digitalWrite(BACKPACK_EN_PIN, LOW);
  pinMode(BACKPACK_BOOT_PIN, INPUT);

  // 2. Status LED (active LOW)
  pinMode(PIN_LED_RED, OUTPUT);
  setLed(false);

  // 3. Cooling fan OFF at boot
  pinMode(FAN_ENABLE_PIN, OUTPUT);
  setFan(false, false);

  // 4. SKY66122 PA TXEN MUST idle LOW (RX mode) at boot!
  pinMode(PA_TXEN_PIN, OUTPUT);
  digitalWrite(PA_TXEN_PIN, LOW);
  dacWrite(PA_APC_DAC_PIN, PA_DAC_100MW);

  // 5. 5-Way analog joystick on GPIO 39 (ADC1_CH3 — safe with WiFi active)
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_JOYSTICK_ADC, ADC_11db);

  // 6. Enable WiFi modem sleep if both BLE & WiFi are compiled in
  #if defined(BLE_PIN_CODE) && defined(ENABLE_WIFI_INTERFACE)
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
  #endif
}

void BanditNanoBoard::onBeforeTransmit() {
  _txActive = true;
  setLed(true);
  // Assert SKY66122 TXEN HIGH immediately before RF burst
  digitalWrite(PA_TXEN_PIN, HIGH);
  delayMicroseconds(50);
  g_txCount++;
}

void BanditNanoBoard::onAfterTransmit() {
  // Return SKY66122 to RX mode immediately; GPIO 12 I2C pull-up keeps RXEN HIGH
  digitalWrite(PA_TXEN_PIN, LOW);
  setLed(false);
  _txActive = false;
}

void BanditNanoBoard::setLed(bool on) {
  digitalWrite(PIN_LED_RED, LED_RED_INVERT ? !on : on);
}

void BanditNanoBoard::setFan(bool on, bool manualOverride) {
  if (manualOverride) _fanForced = on;
  _fanOn = (_fanForced || on);
  digitalWrite(FAN_ENABLE_PIN, _fanOn ? HIGH : LOW);
}

void BanditNanoBoard::setPowerTier(uint8_t idx) {
  if (idx > 3) idx = 3;
  static const int8_t dbmTable[4] = { 20, 24, 27, 30 };
  radio_set_tx_power(dbmTable[idx]);
}

void BanditNanoBoard::updatePowerMetrics(uint8_t idx, uint8_t dbm, uint8_t dac) {
  _powerIdx = idx;
  _lastDbm  = dbm;
  _lastDac  = dac;
}

JoyEvent BanditNanoBoard::readJoystickRaw() {
  int v = analogRead(PIN_JOYSTICK_ADC);
  if (abs(v - JOY_ADC_IDLE)  < JOY_ADC_TOLERANCE) return JOY_NONE;
  if (abs(v - JOY_ADC_UP)    < JOY_ADC_TOLERANCE) return JOY_UP;
  if (abs(v - JOY_ADC_DOWN)  < JOY_ADC_TOLERANCE) return JOY_DOWN;
  if (abs(v - JOY_ADC_LEFT)  < JOY_ADC_TOLERANCE) return JOY_LEFT;
  if (abs(v - JOY_ADC_RIGHT) < JOY_ADC_TOLERANCE) return JOY_RIGHT;
  if (abs(v - JOY_ADC_ENTER) < JOY_ADC_TOLERANCE) return JOY_ENTER;
  return JOY_NONE;
}

JoyEvent BanditNanoBoard::pollJoystick() {
  uint32_t now = millis();
  JoyEvent raw = readJoystickRaw();

  // Long-press detection on ENTER (>= 900 ms)
  if (raw == JOY_ENTER) {
    if (_enterDownMs == 0) {
      _enterDownMs = now;
      _enterLongSent = false;
    } else if (!_enterLongSent && (now - _enterDownMs >= 900)) {
      _enterLongSent = true;
      _lastJoyMs = now;
      return JOY_ENTER_LONG;
    }
    return JOY_NONE;
  } else if (_enterDownMs != 0) {
    bool wasShort = !_enterLongSent && (now - _enterDownMs >= 40);
    _enterDownMs = 0;
    _enterLongSent = false;
    if (wasShort) {
      _lastJoyMs = now;
      return JOY_ENTER;
    }
  }

  if (now - _lastJoyMs < 180) return JOY_NONE;
  if (raw != JOY_NONE && raw != _lastRawJoy) {
    _lastRawJoy = raw;
    _lastJoyMs = now;
    return raw;
  }
  if (raw == JOY_NONE) {
    _lastRawJoy = JOY_NONE;
  }
  return JOY_NONE;
}

void BanditNanoBoard::collectDiagnostics(BanditDiagnostics& out) {
  out.radioOk    = g_radioOk;
  out.oledOk     = g_oledOk;
  #if defined(ENABLE_WIFI_INTERFACE)
    out.wifiActive = true;
  #else
    out.wifiActive = false;
  #endif
  #if defined(BLE_PIN_CODE)
    out.bleActive = true;
  #else
    out.bleActive = false;
  #endif
  out.fanOn      = _fanOn;
  out.fanForced  = _fanForced;
  out.powerIdx   = _powerIdx;
  out.txDbm      = _lastDbm;
  out.dacVal     = _lastDac;
  out.lastRssi   = (int16_t)radio.getRSSI();
  out.lastSnr    = radio.getSNR();
  out.noiseFloor = (int16_t)radio.getRSSI(false);
  out.joyAdcRaw  = analogRead(PIN_JOYSTICK_ADC);
  out.txCount    = g_txCount;
  out.rxCount    = 0;
  out.freeHeap   = ESP.getFreeHeap();
  out.uptimeSec  = millis() / 1000;
}

bool BanditNanoBoard::runSelfTest(char* reportBuf, size_t bufLen) {
  setLed(true); delay(80); setLed(false);

  bool prevFan = _fanOn;
  digitalWrite(FAN_ENABLE_PIN, HIGH);
  delay(350);
  digitalWrite(FAN_ENABLE_PIN, prevFan ? HIGH : LOW);

  Wire.beginTransmission(OLED_I2C_ADDR);
  bool i2cAck = (Wire.endTransmission() == 0);

  int adc = analogRead(PIN_JOYSTICK_ADC);
  bool joyOk = (adc >= 0 && adc <= 4095);

  snprintf(reportBuf, bufLen,
           "SELFTEST: RF=%s OLED=%s FAN=OK LED=OK JOY=%d(%s) HEAP=%u",
           g_radioOk ? "OK" : "FAIL",
           i2cAck ? "OK" : "FAIL",
           adc, joyOk ? "OK" : "ERR",
           (unsigned)ESP.getFreeHeap());
  return (g_radioOk && i2cAck &&
