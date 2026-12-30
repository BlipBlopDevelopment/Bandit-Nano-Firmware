#include "BanditUiModel.h"

#include <cstdio>
#include <cstring>

static void safeCopy(char* dst, size_t dstLen, const char* src) {
  if (!dst || dstLen == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

BanditUiModel::BanditUiModel(IBanditHal& hal,
                             BanditPowerController& power,
                             BanditRfDisplayArbiter& arbiter)
    : _hal(hal),
      _power(power),
      _arbiter(arbiter),
      _page(BanditPage::STATUS),
      _snap(),
      _messages(),
      _msgCount(0),
      _msgHead(0),
      _msgSelected(0),
      _powerCursorTier(BANDIT_SAFE_DEFAULT_TIER),
      _confirmModalOpen(false),
      _pendingConfirmTier(0),
      _confirmYesSelected(false),
      _advertRequested(false),
      _dirty(true),
      _selfTestRun(false),
      _selfTestPassed(false) {
  reset();
}

void BanditUiModel::reset() {
  _page = BanditPage::STATUS;
  memset(&_snap, 0, sizeof(_snap));
  _snap.role = BanditRole::COMPANION;
  safeCopy(_snap.callsign, sizeof(_snap.callsign), "BanditNano");
  _snap.freqMhz = LORA_FREQ;
  _snap.bwKhz = LORA_BW;
  _snap.sf = LORA_SF;
  _snap.cr = LORA_CR;
  safeCopy(_snap.transport, sizeof(_snap.transport), "USB");
  safeCopy(_snap.wifiIp, sizeof(_snap.wifiIp), "OFF");
  _snap.radioOk = true;
  _snap.oledOk = true;
  memset(_messages, 0, sizeof(_messages));
  _msgCount = 0;
  _msgHead = 0;
  _msgSelected = 0;
  _powerCursorTier = _power.getPowerTier();
  _confirmModalOpen = false;
  _pendingConfirmTier = 0;
  _confirmYesSelected = false;
  _advertRequested = false;
  _selfTestRun = false;
  _selfTestPassed = false;
  safeCopy(_selfTestSummary, sizeof(_selfTestSummary), "E:Run Self-Test");
  _statusNotice[0] = '\0';
  _dirty = true;
}

void BanditUiModel::setRole(BanditRole role) {
  _snap.role = role;
  _dirty = true;
}

void BanditUiModel::updateSnapshot(const BanditUiSnapshot& snap) {
  _snap = snap;
  _dirty = true;
}

void BanditUiModel::pushMessage(const char* sender, const char* text, uint32_t rxMillis) {
  uint8_t slot = static_cast<uint8_t>((_msgHead + _msgCount) % MAX_MESSAGES);
  if (_msgCount < MAX_MESSAGES) {
    _msgCount++;
  } else {
    slot = _msgHead;
    _msgHead = static_cast<uint8_t>((_msgHead + 1) % MAX_MESSAGES);
  }
  BanditMessageEntry& entry = _messages[slot];
  safeCopy(entry.sender, sizeof(entry.sender), sender ? sender : "?");
  safeCopy(entry.text, sizeof(entry.text), text ? text : "");
  entry.rxMillis = rxMillis;
  _msgSelected = static_cast<uint8_t>(_msgCount - 1);
  _dirty = true;
}

bool BanditUiModel::consumeAdvertRequest() {
  bool req = _advertRequested;
  _advertRequested = false;
  return req;
}

const char* BanditUiModel::roleName(BanditRole role) {
  switch (role) {
    case BanditRole::COMPANION: return "COMPANION";
    case BanditRole::REPEATER: return "REPEATER";
    case BanditRole::ROOM_SERVER: return "ROOM SRV";
  }
  return "NODE";
}

bool BanditUiModel::runSelfTest() {
  uint8_t ver = _hal.readRadioVersionRegister();
  uint8_t dac = _hal.getDacReadback();
  int adc = _hal.readJoystickAdcRaw();
  bool rfOk = (ver == SX1276_EXPECTED_VERSION);
  bool dacOk = (dac >= PA_DAC_1000MW);
  bool adcOk = (adc >= 0 && adc <= 4095);
  bool noTxFault = !_arbiter.isFaultLockout();

  _selfTestRun = true;
  _selfTestPassed = (rfOk && dacOk && adcOk && noTxFault);
  snprintf(_selfTestSummary, sizeof(_selfTestSummary),
           "TEST:%s RF%s D%s",
           _selfTestPassed ? "PASS" : "FAIL",
           rfOk ? "+" : "-",
           dacOk ? "+" : "-");
  _dirty = true;
  return _selfTestPassed;
}

void BanditUiModel::handleConfirmInput(JoyEvent ev) {
  switch (ev) {
    case JoyEvent::LEFT:
    case JoyEvent::RIGHT:
    case JoyEvent::UP:
    case JoyEvent::DOWN:
      _confirmYesSelected = !_confirmYesSelected;
      _dirty = true;
      break;
    case JoyEvent::ENTER:
      if (_confirmYesSelected) {
        _power.grantHighPowerConfirm();
        PowerSetStatus st = _power.setPowerTier(_pendingConfirmTier);
        if (st == PowerSetStatus::OK) {
          safeCopy(_statusNotice, sizeof(_statusNotice), "HP UNLOCKED FAN ON");
        } else {
          safeCopy(_statusNotice, sizeof(_statusNotice), "HP REJECTED");
        }
      } else {
        safeCopy(_statusNotice, sizeof(_statusNotice), "CANCELLED (SAFE)");
      }
      _confirmModalOpen = false;
      _confirmYesSelected = false;
      _dirty = true;
      break;
    case JoyEvent::ENTER_LONG:
      _confirmModalOpen = false;
      _confirmYesSelected = false;
      safeCopy(_statusNotice, sizeof(_statusNotice), "CANCELLED (SAFE)");
      _dirty = true;
      break;
    default:
      break;
  }
}

void BanditUiModel::handleRfFanInput(JoyEvent ev) {
  switch (ev) {
    case JoyEvent::UP:
      if (_powerCursorTier + 1 < BANDIT_POWER_TIER_COUNT) {
        _powerCursorTier++;
        _dirty = true;
      }
      break;
    case JoyEvent::DOWN:
      if (_powerCursorTier > 0) {
        _powerCursorTier--;
        _dirty = true;
      }
      break;
    case JoyEvent::ENTER:
      if (BanditPowerController::tierRequiresConfirm(_powerCursorTier) &&
          !_power.isHighPowerConfirmed()) {
        _confirmModalOpen = true;
        _pendingConfirmTier = _powerCursorTier;
        _confirmYesSelected = false;
        _dirty = true;
      } else {
        PowerSetStatus st = _power.setPowerTier(_powerCursorTier);
        if (st == PowerSetStatus::OK) {
          snprintf(_statusNotice, sizeof(_statusNotice), "SET %umW OK",
                   static_cast<unsigned>(_power.getOutputMw()));
        } else {
          safeCopy(_statusNotice, sizeof(_statusNotice), "POWER REJECTED");
        }
        _dirty = true;
      }
      break;
    case JoyEvent::ENTER_LONG: {
      // Cycle Fan mode: AUTO -> FORCE_ON -> OFF (OFF blocked at >= 500 mW)
      FanMode cur = _power.getFanMode();
      FanMode next = (cur == FanMode::AUTO) ? FanMode::FORCE_ON
                   : (cur == FanMode::FORCE_ON) ? FanMode::OFF
                   : FanMode::AUTO;
      if (_power.setFanMode(next)) {
        snprintf(_statusNotice, sizeof(_statusNotice), "FAN:%s",
                 BanditPowerController::fanModeName(next));
      } else {
        safeCopy(_statusNotice, sizeof(_statusNotice), "FAN OFF BLOCKED!");
      }
      _dirty = true;
      break;
    }
    default:
      break;
  }
}

bool BanditUiModel::handleEvent(JoyEvent ev) {
  if (ev == JoyEvent::NONE) return false;

  if (_confirmModalOpen) {
    handleConfirmInput(ev);
    return true;
  }

  if (ev == JoyEvent::LEFT) {
    uint8_t p = static_cast<uint8_t>(_page);
    _page = static_cast<BanditPage>(p == 0 ? static_cast<uint8_t>(BanditPage::COUNT) - 1 : p - 1);
    _statusNotice[0] = '\0';
    _dirty = true;
    return true;
  }
  if (ev == JoyEvent::RIGHT) {
    uint8_t p = static_cast<uint8_t>(_page);
    _page = static_cast<BanditPage>((p + 1) % static_cast<uint8_t>(BanditPage::COUNT));
    _statusNotice[0] = '\0';
    _dirty = true;
    return true;
  }

  switch (_page) {
    case BanditPage::STATUS:
      if (ev == JoyEvent::ENTER) {
        _advertRequested = true;
        safeCopy(_statusNotice, sizeof(_statusNotice), "ADVERT QUEUED");
        _dirty = true;
        return true;
      }
      if (ev == JoyEvent::ENTER_LONG) {
        if (_arbiter.isFaultLockout()) {
          _arbiter.clearFaultLockout();
          safeCopy(_statusNotice, sizeof(_statusNotice), "FAULT CLEARED");
        } else {
          _arbiter.setRfArmed(!_arbiter.isRfArmed());
          safeCopy(_statusNotice, sizeof(_statusNotice),
                   _arbiter.isRfArmed() ? "RF ARMED" : "RF SAFE");
        }
        _dirty = true;
        return true;
      }
      break;

    case BanditPage::MESSAGES:
      if (ev == JoyEvent::UP && _msgCount > 0 && _msgSelected > 0) {
        _msgSelected--;
        _dirty = true;
        return true;
      }
      if (ev == JoyEvent::DOWN && _msgCount > 0 && _msgSelected + 1 < _msgCount) {
        _msgSelected++;
        _dirty = true;
        return true;
      }
      break;

    case BanditPage::RF_FAN_CONTROL:
      handleRfFanInput(ev);
      return true;

    case BanditPage::DIAGNOSTICS:
      if (ev == JoyEvent::ENTER) {
        runSelfTest();
        return true;
      }
      if (ev == JoyEvent::ENTER_LONG && _arbiter.isFaultLockout()) {
        _arbiter.clearFaultLockout();
        safeCopy(_statusNotice, sizeof(_statusNotice), "FAULT CLEARED");
        _dirty = true;
        return true;
      }
      break;

    default:
      break;
  }
  return false;
}

static void drawHeader(IBanditCanvas& canvas, const char* title, uint8_t pageNum) {
  char hdr[24];
  snprintf(hdr, sizeof(hdr), "%-15s [%u/5]", title, static_cast<unsigned>(pageNum));
  canvas.setColor(true);
  canvas.setTextSize(1);
  canvas.setCursor(0, 0);
  canvas.print(hdr);
  canvas.fillRect(0, 9, canvas.width(), 1);
}

void BanditUiModel::renderStatus(IBanditCanvas& canvas) {
  char line[28];
  drawHeader(canvas, roleName(_snap.role), 1);

  canvas.setCursor(0, 12);
  snprintf(line, sizeof(line), "%.21s", _snap.callsign);
  canvas.print(line);

  canvas.setCursor(0, 22);
  snprintf(line, sizeof(line), "%.3fMHz B%.1f SF%u",
           static_cast<double>(_snap.freqMhz),
           static_cast<double>(_snap.bwKhz),
           static_cast<unsigned>(_snap.sf));
  canvas.print(line);

  const char* rfState = _arbiter.isFaultLockout() ? "FAULT"
                      : _arbiter.isRfArmed() ? "ARMED"
                      : "SAFE";
  canvas.setCursor(0, 32);
  snprintf(line, sizeof(line), "TX:%umW  RF:%s",
           static_cast<unsigned>(_power.getOutputMw()), rfState);
  canvas.print(line);

  canvas.setCursor(0, 42);
  snprintf(line, sizeof(line), "RS:%d SN:%+.1f",
           static_cast<int>(_snap.lastRssi),
           static_cast<double>(_snap.lastSnr));
  canvas.print(line);

  canvas.setCursor(0, 54);
  if (_statusNotice[0] != '\0') {
    canvas.print(_statusNotice);
  } else {
    uint32_t h = _snap.uptimeSec / 3600U;
    uint32_t m = (_snap.uptimeSec % 3600U) / 60U;
    uint32_t s = _snap.uptimeSec % 60U;
    snprintf(line, sizeof(line), "UP:%02lu:%02lu:%02lu  E:Adv",
             static_cast<unsigned long>(h),
             static_cast<unsigned long>(m),
             static_cast<unsigned long>(s));
    canvas.print(line);
  }
}

void BanditUiModel::renderMessages(IBanditCanvas& canvas) {
  char line[28];
  char hdr[16];
  snprintf(hdr, sizeof(hdr), "MSGS (%u/%u)",
           static_cast<unsigned>(_msgCount ? _msgSelected + 1 : 0),
           static_cast<unsigned>(_msgCount));
  drawHeader(canvas, hdr, 2);

  if (_msgCount == 0) {
    canvas.setCursor(0, 26);
    canvas.print("No messages yet.");
  } else {
    uint8_t idx = static_cast<uint8_t>((_msgHead + _msgSelected) % MAX_MESSAGES);
    const BanditMessageEntry& m = _messages[idx];
    canvas.setCursor(0, 12);
    snprintf(line, sizeof(line), "From: %.15s", m.sender);
    canvas.print(line);

    // 3 crisp 21-char wrapped rows
    size_t len = strlen(m.text);
    for (int row = 0; row < 3; ++row) {
      size_t off = static_cast<size_t>(row) * 21U;
      if (off >= len) break;
      snprintf(line, sizeof(line), "%.21s", m.text + off);
      canvas.setCursor(0, 24 + row * 10);
      canvas.print(line);
    }
  }
  canvas.setCursor(0, 55);
  canvas.print("U/D:Scroll  < >:Page");
}

void BanditUiModel::renderConnectivity(IBanditCanvas& canvas) {
  char line[40];
  drawHeader(canvas, "CONNECT", 3);

  canvas.setCursor(0, 13);
  snprintf(line, sizeof(line), "IF:%.18s", _snap.transport);
  canvas.print(line);

  canvas.setCursor(0, 23);
  if (_snap.blePin != 0) {
    snprintf(line, sizeof(line), "CLI:%s PIN:%06lu",
             _snap.clientConnected ? "ON " : "OFF",
             static_cast<unsigned long>(_snap.blePin));
  } else {
    snprintf(line, sizeof(line), "Client:%s",
             _snap.clientConnected ? "CONNECTED" : "WAITING");
  }
  canvas.print(line);

  canvas.setCursor(0, 33);
  snprintf(line, sizeof(line), "IP:%.18s", _snap.wifiIp);
  canvas.print(line);

  canvas.setCursor(0, 43);
  snprintf(line, sizeof(line), "Peers:%u", static_cast<unsigned>(_snap.contactCount));
  canvas.print(line);

  canvas.setCursor(0, 54);
  snprintf(line, sizeof(line), "TX:%lu  RX:%lu",
           static_cast<unsigned long>(_arbiter.getTxCount()),
           static_cast<unsigned long>(_arbiter.getRxCount()));
  canvas.print(line);
}

void BanditUiModel::renderConfirmModal(IBanditCanvas& canvas) {
  const BanditPowerTier& spec = BanditPowerController::getTierSpec(_pendingConfirmTier);
  canvas.drawRect(2, 2, canvas.width() - 4, canvas.height() - 4);
  canvas.drawRect(4, 4, canvas.width() - 8, canvas.height() - 8);

  char hdr[24];
  snprintf(hdr, sizeof(hdr), "ENABLE %u mW?", static_cast<unsigned>(spec.mw));
  canvas.drawTextCentered(canvas.width() / 2, 8, hdr);
  canvas.drawTextCentered(canvas.width() / 2, 20, "CONFIRM 12V XT30 +");
  canvas.drawTextCentered(canvas.width() / 2, 30, "915MHz ANTENNA");

  canvas.setCursor(16, 46);
  canvas.print(_confirmYesSelected ? ">YES<" : " YES ");
  canvas.setCursor(74, 46);
  canvas.print(_confirmYesSelected ? " NO " : ">NO<");
}

void BanditUiModel::renderRfAndFan(IBanditCanvas& canvas) {
  if (_confirmModalOpen) {
    renderConfirmModal(canvas);
    return;
  }

  char line[28];
  drawHeader(canvas, "RF & FAN", 4);

  static const char* const kLabels[BANDIT_POWER_TIER_COUNT] = {
      "100mW", "250mW", "500mW", "1W"
  };

  for (uint8_t i = 0; i < BANDIT_POWER_TIER_COUNT; ++i) {
    char mark = (_powerCursorTier == i) ? '>' : ' ';
    char act = (_power.getPowerTier() == i) ? '*' : ' ';
    int x = (i % 2) * 64;
    int y = 14 + (i / 2) * 10;
    snprintf(line, sizeof(line), "%c%c%-5s", mark, act, kLabels[i]);
    canvas.setCursor(x, y);
    canvas.print(line);
  }

  canvas.setCursor(0, 35);
  snprintf(line, sizeof(line), "FAN:%s (%s)",
           _power.isFanOn() ? "ON" : "OFF",
           BanditPowerController::fanModeName(_power.getFanMode()));
  canvas.print(line);

  canvas.setCursor(0, 45);
  snprintf(line, sizeof(line), "DAC:%u RFO:+%ddBm",
           static_cast<unsigned>(_power.getActiveDacValue()),
           static_cast<int>(_power.getSx1276RfoDbm()));
  canvas.print(line);

  canvas.setCursor(0, 55);
  if (_statusNotice[0] != '\0') {
    canvas.print(_statusNotice);
  } else {
    canvas.print("U/D:Pwr E:Set H:Fan");
  }
}

void BanditUiModel::renderDiagnostics(IBanditCanvas& canvas, int lastJoyAdcRaw) {
  char line[40];
  drawHeader(canvas, "DIAG", 5);

  uint8_t ver = _hal.readRadioVersionRegister();
  uint8_t dac = _hal.getDacReadback();
  canvas.setCursor(0, 12);
  snprintf(line, sizeof(line), "SX:0x%02X %s DAC:%u",
           static_cast<unsigned>(ver),
           ver == SX1276_EXPECTED_VERSION ? "OK" : "ER",
           static_cast<unsigned>(dac));
  canvas.print(line);

  canvas.setCursor(0, 22);
  snprintf(line, sizeof(line), "DEF:%lu WDT:%lu",
           static_cast<unsigned long>(_arbiter.getI2cDeferralCount()),
           static_cast<unsigned long>(_arbiter.getTxWatchdogTrips()));
  canvas.print(line);

  canvas.setCursor(0, 32);
  snprintf(line, sizeof(line), "HEAP:%luK ADC:%d",
           static_cast<unsigned long>(_hal.getFreeHeapBytes() / 1024U),
           lastJoyAdcRaw);
  canvas.print(line);

  canvas.setCursor(0, 42);
  snprintf(line, sizeof(line), "RST:%.17s", _hal.getResetReasonStr());
  canvas.print(line);

  canvas.setCursor(0, 54);
  canvas.print(_selfTestSummary);
}

void BanditUiModel::render(IBanditCanvas& canvas, int lastJoyAdcRaw) {
  canvas.clear();
  canvas.setColor(true);
  canvas.setTextSize(1);
  switch (_page) {
    case BanditPage::STATUS:
      renderStatus(canvas);
      break;
    case BanditPage::MESSAGES:
      renderMessages(canvas);
      break;
    case BanditPage::CONNECTIVITY:
      renderConnectivity(canvas);
      break;
    case BanditPage::RF_FAN_CONTROL:
      renderRfAndFan(canvas);
      break;
    case BanditPage::DIAGNOSTICS:
      renderDiagnostics(canvas, lastJoyAdcRaw);
      break;
    default:
      renderStatus(canvas);
      break;
  }
}
