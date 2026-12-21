#include <Arduino.h>
#include <Wire.h>
#include "target.h"

enum JoyEvent {
  JOY_NONE = 0,
  JOY_UP,
  JOY_DOWN,
  JOY_LEFT,
  JOY_RIGHT,
  JOY_ENTER
};

class BanditNanoBoard : public ESP32Board {
private:
  uint8_t _currentPowerIdx = 0; // 0=100mW, 1=250mW, 2=500mW, 3=1000mW
  bool _fanForcedOn = false;
  uint32_t _lastJoyMs = 0;
  JoyEvent _lastJoy = JOY_NONE;

  JoyEvent readJoystickRaw() {
    int val = analogRead(PIN_JOYSTICK_ADC);
    if (abs(val - JOY_ADC_IDLE) < 220)  return JOY_NONE;
    if (abs(val - JOY_ADC_UP) < 220)    return JOY_UP;
    if (abs(val - JOY_ADC_DOWN) < 220)  return JOY_DOWN;
    if (abs(val - JOY_ADC_LEFT) < 220)  return JOY_LEFT;
    if (abs(val - JOY_ADC_RIGHT) < 220) return JOY_RIGHT;
    if (abs(val - JOY_ADC_ENTER) < 220) return JOY_ENTER;
    return JOY_NONE;
  }

public:
  uint8_t activeMenuPage = 0; // 0=Status, 1=TX Power, 2=Fan/LED, 3=Companion Info

  void begin() {
    ESP32Board::begin();

    pinMode(BACKPACK_EN_PIN, OUTPUT);
    digitalWrite(BACKPACK_EN_PIN, LOW);

    pinMode(PIN_LED_RED, OUTPUT);
    setLed(false);

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_JOYSTICK_ADC, ADC_11db);

    pinMode(PA_TXEN_PIN, OUTPUT);
    digitalWrite(PA_TXEN_PIN, HIGH);
    dacWrite(PA_APC_DAC_PIN, PA_DAC_100MW);

    pinMode(FAN_ENABLE_PIN, OUTPUT);
    digitalWrite(FAN_ENABLE_PIN, LOW);
  }

  void setLed(bool on) {
    digitalWrite(PIN_LED_RED, (LED_RED_INVERT ? !on : on));
  }

  void setFan(bool on) {
    digitalWrite(FAN_ENABLE_PIN, on ? HIGH : LOW);
  }

  uint8_t getPowerIndex() const { return _currentPowerIdx; }
  bool isFanForced() const { return _fanForcedOn; }

  JoyEvent pollJoystick() {
    uint32_t now = millis();
    if (now - _lastJoyMs < 180) return JOY_NONE;

    JoyEvent ev = readJoystickRaw();
    if (ev != JOY_NONE && ev != _lastJoy) {
      _lastJoy = ev;
      _lastJoyMs = now;
      return ev;
    }
    if (ev == JOY_NONE) {
      _lastJoy = JOY_NONE;
    }
    return JOY_NONE;
  }

  void handleNav(void (*onAdvertTrigger)()) {
    JoyEvent ev = pollJoystick();
    if (ev == JOY_NONE) return;

    switch (ev) {
      case JOY_LEFT:
        activeMenuPage = (activeMenuPage == 0) ? 3 : activeMenuPage - 1;
        break;
      case JOY_RIGHT:
        activeMenuPage = (activeMenuPage + 1) % 4;
        break;
      case JOY_UP:
        if (activeMenuPage == 1 && _currentPowerIdx < 3) {
          _currentPowerIdx++;
          applyPowerIndex(_currentPowerIdx);
        } else if (activeMenuPage == 2) {
          _fanForcedOn = true;
          setFan(true);
        }
        break;
      case JOY_DOWN:
        if (activeMenuPage == 1 && _currentPowerIdx > 0) {
          _currentPowerIdx--;
          applyPowerIndex(_currentPowerIdx);
        } else if (activeMenuPage == 2) {
          _fanForcedOn = false;
          if (_currentPowerIdx < 2) setFan(false);
        }
        break;
      case JOY_ENTER:
        if (activeMenuPage == 0 && onAdvertTrigger != nullptr) {
          setLed(true);
          onAdvertTrigger();
          delay(60);
          setLed(false);
        }
        break;
      default:
        break;
    }
  }

  void applyPowerIndex(uint8_t idx) {
    _currentPowerIdx = idx > 3 ? 3 : idx;
    const uint8_t dbmMap[4] = { 20, 24, 27, 30 };
    radio_set_tx_power(dbmMap[_currentPowerIdx]);
  }
};

BanditNanoBoard board;
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_0, P_LORA_RESET, P_LORA_DIO_1);
WRAPPER_CLASS radio_driver(radio, board);
SSD1306Display display;

bool radio_init() {
  SPI.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI, P_LORA_NSS);
  int state = radio.begin(
    LORA_FREQ,
    LORA_BW,
    LORA_SF,
    LORA_CR,
    RADIOLIB_SX127X_SYNC_WORD,
    SX1276_PA_DRIVE_100MW,
    8,
    0,
    true
  );
  return (state == RADIOLIB_ERR_NONE);
}

uint32_t radio_get_rng_seed() {
  return radio.random(0x7FFFFFFF);
}

void radio_set_params(float freq, float bw, uint8_t sf, uint8_t cr) {
  radio.setFrequency(freq);
  radio.setBandwidth(bw);
  radio.setSpreadingFactor(sf);
  radio.setCodingRate(cr);
}

void radio_set_tx_power(uint8_t dbm) {
  if (dbm <= 21) {
    radio.setOutputPower(SX1276_PA_DRIVE_100MW, true);
    dacWrite(PA_APC_DAC_PIN, PA_DAC_100MW);
    if (!board.isFanForced()) board.setFan(false);
  } else if (dbm <= 25) {
    radio.setOutputPower(SX1276_PA_DRIVE_250MW, true);
    dacWrite(PA_APC_DAC_PIN, PA_DAC_250MW);
    if (!board.isFanForced()) board.setFan(false);
  } else if (dbm <= 28) {
    radio.setOutputPower(SX1276_PA_DRIVE_500MW, true);
    dacWrite(PA_APC_DAC_PIN, PA_DAC_500MW);
    board.setFan(true);
  } else {
    radio.setOutputPower(SX1276_PA_DRIVE_1000MW, true);
    dacWrite(PA_APC_DAC_PIN, PA_DAC_1000MW);
    board.setFan(true);
  }
}

bool display_init() {
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  return display.begin(OLED_I2C_ADDR);
}
