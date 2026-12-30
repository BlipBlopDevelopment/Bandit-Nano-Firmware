#include "BanditPowerController.h"

static const BanditPowerTier kPowerTiers[BANDIT_POWER_TIER_COUNT] = {
    {100, 20, SX1276_DRIVE_100MW, PA_DAC_100MW, false, false},
    {250, 24, SX1276_DRIVE_250MW, PA_DAC_250MW, true, false},
    {500, 27, SX1276_DRIVE_500MW, PA_DAC_500MW, true, true},
    {1000, 30, SX1276_DRIVE_1000MW, PA_DAC_1000MW, true, true},
};

BanditPowerController::BanditPowerController(IBanditHal& hal)
    : _hal(hal),
      _activeTier(BANDIT_SAFE_DEFAULT_TIER),
      _appliedDac(PA_DAC_SAFE_IDLE),
      _activeRfoDbm(SX1276_DRIVE_100MW),
      _highPowerConfirmed(false),
      _fanMode(FanMode::AUTO),
      _fanOn(false),
      _cooldownActive(false),
      _cooldownUntilMs(0) {}

void BanditPowerController::begin() {
  _activeTier = BANDIT_SAFE_DEFAULT_TIER;
  _highPowerConfirmed = false;
  _fanMode = FanMode::AUTO;
  _cooldownActive = false;
  _cooldownUntilMs = 0;

  // Boot safe: fan OFF, DAC at safe idle (100 mW), SX1276 on RFO_HF +2 dBm
  _fanOn = false;
  _hal.setFan(false);
  _appliedDac = PA_DAC_SAFE_IDLE;
  _hal.setDacPower(PA_DAC_SAFE_IDLE);
  _activeRfoDbm = SX1276_DRIVE_100MW;
  _hal.setRadioRfoPowerDbm(SX1276_DRIVE_100MW);
}

void BanditPowerController::tick() {
  updateFanOutput(_hal.millisNow());
}

void BanditPowerController::updateFanOutput(uint32_t nowMs) {
  if (_cooldownActive && static_cast<int32_t>(_cooldownUntilMs - nowMs) <= 0) {
    _cooldownActive = false;
  }

  bool wantOn = false;
  if (_activeTier >= FAN_MANDATORY_THRESHOLD_TIER) {
    // Hard safety interlock: >= 500 mW ALWAYS forces cooling fan ON
    wantOn = true;
    if (_fanMode == FanMode::OFF) {
      _fanMode = FanMode::AUTO;
    }
  } else if (_fanMode == FanMode::FORCE_ON) {
    wantOn = true;
  } else if (_fanMode == FanMode::AUTO) {
    if (_activeTier >= FAN_AUTO_THRESHOLD_TIER || _cooldownActive) {
      wantOn = true;
    }
  } else {
    // FanMode::OFF allowed only below mandatory threshold (< 500 mW)
    wantOn = false;
  }

  if (wantOn != _fanOn) {
    _fanOn = wantOn;
    _hal.setFan(_fanOn);
  }
}

PowerSetStatus BanditPowerController::applyValidatedTier(uint8_t tierIdx) {
  if (tierIdx >= BANDIT_POWER_TIER_COUNT) {
    return PowerSetStatus::REJECTED_INVALID_TIER;
  }
  const BanditPowerTier& spec = kPowerTiers[tierIdx];
  if (spec.requiresConfirm && !_highPowerConfirmed) {
    return PowerSetStatus::REJECTED_NEEDS_CONFIRM;
  }

  uint8_t prevTier = _activeTier;
  uint32_t nowMs = _hal.millisNow();

  // Turn cooling fan ON BEFORE promoting power tier so DAC never sees fan OFF
  if (spec.requiresFan) {
    if (_fanMode == FanMode::OFF && tierIdx >= FAN_MANDATORY_THRESHOLD_TIER) {
      _fanMode = FanMode::AUTO;
    }
    if (_fanMode != FanMode::OFF || tierIdx >= FAN_MANDATORY_THRESHOLD_TIER) {
      if (!_fanOn) {
        _fanOn = true;
        _hal.setFan(true);
      }
    } else {
      return PowerSetStatus::REJECTED_FAN_LOCKED;
    }
  }

  // Clamp SX1276 drive strictly inside linear RFO_HF range [-4, +12] dBm
  int8_t rfoDbm = spec.sx1276RfoDbm;
  if (rfoDbm > SX1276_MAX_RFO_DBM) rfoDbm = SX1276_MAX_RFO_DBM;
  if (rfoDbm < SX1276_MIN_RFO_DBM) rfoDbm = SX1276_MIN_RFO_DBM;

  if (_hal.setRadioRfoPowerDbm(rfoDbm) != 0) {
    return PowerSetStatus::REJECTED_RADIO_ERROR;
  }

  _activeTier = tierIdx;
  _activeRfoDbm = rfoDbm;

  // Stepping down from >= 250 mW starts post-power cooldown timer
  if (prevTier >= FAN_AUTO_THRESHOLD_TIER && tierIdx < FAN_AUTO_THRESHOLD_TIER) {
    _cooldownActive = true;
    _cooldownUntilMs = nowMs + FAN_COOLDOWN_MS;
  }

  // Keep PA rail at safe idle bias whenever stepping back to Tier 0
  if (tierIdx == BANDIT_SAFE_DEFAULT_TIER) {
    applySafeIdleBias();
  }

  updateFanOutput(nowMs);
  return PowerSetStatus::OK;
}

