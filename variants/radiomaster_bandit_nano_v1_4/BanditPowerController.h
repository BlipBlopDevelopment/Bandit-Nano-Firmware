#pragma once

#include <stdint.h>

#include "BanditHal.h"
#include "variant.h"

struct BanditPowerTier {
  uint16_t mw;
  int8_t outputDbm;
  int8_t sx1276RfoDbm;
  uint8_t dacValue;
  bool requiresFan;
  bool requiresConfirm;
};

enum class FanMode : uint8_t {
  AUTO = 0,
  FORCE_ON = 1,
  OFF = 2
};

enum class PowerSetStatus : uint8_t {
  OK = 0,
  REJECTED_INVALID_TIER,
  REJECTED_NEEDS_CONFIRM,
  REJECTED_FAN_LOCKED,
  REJECTED_RADIO_ERROR
};

// Manages SKY66122 calibrated inverse DAC tiers, SX1276 RFO_HF linear drive limits,
// high-power confirmation interlock (>=500 mW), and cooling fan auto/cooldown logic.
class BanditPowerController {
public:
  explicit BanditPowerController(IBanditHal& hal);

  void begin();
  void tick();

  // Tier-based power selection (0=100mW, 1=250mW, 2=500mW, 3=1000mW)
  PowerSetStatus setPowerTier(uint8_t tierIdx);
  // dBm-based selection (called from MeshCore radio_driver.setTxPower); clamps <= 30 dBm
  // and enforces RFO_HF <= +12 dBm, DAC >= 90, and >=500 mW confirmation/fan interlocks.
  PowerSetStatus setPowerDbm(int8_t targetDbm);

  // High-power (500 mW / 1 W) safety interlock confirmation
  void grantHighPowerConfirm();
  void revokeHighPowerConfirm();
  bool isHighPowerConfirmed() const { return _highPowerConfirmed; }

  // Safe idle vs active TX DAC bias management (called by BanditRfDisplayArbiter)
  void applyActiveBiasForTx();
  void applySafeIdleBias();
  void notifyTxFinished();

  // Fan control (GPIO 2). FanMode::OFF is hard-blocked while tier >= 2 (>= 500 mW).
  bool setFanMode(FanMode mode);
  FanMode getFanMode() const { return _fanMode; }
  bool isFanOn() const { return _fanOn; }
  bool isCooldownActive() const { return _cooldownActive; }
  uint32_t getCooldownRemainingMs() const;

  // Inspection
  uint8_t getPowerTier() const { return _activeTier; }
  uint16_t getOutputMw() const;
  int8_t getOutputDbm() const;
  int8_t getSx1276RfoDbm() const;
  uint8_t getActiveDacValue() const;
  uint8_t getAppliedDacValue() const { return _appliedDac; }

  static const BanditPowerTier& getTierSpec(uint8_t tierIdx);
  static uint8_t tierForDbm(int8_t dbm);
  static const char* fanModeName(FanMode mode);
  static bool tierRequiresConfirm(uint8_t tierIdx);

private:
  IBanditHal& _hal;
  uint8_t _activeTier;
  uint8_t _appliedDac;
  int8_t _activeRfoDbm;
  bool _highPowerConfirmed;
  FanMode _fanMode;
  bool _fanOn;
  bool _cooldownActive;
  uint32_t _cooldownUntilMs;

  void updateFanOutput(uint32_t nowMs);
  PowerSetStatus applyValidatedTier(uint8_t tierIdx);
};
