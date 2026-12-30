#include "MockBanditHardware.h"

#include "variant.h"

static constexpr uint8_t OPMODE_LORA_STANDBY = 0x81;
static constexpr uint8_t OPMODE_LORA_TX      = 0x83;
static constexpr uint8_t OPMODE_LORA_RXCONT  = 0x85;
static constexpr uint8_t OPMODE_LORA_CAD     = 0x87;

static constexpr uint8_t MODEM_STAT_SIG_DET  = 0x01;
static constexpr uint8_t MODEM_STAT_CLEAR    = 0x10;

MockBanditHardware::MockBanditHardware(SafetyAssertionEngine& safety)
    : _safety(safety),
      _nowUs(0),
      _txEn(false),
      _dacValue(PA_DAC_SAFE_IDLE),
      _fanOn(false),
      _ledLogical(false),
      _ledPhysicalPin(true),  // Active LOW => HIGH is OFF
      _i2cLocked(false),
      _i2cBusy(false),
      _rxActive(false),
      _cadActive(false),
      _regVersion(SX1276_EXPECTED_VERSION),
      _regPaConfig(0x02),  // RFO_HF + 2 dBm
      _regOpMode(OPMODE_LORA_STANDBY),
      _regModemStat(MODEM_STAT_CLEAR),
      _lastRfoDbm(SX1276_DRIVE_100MW),
      _joyAdcRaw(JOY_ADC_IDLE),
      _freeHeapBytes(184320),
      _resetReason("Power-on reset"),
      _watchdogFeeds(0),
      _abortTxCount(0),
      _i2cLockCount(0),
      _i2cUnlockCount(0),
      _i2cFlushCount(0),
      _totalDelayUs(0),
      _lastTxEnHighUs(0),
      _lastTxEnLowUs(0),
      _lastDacWriteUs(0) {
  _safety.onDacChanged(_nowUs, _dacValue);
  _safety.onRadioPowerChanged(_nowUs, _lastRfoDbm, false);
  _safety.onFanChanged(_nowUs, _fanOn);
}

void MockBanditHardware::updateModemRegs() {
  if (_txEn) {
    _regOpMode = OPMODE_LORA_TX;
    _regModemStat = 0x00;
  } else if (_cadActive) {
    _regOpMode = OPMODE_LORA_CAD;
    _regModemStat = MODEM_STAT_SIG_DET;
  } else if (_rxActive) {
    _regOpMode = OPMODE_LORA_RXCONT;
    _regModemStat = MODEM_STAT_SIG_DET;
  } else {
    _regOpMode = OPMODE_LORA_STANDBY;
    _regModemStat = MODEM_STAT_CLEAR;
  }
}

void MockBanditHardware::setTxEn(bool high) {
  _txEn = high;
  if (high) {
    _lastTxEnHighUs = _nowUs;
  } else {
    _lastTxEnLowUs = _nowUs;
  }
  updateModemRegs();
  _safety.onTxEnChanged(_nowUs, high);
}

void MockBanditHardware::setDacPower(uint8_t dacValue) {
  _dacValue = dacValue;
  _lastDacWriteUs = _nowUs;
  _safety.onDacChanged(_nowUs, dacValue);
}

uint8_t MockBanditHardware::getDacReadback() const {
  return _dacValue;
}

void MockBanditHardware::setFan(bool on) {
  _fanOn = on;
  _safety.onFanChanged(_nowUs, on);
}

bool MockBanditHardware::getFanState() const {
  return _fanOn;
}

void MockBanditHardware::setLed(bool on) {
  _ledLogical = on;
  _ledPhysicalPin = LED_RED_INVERT ? !on : on;
}

bool MockBanditHardware::lockI2c(uint32_t timeoutUs) {
  (void)timeoutUs;
  if (_i2cLocked) return true;
  _i2cLocked = true;
  _i2cLockCount++;
  return true;
}

void MockBanditHardware::unlockI2c() {
  if (_i2cLocked) {
    _i2cLocked = false;
    _i2cUnlockCount++;
  }
}

bool MockBanditHardware::isI2cBusy() const {
  return _i2cBusy;
}

void MockBanditHardware::flushI2c() {
  if (_i2cBusy) {
    _i2cBusy = false;
    performOledI2cFlush(256);
  }
}

bool MockBanditHardware::isRadioRxOrCadActive() const {
  return _rxActive || _cadActive;
}