PowerSetStatus BanditPowerController::setPowerTier(uint8_t tierIdx) {
  return applyValidatedTier(tierIdx);
}

PowerSetStatus BanditPowerController::setPowerDbm(int8_t targetDbm) {
  if (targetDbm < BANDIT_MIN_OUTPUT_DBM) targetDbm = BANDIT_MIN_OUTPUT_DBM;
  if (targetDbm > BANDIT_MAX_OUTPUT_DBM) targetDbm = BANDIT_MAX_OUTPUT_DBM;
  uint8_t tierIdx = tierForDbm(targetDbm);
  return applyValidatedTier(tierIdx);
}

void BanditPowerController::grantHighPowerConfirm() {
  _highPowerConfirmed = true;
}

void BanditPowerController::revokeHighPowerConfirm() {
  _highPowerConfirmed = false;
  if (_activeTier >= FAN_MANDATORY_THRESHOLD_TIER) {
    // Immediate fail-safe drop to 100 mW with safe idle DAC before releasing interlock
    _appliedDac = PA_DAC_SAFE_IDLE;
    _hal.setDacPower(PA_DAC_SAFE_IDLE);
    _activeRfoDbm = SX1276_DRIVE_100MW;
    _hal.setRadioRfoPowerDbm(SX1276_DRIVE_100MW);
    _activeTier = BANDIT_SAFE_DEFAULT_TIER;
    _cooldownActive = true;
    _cooldownUntilMs = _hal.millisNow() + FAN_COOLDOWN_MS;
    updateFanOutput(_hal.millisNow());
  }
}

void BanditPowerController::applyActiveBiasForTx() {
  const BanditPowerTier& spec = kPowerTiers[_activeTier];
  // Defense-in-depth: refuse to bias >= 500 mW if confirmation was somehow absent
  uint8_t targetDac = spec.dacValue;
  int8_t targetRfo = spec.sx1276RfoDbm;
  if (spec.requiresConfirm && !_highPowerConfirmed) {
    targetDac = PA_DAC_SAFE_IDLE;
    targetRfo = SX1276_DRIVE_100MW;
  } else if (spec.requiresFan && !_fanOn) {
    _fanOn = true;
    _hal.setFan(true);
  }
  if (targetDac < PA_DAC_1000MW) {
    targetDac = PA_DAC_1000MW;
  }
  _hal.setRadioRfoPowerDbm(targetRfo);
  _appliedDac = targetDac;
  _hal.setDacPower(targetDac);
}

void BanditPowerController::applySafeIdleBias() {
  _appliedDac = PA_DAC_SAFE_IDLE;
  _hal.setDacPower(PA_DAC_SAFE_IDLE);
}

void BanditPowerController::notifyTxFinished() {
  if (_activeTier >= FAN_AUTO_THRESHOLD_TIER) {
    _cooldownActive = true;
    _cooldownUntilMs = _hal.millisNow() + FAN_COOLDOWN_MS;
    updateFanOutput(_hal.millisNow());
  }
}

bool BanditPowerController::setFanMode(FanMode mode) {
  if (mode == FanMode::OFF && _activeTier >= FAN_MANDATORY_THRESHOLD_TIER) {
    // Hard-block turning fan OFF at 500 mW or 1 W
    updateFanOutput(_hal.millisNow());
    return false;
  }
  _fanMode = mode;
  updateFanOutput(_hal.millisNow());
  return true;
}

uint32_t BanditPowerController::getCooldownRemainingMs() const {
  if (!_cooldownActive) return 0;
  int32_t rem = static_cast<int32_t>(_cooldownUntilMs - _hal.millisNow());
  return (rem > 0) ? static_cast<uint32_t>(rem) : 0;
}

uint16_t BanditPowerController::getOutputMw() const {
  return kPowerTiers[_activeTier].mw;
}

int8_t BanditPowerController::getOutputDbm() const {
  return kPowerTiers[_activeTier].outputDbm;
}

int8_t BanditPowerController::getSx1276RfoDbm() const {
  return _activeRfoDbm;
}

uint8_t BanditPowerController::getActiveDacValue() const {
  return kPowerTiers[_activeTier].dacValue;
}

const BanditPowerTier& BanditPowerController::getTierSpec(uint8_t tierIdx) {
  if (tierIdx >= BANDIT_POWER_TIER_COUNT) {
    return kPowerTiers[BANDIT_SAFE_DEFAULT_TIER];
  }
  return kPowerTiers[tierIdx];
}

uint8_t BanditPowerController::tierForDbm(int8_t dbm) {
  if (dbm <= 21) return 0;  // 100 mW (20 dBm)
  if (dbm <= 25) return 1;  // 250 mW (24 dBm)
  if (dbm <= 28) return 2;  // 500 mW (27 dBm)
  return 3;                 // 1000 mW (30 dBm)
}

const char* BanditPowerController::fanModeName(FanMode mode) {
  switch (mode) {
    case FanMode::AUTO: return "AUTO";
    case FanMode::FORCE_ON: return "FORCE ON";
    case FanMode::OFF: return "OFF";
  }
  return "AUTO";
}

bool BanditPowerController::tierRequiresConfirm(uint8_t tierIdx) {
  if (tierIdx >= BANDIT_POWER_TIER_COUNT) return true;
  return kPowerTiers[tierIdx].requiresConfirm;
}
