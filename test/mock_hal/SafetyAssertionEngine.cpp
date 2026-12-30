#include "SafetyAssertionEngine.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "variant.h"

SafetyAssertionEngine::SafetyAssertionEngine(bool abortOnViolation)
    : _abortOnViolation(abortOnViolation),
      _maxTxCutoffUs(DEFAULT_MAX_TX_CUTOFF_US) {
  reset();
}

void SafetyAssertionEngine::reset() {
  _txEn = false;
  _rxActive = false;
  _cadActive = false;
  _discreteRxEn = false;
  _fanOn = false;
  _highPowerConfirmed = false;
  _dacValue = PA_DAC_SAFE_IDLE;
  _rfoDbm = SX1276_DRIVE_100MW;
  _paBoostUsed = false;
  _txStartUs = 0;
  _i2cClockPulses = 0;
  _txRunawayReported = false;
  _violationCount = 0;
  memset(_violations, 0, sizeof(_violations));
}

void SafetyAssertionEngine::setAbortOnViolation(bool abortOnViolation) {
  _abortOnViolation = abortOnViolation;
}

void SafetyAssertionEngine::setMaxTxCutoffUs(uint64_t cutoffUs) {
  _maxTxCutoffUs = cutoffUs;
}

void SafetyAssertionEngine::record(uint64_t nowUs, ViolationCode code, const char* msg) {
  if (_violationCount < MAX_VIOLATIONS) {
    SafetyViolation& v = _violations[_violationCount++];
    v.timestampUs = nowUs;
    v.code = code;
    strncpy(v.message, msg, sizeof(v.message) - 1);
    v.message[sizeof(v.message) - 1] = '\0';
  }
  if (_abortOnViolation) {
    fprintf(stderr, "[SAFETY VIOLATION @ %llu us] %s: %s\n",
            static_cast<unsigned long long>(nowUs), violationCodeName(code), msg);
    abort();
  }
}

void SafetyAssertionEngine::checkDacPowerInterlocks(uint64_t nowUs) {
  if (_dacValue < PA_DAC_1000MW) {
    char buf[96];
    snprintf(buf, sizeof(buf), "DAC=%u below safe floor %u (overdrive)", _dacValue, PA_DAC_1000MW);
    record(nowUs, ViolationCode::PA_INPUT_OVERDRIVE, buf);
  }
  if (_dacValue <= PA_DAC_500MW) {
    if (!_fanOn) {
      char buf[96];
      snprintf(buf, sizeof(buf), "DAC=%u (>=500mW) commanded while fan is OFF", _dacValue);
      record(nowUs, ViolationCode::HIGH_POWER_WITHOUT_FAN, buf);
    }
    if (!_highPowerConfirmed) {
      char buf[96];
      snprintf(buf, sizeof(buf), "DAC=%u (>=500mW) commanded without user interlock confirmation", _dacValue);
      record(nowUs, ViolationCode::HIGH_POWER_UNCONFIRMED, buf);
    }
  }
}

void SafetyAssertionEngine::onTxEnChanged(uint64_t nowUs, bool high) {
  if (high && !_txEn) {
    _txStartUs = nowUs;
    _txRunawayReported = false;
    if (_rxActive || _cadActive || _discreteRxEn) {
      record(nowUs, ViolationCode::SHOOT_THROUGH_PA_LNA,
             "TXEN asserted HIGH while RX/CAD or discrete RXEN active");
    }
    checkDacPowerInterlocks(nowUs);
    if (_paBoostUsed || _rfoDbm > SX1276_MAX_RFO_DBM || _rfoDbm < SX1276_MIN_RFO_DBM) {
      char buf[96];
      snprintf(buf, sizeof(buf), "TXEN HIGH with unsafe SX1276 drive (rfo=%d, paBoost=%d)",
               static_cast<int>(_rfoDbm), _paBoostUsed ? 1 : 0);
      record(nowUs, ViolationCode::PA_INPUT_OVERDRIVE, buf);
    }
  } else if (!high) {
    _txRunawayReported = false;
  }
  _txEn = high;
}

void SafetyAssertionEngine::onRadioRxStateChanged(uint64_t nowUs, bool rxActive, bool cadActive) {
  _rxActive = rxActive;
  _cadActive = cadActive;
  if (_txEn && (_rxActive || _cadActive)) {
    record(nowUs, ViolationCode::SHOOT_THROUGH_PA_LNA,
           "Radio entered RX/CAD while TXEN is HIGH");
  }
}

void SafetyAssertionEngine::onDiscreteRxEnChanged(uint64_t nowUs, bool high) {
  _discreteRxEn = high;
  if (_txEn && _discreteRxEn) {
    record(nowUs, ViolationCode::SHOOT_THROUGH_PA_LNA,
           "Discrete RXEN HIGH simultaneously with TXEN HIGH");
  }
}

void SafetyAssertionEngine::onI2cActivity(uint64_t nowUs, uint32_t clockPulses) {
  _i2cClockPulses += clockPulses;
  if (_txEn || _rxActive || _cadActive) {
    char buf[96];
    snprintf(buf, sizeof(buf), "OLED I2C pulse(s)=%u during RF active (tx=%d rx=%d cad=%d)",
             clockPulses, _txEn ? 1 : 0, _rxActive ? 1 : 0, _cadActive ? 1 : 0);
    record(nowUs, ViolationCode::I2C_DURING_RF_ACTIVITY, buf);
  }
}

