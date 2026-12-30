#pragma once

#include <stddef.h>
#include <stdint.h>

enum class ViolationCode : uint8_t {
  NONE = 0,
  SHOOT_THROUGH_PA_LNA,
  I2C_DURING_RF_ACTIVITY,
  PA_INPUT_OVERDRIVE,
  HIGH_POWER_WITHOUT_FAN,
  HIGH_POWER_UNCONFIRMED,
  TX_WATCHDOG_RUNAWAY,
  DIO_PIN_CLASH,
  GPIO12_RAW_DRIVE_VIOLATION
};

struct SafetyViolation {
  uint64_t timestampUs;
  ViolationCode code;
  char message[96];
};

// Monitors simulated hardware pin/register timelines and enforces NANO_B_V1.4 invariants.
// Supports strict abort-on-violation mode (default for positive tests) and record-only
// mode (for negative fault-injection tests proving every check fires).
class SafetyAssertionEngine {
public:
  static constexpr size_t MAX_VIOLATIONS = 32;
  static constexpr uint64_t DEFAULT_MAX_TX_CUTOFF_US = 5000000ULL;  // 5000 ms
  static constexpr uint64_t DEFAULT_TX_CUTOFF_SLACK_US = 50000ULL;  // 50 ms scheduling slack

  explicit SafetyAssertionEngine(bool abortOnViolation = true);

  void reset();
  void setAbortOnViolation(bool abortOnViolation);
  void setMaxTxCutoffUs(uint64_t cutoffUs);

  // Live hardware timeline events
  void onTxEnChanged(uint64_t nowUs, bool high);
  void onRadioRxStateChanged(uint64_t nowUs, bool rxActive, bool cadActive);
  void onDiscreteRxEnChanged(uint64_t nowUs, bool high);
  void onI2cActivity(uint64_t nowUs, uint32_t clockPulses);
  void onGpio12RawDriveLow(uint64_t nowUs);
  void onDioPinTouchedByOled(uint64_t nowUs, int gpioPin);
  void onDacChanged(uint64_t nowUs, uint8_t dacValue);
  void onRadioPowerChanged(uint64_t nowUs, int8_t rfoDbm, bool paBoostUsed);
  void onFanChanged(uint64_t nowUs, bool on);
  void onHighPowerConfirmChanged(uint64_t nowUs, bool confirmed);
  void onTimeAdvanced(uint64_t nowUs);

  // Read-only inspection
  size_t getViolationCount() const { return _violationCount; }
  const SafetyViolation& getViolation(size_t idx) const { return _violations[idx]; }
  bool hasViolation(ViolationCode code) const;
  uint64_t getI2cClockPulseCount() const { return _i2cClockPulses; }
  bool isTxEn() const { return _txEn; }
  bool isRxActive() const { return _rxActive; }
  bool isCadActive() const { return _cadActive; }
  bool isFanOn() const { return _fanOn; }
  bool isHighPowerConfirmed() const { return _highPowerConfirmed; }
  uint8_t getDacValue() const { return _dacValue; }
  int8_t getRfoDbm() const { return _rfoDbm; }

  static const char* violationCodeName(ViolationCode code);

private:
  bool _abortOnViolation;
  uint64_t _maxTxCutoffUs;
  bool _txEn;
  bool _rxActive;
  bool _cadActive;
  bool _discreteRxEn;
  bool _fanOn;
  bool _highPowerConfirmed;
  uint8_t _dacValue;
  int8_t _rfoDbm;
  bool _paBoostUsed;
  uint64_t _txStartUs;
  uint64_t _i2cClockPulses;
  bool _txRunawayReported;
  SafetyViolation _violations[MAX_VIOLATIONS];
  size_t _violationCount;

  void record(uint64_t nowUs, ViolationCode code, const char* msg);
  void checkDacPowerInterlocks(uint64_t nowUs);
};
