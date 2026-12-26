#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include "target.h"

#define MAX_UI_MSGS 12

struct BanditMsgItem {
  char sender[20];
  char text[96];
  uint32_t rxMs;
};

enum BanditPage : uint8_t {
  PAGE_STATUS = 0,
  PAGE_MESSAGES,
  PAGE_CONNECT,   // BLE PIN Code, WiFi IP, USB state
  PAGE_RF_POWER,  // TX Power tier & Fan control
  PAGE_DIAG,      // Live RSSI/SNR/Noise/ADC/Heap + Self-Test
  PAGE_COUNT
};

class BanditUI {
private:
  BanditPage _page = PAGE_STATUS;
  BanditMsgItem _msgs[MAX_UI_MSGS];
  uint8_t _msgCount = 0;
  uint8_t _msgIdx   = 0;
  uint32_t _blePin  = 123456;
  uint32_t _lastDrawMs = 0;
  bool _dirty = true;
  char _testResult[64] = "Press ENT: Run Test";

public:
  void setBlePin(uint32_t pin) { _blePin = pin; _dirty = true; }

  void pushMessage(const char* sender, const char* text) {
    if (_msgCount < MAX_UI_MSGS) {
      _msgCount++;
    } else {
      memmove(&_msgs[0], &_msgs[1], sizeof(BanditMsgItem) * (MAX_UI_MSGS - 1));
    }
    BanditMsgItem& m = _msgs[_msgCount - 1];
    strncpy(m.sender, sender, sizeof(m.sender) - 1);
    m.sender[sizeof(m.sender) - 1] = '\0';
    strncpy(m.text, text, sizeof(m.text) - 1);
    m.text[sizeof(m.text) - 1] = '\0';
    m.rxMs = millis();
    _msgIdx = _msgCount - 1;
    _dirty = true;
  }

  void tick(void (*onSendAdvert)() = nullptr) {
    JoyEvent ev = board.pollJoystick();
    if (ev != JOY_NONE) {
      handleInput(ev, onSendAdvert);
      _dirty = true;
    }

    // Throttle OLED I2C transactions (min 250ms) and NEVER write during TX
    uint32_t now = millis();
    if (!board.isTransmitting() && (_dirty || (now - _lastDrawMs >= 1000))) {
      render();
      _lastDrawMs = now;
      _dirty = false;
    }
  }

  void handleInput(JoyEvent ev, void (*onSendAdvert)()) {
    switch (ev) {
      case JOY_LEFT:
        _page = (BanditPage)((_page == 0) ? (PAGE_COUNT - 1) : (_page - 1));
        break;
      case JOY_RIGHT:
        _page = (BanditPage)((_page + 1) % PAGE_COUNT);
        break;
      case JOY_UP:
        if (_page == PAGE_MESSAGES && _msgCount > 0 && _msgIdx > 0) _msgIdx--;
        else if (_page == PAGE_RF_POWER && board.getPowerTier() < 3) board.setPowerTier(board.getPowerTier() + 1);
        break;
      case JOY_DOWN:
        if (_page == PAGE_MESSAGES && _msgCount > 0 && _msgIdx + 1 < _msgCount) _msgIdx++;
        else if (_page == PAGE_RF_POWER && board.getPowerTier() > 0) board.setPowerTier(board.getPowerTier() - 1);
        break;
      case JOY_ENTER:
        if (_page == PAGE_STATUS && onSendAdvert) onSendAdvert();
        else if (_page == PAGE_RF_POWER) board.setFan(!board.isFanForced(), true);
        else if (_page == PAGE_DIAG) board.runSelfTest(_testResult, sizeof(_testResult));
        break;
      case JOY_ENTER_LONG:
        if (_page == PAGE_STATUS && onSendAdvert) onSendAdvert();
        break;
      default:
        break;
    }
  }

  void render() {
    BanditDiagnostics d;
    board.collectDiagnostics(d);
    display.startFrame();
    display.setTextSize(1);
    display.setCursor(0, 0);

    switch (_page) {
      case PAGE_STATUS:
        display.print("BANDIT NANO  [1/5]\n");
        display.printf("FQ:%.3f SF%d BW%.1f\n", (float)LORA_FREQ, LORA_SF, (float)LORA_BW);
        display.printf("TX:%ddBm  FAN:%s\n", d.txDbm, d.fanOn ? "ON" : "OFF");
        display.printf("MSG:%u  RSSI:%d\n", _msgCount, d.lastRssi);
        display.print("ENT:Advert  < >:Page");
        break;

      case PAGE_MESSAGES:
        display.printf("MESSAGES (%u/%u) [2/5]\n", _msgCount ? (_msgIdx + 1) : 0, _msgCount);
        if (_msgCount == 0) {
          display.print("\nNo messages yet.");
        } else {
          display.printf("%s:\n", _msgs[_msgIdx].sender);
          display.print(_msgs[_msgIdx].text);
        }
        break;

      case PAGE_CONNECT:
        display.print("CONNECTIVITY [3/5]\n");
        display.printf("BLE PIN: %06lu\n", (unsigned long)_blePin);
        display.printf("WiFi: %s\n", WiFi.isConnected() ? WiFi.localIP().toString().c_str() : "Not Connected");
        display.print("USB:  115200 baud\n");
        display.printf("Mode: %s", d.bleActive ? "BLE+WiFi+USB" : "Serial/OTA");
        break;

      case PAGE_RF_POWER: {
        static const uint16_t mw[4] = { 100, 250, 500, 1000 };
        display.print("RF & COOLING [4/5]\n");
        display.printf("Power: %u mW (%ddBm)\n", mw[d.powerIdx], d.txDbm);
        display.printf("DAC2:  %u\n", d.dacVal);
        display.printf("Fan:   %s (%s)\n", d.fanOn ? "ON" : "OFF", d.fanForced ? "MAN" : "AUTO");
        display.print("U/D:Pwr  ENT:Fan");
        break;
      }

      case PAGE_DIAG:
        display.print("DIAGNOSTICS  [5/5]\n");
        display.printf("RF:%s NF:%d SNR:%.1f\n", d.radioOk ? "OK" : "ER", d.noiseFloor, d.lastSnr);
        display.printf("ADC:%d HEAP:%uk\n", d.joyAdcRaw, (unsigned)(d.freeHeap / 1024));
        display.printf("UP:%lus TX:%lu\n", (unsigned long)d.uptimeSec, (unsigned long)d.txCount);
        display.print(_testResult);
        break;
      default:
        break;
    }
    display.endFrame();
  }
};