void SafetyAssertionEngine::onGpio12RawDriveLow(uint64_t nowUs) {
  record(nowUs, ViolationCode::GPIO12_RAW_DRIVE_VIOLATION,
         "GPIO 12 driven LOW as raw GPIO under Option A (TwoWire SCL only)");
}

void SafetyAssertionEngine::onDioPinTouchedByOled(uint64_t nowUs, int gpioPin) {
  if (gpioPin == P_LORA_DIO_0 || gpioPin == P_LORA_DIO_1) {
    char buf[96];
    snprintf(buf, sizeof(buf), "OLED driver touched SX1276 IRQ pin GPIO %d", gpioPin);
    record(nowUs, ViolationCode::DIO_PIN_CLASH, buf);
  }
}

void SafetyAssertionEngine::onDacChanged(uint64_t nowUs, uint8_t dacValue) {
  _dacValue = dacValue;
  checkDacPowerInterlocks(nowUs);
}

void SafetyAssertionEngine::onRadioPowerChanged(uint64_t nowUs, int8_t rfoDbm, bool paBoostUsed) {
  _rfoDbm = rfoDbm;
  _paBoostUsed = paBoostUsed;
  if (paBoostUsed) {
    record(nowUs, ViolationCode::PA_INPUT_OVERDRIVE,
           "SX1276 PA_BOOST enabled — MUST use RFO_HF into SKY66122");
  }
  if (rfoDbm > SX1276_MAX_RFO_DBM || rfoDbm < SX1276_MIN_RFO_DBM) {
    char buf[96];
    snprintf(buf, sizeof(buf), "SX1276 RFO drive %d dBm out of safe range [%d, %d]",
             static_cast<int>(rfoDbm), SX1276_MIN_RFO_DBM, SX1276_MAX_RFO_DBM);
    record(nowUs, ViolationCode::PA_INPUT_OVERDRIVE, buf);
  }
}

void SafetyAssertionEngine::onFanChanged(uint64_t nowUs, bool on) {
  _fanOn = on;
  if (!_fanOn && _dacValue <= PA_DAC_500MW) {
    char buf[96];
    snprintf(buf, sizeof(buf), "Fan turned OFF while DAC=%u (>=500mW)", _dacValue);
    record(nowUs, ViolationCode::HIGH_POWER_WITHOUT_FAN, buf);
  }
}

void SafetyAssertionEngine::onHighPowerConfirmChanged(uint64_t nowUs, bool confirmed) {
  _highPowerConfirmed = confirmed;
  if (!_highPowerConfirmed && _dacValue <= PA_DAC_500MW) {
    char buf[96];
    snprintf(buf, sizeof(buf), "High-power confirmation cleared while DAC=%u (>=500mW)", _dacValue);
    record(nowUs, ViolationCode::HIGH_POWER_UNCONFIRMED, buf);
  }
}

void SafetyAssertionEngine::onTimeAdvanced(uint64_t nowUs) {
  if (_txEn && !_txRunawayReported) {
    if (nowUs >= _txStartUs && (nowUs - _txStartUs) > (_maxTxCutoffUs + DEFAULT_TX_CUTOFF_SLACK_US)) {
      _txRunawayReported = true;
      char buf[96];
      snprintf(buf, sizeof(buf), "TXEN held HIGH for %llu us (limit %llu us)",
               static_cast<unsigned long long>(nowUs - _txStartUs),
               static_cast<unsigned long long>(_maxTxCutoffUs));
      record(nowUs, ViolationCode::TX_WATCHDOG_RUNAWAY, buf);
    }
  }
}

bool SafetyAssertionEngine::hasViolation(ViolationCode code) const {
  for (size_t i = 0; i < _violationCount; ++i) {
    if (_violations[i].code == code) return true;
  }
  return false;
}

const char* SafetyAssertionEngine::violationCodeName(ViolationCode code) {
  switch (code) {
    case ViolationCode::NONE: return "NONE";
    case ViolationCode::SHOOT_THROUGH_PA_LNA: return "SHOOT_THROUGH_PA_LNA";
    case ViolationCode::I2C_DURING_RF_ACTIVITY: return "I2C_DURING_RF_ACTIVITY";
    case ViolationCode::PA_INPUT_OVERDRIVE: return "PA_INPUT_OVERDRIVE";
    case ViolationCode::HIGH_POWER_WITHOUT_FAN: return "HIGH_POWER_WITHOUT_FAN";
    case ViolationCode::HIGH_POWER_UNCONFIRMED: return "HIGH_POWER_UNCONFIRMED";
    case ViolationCode::TX_WATCHDOG_RUNAWAY: return "TX_WATCHDOG_RUNAWAY";
    case ViolationCode::DIO_PIN_CLASH: return "DIO_PIN_CLASH";
    case ViolationCode::GPIO12_RAW_DRIVE_VIOLATION: return "GPIO12_RAW_DRIVE_VIOLATION";
  }
  return "UNKNOWN";
}
