#pragma once

#include <stdint.h>

#include "BanditHal.h"
#include "SafetyAssertionEngine.h"

// Emulates all NANO_B_V1.4 hardware registers, GPIOs, ADC, and timing for native tests & sim.
class MockBanditHardware : public IBanditHal {
public:
  explicit MockBanditHardware(SafetyAssertionEngine& safety);

  // IBanditHal overrides
  void setTxEn(bool high) override;
  void setDacPower(uint8_t dacValue) override;
  uint8_t getDacReadback() const override;
  void setFan(bool on) override;
  bool getFanState() const override;
  void setLed(bool on) override;
  bool lockI2c(uint32_t timeoutUs) override;
  void unlockI2c() override;
  bool isI2cBusy() const override;
  void flushI2c() override;
  bool isRadioRxOrCadActive() const override;
  void abortRadioTx() override;
  int16_t setRadioRfoPowerDbm(int8_t rfoDbm) override;
  uint8_t readRadioVersionRegister() const override;
  int readJoystickAdcRaw() const override;
  uint32_t millisNow() const override;
  uint64_t microsNow() const override;
  void delayUs(uint32_t us) override;
  void feedWatchdog() override;
  uint32_t getFreeHeapBytes() const override;
  const char* getResetReasonStr() const override;

  // Test & simulator stimulus hooks
  void setSimulatedClockUs(uint64_t nowUs);
  void advanceMs(uint32_t ms);
  void setRadioRxActive(bool rxActive);
  void setRadioCadActive(bool cadActive);
  void setRadioVersionRegister(uint8_t ver);
  void setI2cBusy(bool busy);
  void setJoystickAdcRaw(int adcRaw);
  void setFreeHeapBytes(uint32_t bytes);
  void setResetReasonStr(const char* reason);
  void setHighPowerConfirmedHint(bool confirmed);
  void performOledI2cFlush(uint32_t clockPulses = 1024);

  // Negative fault-injection helpers (bypass arbiter intentionally)
  void injectRawGpio12Low();
  void injectOledTouchPin(int gpioPin);
  void injectRadioPaBoost(int8_t dbm);
  void injectDiscreteRxEn(bool high);

  // State inspection
  bool getTxEnPin() const { return _txEn; }
  bool getLedPinPhysical() const { return _ledPhysicalPin; }  // active LOW on GPIO 15
  bool getLedLogical() const { return _ledLogical; }
  uint32_t getWatchdogFeeds() const { return _watchdogFeeds; }
  uint32_t getAbortTxCount() const { return _abortTxCount; }
  uint32_t getI2cLockCount() const { return _i2cLockCount; }
  uint32_t getI2cUnlockCount() const { return _i2cUnlockCount; }
  uint32_t getI2cFlushCount() const { return _i2cFlushCount; }
  uint32_t getTotalDelayUs() const { return _totalDelayUs; }
  uint64_t getLastTxEnHighUs() const { return _lastTxEnHighUs; }
  uint64_t getLastTxEnLowUs() const { return _lastTxEnLowUs; }
  uint64_t getLastDacWriteUs() const { return _lastDacWriteUs; }
  uint8_t getSx1276RegPaConfig() const { return _regPaConfig; }
  uint8_t getSx1276RegOpMode() const { return _regOpMode; }
  uint8_t getSx1276RegModemStat() const { return _regModemStat; }
  int8_t getLastRfoDbm() const { return _lastRfoDbm; }
  bool isI2cLocked() const { return _i2cLocked; }
  void resetEventCounters();

private:
  SafetyAssertionEngine& _safety;
  uint64_t _nowUs;
  bool _txEn;
  uint8_t _dacValue;
  bool _fanOn;
  bool _ledLogical;
  bool _ledPhysicalPin;
  bool _i2cLocked;
  bool _i2cBusy;
  bool _rxActive;
  bool _cadActive;
  uint8_t _regVersion;
  uint8_t _regPaConfig;
  uint8_t _regOpMode;
  uint8_t _regModemStat;
  int8_t _lastRfoDbm;
  int _joyAdcRaw;
  uint32_t _freeHeapBytes;
  const char* _resetReason;
  uint32_t _watchdogFeeds;
  uint32_t _abortTxCount;
  uint32_t _i2cLockCount;
  uint32_t _i2cUnlockCount;
  uint32_t _i2cFlushCount;
  uint32_t _totalDelayUs;
  uint64_t _lastTxEnHighUs;
  uint64_t _lastTxEnLowUs;
  uint64_t _lastDacWriteUs;

  void updateModemRegs();
};