void MockBanditHardware::abortRadioTx() {
  _abortTxCount++;
  _regOpMode = OPMODE_LORA_STANDBY;
}

int16_t MockBanditHardware::setRadioRfoPowerDbm(int8_t rfoDbm) {
  _lastRfoDbm = rfoDbm;
  if (rfoDbm < 0) {
    _regPaConfig = static_cast<uint8_t>(rfoDbm + 3);
  } else {
    _regPaConfig = static_cast<uint8_t>(0x70 | (rfoDbm & 0x0F));  // bit 7 = 0 (RFO_HF)
  }
  _safety.onRadioPowerChanged(_nowUs, rfoDbm, false);
  return 0;
}

uint8_t MockBanditHardware::readRadioVersionRegister() const {
  return _regVersion;
}

int MockBanditHardware::readJoystickAdcRaw() const {
  return _joyAdcRaw;
}

uint32_t MockBanditHardware::millisNow() const {
  return static_cast<uint32_t>(_nowUs / 1000ULL);
}

uint64_t MockBanditHardware::microsNow() const {
  return _nowUs;
}

void MockBanditHardware::delayUs(uint32_t us) {
  _totalDelayUs += us;
  _nowUs += us;
  _safety.onTimeAdvanced(_nowUs);
}

void MockBanditHardware::feedWatchdog() {
  _watchdogFeeds++;
}

uint32_t MockBanditHardware::getFreeHeapBytes() const {
  return _freeHeapBytes;
}

const char* MockBanditHardware::getResetReasonStr() const {
  return _resetReason;
}

void MockBanditHardware::setSimulatedClockUs(uint64_t nowUs) {
  _nowUs = nowUs;
  _safety.onTimeAdvanced(_nowUs);
}

void MockBanditHardware::advanceMs(uint32_t ms) {
  _nowUs += static_cast<uint64_t>(ms) * 1000ULL;
  _safety.onTimeAdvanced(_nowUs);
}

void MockBanditHardware::setRadioRxActive(bool rxActive) {
  _rxActive = rxActive;
  updateModemRegs();
  _safety.onRadioRxStateChanged(_nowUs, _rxActive, _cadActive);
}

void MockBanditHardware::setRadioCadActive(bool cadActive) {
  _cadActive = cadActive;
  updateModemRegs();
  _safety.onRadioRxStateChanged(_nowUs, _rxActive, _cadActive);
}

void MockBanditHardware::setRadioVersionRegister(uint8_t ver) {
  _regVersion = ver;
}

void MockBanditHardware::setI2cBusy(bool busy) {
  _i2cBusy = busy;
}

void MockBanditHardware::setJoystickAdcRaw(int adcRaw) {
  _joyAdcRaw = adcRaw;
}

void MockBanditHardware::setFreeHeapBytes(uint32_t bytes) {
  _freeHeapBytes = bytes;
}

void MockBanditHardware::setResetReasonStr(const char* reason) {
  _resetReason = reason;
}

void MockBanditHardware::setHighPowerConfirmedHint(bool confirmed) {
  _safety.onHighPowerConfirmChanged(_nowUs, confirmed);
}

void MockBanditHardware::performOledI2cFlush(uint32_t clockPulses) {
  _i2cFlushCount++;
  _safety.onI2cActivity(_nowUs, clockPulses);
}

void MockBanditHardware::injectRawGpio12Low() {
  _safety.onGpio12RawDriveLow(_nowUs);
}

void MockBanditHardware::injectOledTouchPin(int gpioPin) {
  _safety.onDioPinTouchedByOled(_nowUs, gpioPin);
}

void MockBanditHardware::injectRadioPaBoost(int8_t dbm) {
  _regPaConfig = static_cast<uint8_t>(0x80 | ((dbm - 2) & 0x0F));  // bit 7 = 1 (PA_BOOST)
  _safety.onRadioPowerChanged(_nowUs, dbm, true);
}

void MockBanditHardware::injectDiscreteRxEn(bool high) {
  _safety.onDiscreteRxEnChanged(_nowUs, high);
}

void MockBanditHardware::resetEventCounters() {
  _watchdogFeeds = 0;
  _abortTxCount = 0;
  _i2cLockCount = 0;
  _i2cUnlockCount = 0;
  _i2cFlushCount = 0;
  _totalDelayUs = 0;
}
