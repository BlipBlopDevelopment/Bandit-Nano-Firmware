#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <helpers/ui/DisplayDriver.h>
#include <helpers/ui/SSD1306Display.h>

#include "BanditArbiter.h"
#include "BanditUiModel.h"
#include "variant.h"

// Arbiter-protected OLED wrapper for SSD1306 128x64 (0x3C, 180-deg rotated, PIN_OLED_RESET=-1).
// Guarantees ZERO I2C clock edges on GPIO 12 (SCL) while SX1276 RX/CAD or TX is active;
// deferred frames are flushed automatically when the radio returns to an idle RX window.
class BanditDisplay : public DisplayDriver, public IBanditCanvas {
public:
  BanditDisplay()
      : DisplayDriver(OLED_WIDTH, OLED_HEIGHT),
        _inner(),
        _arbiter(nullptr),
        _oledOk(false),
        _pendingFlush(false) {}

  void attachArbiter(BanditRfDisplayArbiter* arbiter) {
    _arbiter = arbiter;
  }

  bool begin() {
    Wire.setClock(OLED_I2C_FREQ_HZ);
    _oledOk = _inner.begin();
    return _oledOk;
  }

  bool isHardwareOk() const { return _oledOk; }
  bool isOn() override { return _inner.isOn(); }

  void turnOn() override {
    if (_arbiter == nullptr || _arbiter->beginOledTransfer()) {
      _inner.turnOn();
      if (_arbiter != nullptr) _arbiter->endOledTransfer();
    } else {
      _pendingFlush = true;
    }
  }

  void turnOff() override {
    if (_arbiter == nullptr || _arbiter->beginOledTransfer()) {
      _inner.turnOff();
      if (_arbiter != nullptr) _arbiter->endOledTransfer();
    }
  }

  void clear() override {
    _inner.startFrame(UIColor::window_bkg);
  }

  void startFrame(ColorVal bkg = UIColor::window_bkg) override {
    _inner.startFrame(bkg);
  }

  void setTextSize(int sz) override { _inner.setTextSize(sz); }
  void setColor(ColorVal c) override { _inner.setColor(c); }
  void setColor(bool white) override { _inner.setColor(white ? 1 : 0); }
  void setCursor(int x, int y) override { _inner.setCursor(x, y); }
  void print(const char* str) override { _inner.print(str); }
  void fillRect(int x, int y, int w, int h) override { _inner.fillRect(x, y, w, h); }
  void drawRect(int x, int y, int w, int h) override { _inner.drawRect(x, y, w, h); }
  void drawXbm(int x, int y, const uint8_t* bits, int w, int h) override {
    _inner.drawXbm(x, y, bits, w, h);
  }
  uint16_t getTextWidth(const char* str) override { return _inner.getTextWidth(str); }

  void drawTextCentered(int midX, int y, const char* str) override {
    DisplayDriver::drawTextCentered(midX, y, str);
  }

  int width() const override { return DisplayDriver::width(); }
  int height() const override { return DisplayDriver::height(); }

  void endFrame() override {
    if (_arbiter == nullptr) {
      _inner.endFrame();
      _pendingFlush = false;
      return;
    }
    if (_arbiter->beginOledTransfer()) {
      _inner.endFrame();
      _pendingFlush = false;
      _arbiter->endOledTransfer();
    } else {
      // Defer I2C flush until radio state machine confirms idle RX window
      _pendingFlush = true;
    }
  }

  void flushPending() {
    if (!_pendingFlush || _arbiter == nullptr) return;
    if (_arbiter->beginOledTransfer()) {
      _inner.endFrame();
      _pendingFlush = false;
      _arbiter->endOledTransfer();
    }
  }

  bool hasPendingFlush() const { return _pendingFlush; }

private:
  SSD1306Display _inner;
  BanditRfDisplayArbiter* _arbiter;
  bool _oledOk;
  bool _pendingFlush;
};
