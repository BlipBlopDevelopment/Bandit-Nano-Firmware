#pragma once

#include <stddef.h>
#include <stdint.h>

#include "BanditArbiter.h"
#include "BanditHal.h"
#include "BanditJoystick.h"
#include "BanditPowerController.h"

// Minimal rendering sink implemented by BanditDisplay (ESP32) and VirtualOledFramebuffer (native).
class IBanditCanvas {
public:
  virtual ~IBanditCanvas() = default;
  virtual void clear() = 0;
  virtual void setCursor(int x, int y) = 0;
  virtual void setTextSize(int sz) = 0;
  virtual void setColor(bool white) = 0;
  virtual void print(const char* str) = 0;
  virtual void drawRect(int x, int y, int w, int h) = 0;
  virtual void fillRect(int x, int y, int w, int h) = 0;
  virtual void drawTextCentered(int midX, int y, const char* str) = 0;
  virtual int width() const = 0;
  virtual int height() const = 0;
};

enum class BanditPage : uint8_t {
  STATUS = 0,
  MESSAGES = 1,
  CONNECTIVITY = 2,
  RF_FAN_CONTROL = 3,
  DIAGNOSTICS = 4,
  COUNT = 5
};

enum class BanditRole : uint8_t {
  COMPANION = 0,
  REPEATER = 1,
  ROOM_SERVER = 2
};

struct BanditMessageEntry {
  char sender[20];
  char text[64];
  uint32_t rxMillis;
};

struct BanditUiSnapshot {
  BanditRole role;
  char callsign[24];
  float freqMhz;
  float bwKhz;
  uint8_t sf;
  uint8_t cr;
  int16_t lastRssi;
  float lastSnr;
  int16_t noiseFloor;
  uint32_t uptimeSec;
  char transport[24];
  bool clientConnected;
  uint32_t blePin;
  char wifiIp[20];
  uint16_t contactCount;
  bool radioOk;
  bool oledOk;
};

// Zero-heap 5-page OLED UI state machine & renderer for NANO_B_V1.4.
class BanditUiModel {
public:
  static constexpr size_t MAX_MESSAGES = 16;

  BanditUiModel(IBanditHal& hal, BanditPowerController& power, BanditRfDisplayArbiter& arbiter);

  void reset();
  void setRole(BanditRole role);
  void updateSnapshot(const BanditUiSnapshot& snap);
  void pushMessage(const char* sender, const char* text, uint32_t rxMillis);

  // Input handling (returns true if UI requested a self-advert or state changed visibly)
  bool handleEvent(JoyEvent ev);
  void render(IBanditCanvas& canvas, int lastJoyAdcRaw);

  // Self-test action (non-destructive: verifies SX1276 version 0x12, DAC, I2C, joystick ADC)
  bool runSelfTest();

  // Read-only state queries
  BanditPage getPage() const { return _page; }
  uint8_t getMessageCount() const { return _msgCount; }
  uint8_t getSelectedMessageIndex() const { return _msgSelected; }
  uint8_t getPowerCursorTier() const { return _powerCursorTier; }
  bool isConfirmModalActive() const { return _confirmModalOpen; }
  uint8_t getPendingConfirmTier() const { return _pendingConfirmTier; }
  bool isConfirmCursorYes() const { return _confirmYesSelected; }
  bool isSelfTestPassed() const { return _selfTestPassed; }
  bool isSelfTestExecuted() const { return _selfTestRun; }
  const char* getSelfTestSummary() const { return _selfTestSummary; }
  const char* getStatusNotice() const { return _statusNotice; }
  bool consumeAdvertRequest();
  bool isDirty() const { return _dirty; }
  void clearDirty() { _dirty = false; }

  static const char* roleName(BanditRole role);

private:
  IBanditHal& _hal;
  BanditPowerController& _power;
  BanditRfDisplayArbiter& _arbiter;

  BanditPage _page;
  BanditUiSnapshot _snap;
  BanditMessageEntry _messages[MAX_MESSAGES];
  uint8_t _msgCount;
  uint8_t _msgHead;
  uint8_t _msgSelected;
  uint8_t _powerCursorTier;
  bool _confirmModalOpen;
  uint8_t _pendingConfirmTier;
  bool _confirmYesSelected;
  bool _advertRequested;
  bool _dirty;
  bool _selfTestRun;
  bool _selfTestPassed;
  char _selfTestSummary[24];
  char _statusNotice[24];

  void renderStatus(IBanditCanvas& canvas);
  void renderMessages(IBanditCanvas& canvas);
  void renderConnectivity(IBanditCanvas& canvas);
  void renderRfAndFan(IBanditCanvas& canvas);
  void renderConfirmModal(IBanditCanvas& canvas);
  void renderDiagnostics(IBanditCanvas& canvas, int lastJoyAdcRaw);
  void handleRfFanInput(JoyEvent ev);
  void handleConfirmInput(JoyEvent ev);
};
