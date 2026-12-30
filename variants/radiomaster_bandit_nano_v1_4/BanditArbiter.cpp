#include "BanditArbiter.h"

static constexpr uint32_t I2C_TX_LOCK_TIMEOUT_US = 2000U;
static constexpr uint64_t MAX_TX_DURATION_US =
    static_cast<uint64_t>(BANDIT_MAX_TX_DURATION_MS) * 1000ULL;

BanditRfDisplayArbiter::BanditRfDisplayArbiter(IBanditHal& hal, BanditPowerController& power)
    : _hal(hal),
      _power(power),
      _state(ArbiterState::IDLE_RX),
      _rfArmed(false),
      _txActive(false),
      _oledInTransfer(false),
      _oledDeferred(false),
      _txStartUs(0),
      _i2cDeferralCount(0),
      _i2cTransferCount(0),
      _txCount(0),
      _rxCount(0),
      _txWatchdogTrips(0),
      _txInhibitCount(0) {}

void BanditRfDisplayArbiter::begin(bool startArmed) {
  _rfArmed = startArmed;
  _txActive = false;
  _oledInTransfer = false;
  _oledDeferred = false;
  _txStartUs = 0;
  _state = ArbiterState::IDLE_RX;

  // Safe idle defaults: TXEN LOW (LNA active via PCB strap), DAC at 100 mW safe idle, LED OFF.
  // Option A: GPIO 12 stays strictly owned by TwoWire (I2C SCL idle-high); never raw GPIO.
  _hal.setTxEn(false);
  _power.applySafeIdleBias();
  _hal.setLed(false);
}

void BanditRfDisplayArbiter::setRfArmed(bool armed) {
  _rfArmed = armed;
  if (!armed && _txActive) {
    forceSafeStateFromFault(false);
  }
}

bool BanditRfDisplayArbiter::canTransmit() const {
  return _rfArmed && _state != ArbiterState::FAULT_LOCKOUT && !_txActive;
}

bool BanditRfDisplayArbiter::beginTransmit() {
  if (!_rfArmed || _state == ArbiterState::FAULT_LOCKOUT) {
    _txInhibitCount++;
    return false;
  }
  if (_txActive || _hal.isRadioRxOrCadActive()) {
    return false;
  }

  // 1. Lock I2C mutex and flush/halt any pending OLED transfer before RF TX
  if (!_hal.lockI2c(I2C_TX_LOCK_TIMEOUT_US)) {
    return false;
  }
  if (_hal.isI2cBusy()) {
    _hal.flushI2c();
  }
  if (_hal.isRadioRxOrCadActive()) {
    _hal.unlockI2c();
    return false;
  }

  // 2. Option A: keep GPIO 12 SCL idle-high (no raw GPIO drive). Apply validated DAC + RFO.
  _state = ArbiterState::PRE_TX_SETTLING;
  _hal.setLed(true);
  _power.applyActiveBiasForTx();

  // 3. Assert TXEN HIGH (GPIO 33) and wait deterministic settling dead-time (>= 50 us).
  _hal.setTxEn(true);
  _hal.delayUs(SKY66122_PRE_TX_SETTLE_US);

  _txActive = true;
  _txStartUs = _hal.microsNow();
  _state = ArbiterState::TX_ACTIVE;
  _txCount++;
  return true;
}

void BanditRfDisplayArbiter::endTransmit() {
  if (!_txActive && _state != ArbiterState::PRE_TX_SETTLING && _state != ArbiterState::TX_ACTIVE) {
    return;
  }

  _state = ArbiterState::POST_TX_SETTLING;
  // 1. De-assert TXEN LOW FIRST
  _hal.setTxEn(false);
  // 2. Return DAC GPIO 26 to safe idle bias
  _power.applySafeIdleBias();
  // 3. Wait switching dead-time (>= 20 us) before releasing I2C bus
  _hal.delayUs(SKY66122_POST_TX_SETTLE_US);
  _power.notifyTxFinished();
  _hal.setLed(false);
  _txActive = false;
  // 4. Release I2C mutex so deferred OLED frames may flush on next idle RX window
  _hal.unlockI2c();
  _state = ArbiterState::IDLE_RX;
}

bool BanditRfDisplayArbiter::beginOledTransfer() {
  if (_txActive || _state != ArbiterState::IDLE_RX || _hal.isRadioRxOrCadActive()) {
    _oledDeferred = true;
    _i2cDeferralCount++;
    return false;
  }
  if (!_hal.lockI2c(0)) {
    _oledDeferred = true;
    _i2cDeferralCount++;
    return false;
  }
  // Re-verify RF idle after acquiring mutex to prevent RX/CAD race
  if (_txActive || _state != ArbiterState::IDLE_RX || _hal.isRadioRxOrCadActive()) {
    _hal.unlockI2c();
    _oledDeferred = true;
    _i2cDeferralCount++;
    return false;
  }
  _oledInTransfer = true;
  _oledDeferred = false;
  return true;
}

void BanditRfDisplayArbiter::endOledTransfer() {
  if (!_oledInTransfer) return;
  _oledInTransfer = false;
  _i2cTransferCount++;
  _hal.unlockI2c();
}

void BanditRfDisplayArbiter::requestOledDeferred() {
  _oledDeferred = true;
  _i2cDeferralCount++;
}

void BanditRfDisplayArbiter::tick() {
  _hal.feedWatchdog();
  if (_txActive) {
    uint64_t nowUs = _hal.microsNow();
    if (nowUs >= _txStartUs && (nowUs - _txStartUs) > MAX_TX_DURATION_US) {
      _txWatchdogTrips++;
      forceSafeStateFromFault(true);
    }
  }
}

void BanditRfDisplayArbiter::forceSafeStateFromFault(bool enterLockout) {
  _hal.setTxEn(false);
  _hal.abortRadioTx();
  _power.applySafeIdleBias();
  _hal.delayUs(SKY66122_POST_TX_SETTLE_US);
  _power.notifyTxFinished();
  _hal.setLed(false);
  _txActive = false;
  _oledInTransfer = false;
  _hal.unlockI2c();
  _state = enterLockout ? ArbiterState::FAULT_LOCKOUT : ArbiterState::IDLE_RX;
}

void BanditRfDisplayArbiter::clearFaultLockout() {
  if (_state == ArbiterState::FAULT_LOCKOUT) {
    _hal.setTxEn(false);
    _power.applySafeIdleBias();
    _state = ArbiterState::IDLE_RX;
  }
}
