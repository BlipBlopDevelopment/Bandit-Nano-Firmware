#pragma once

#include <stdint.h>

#include "BanditHal.h"
#include "BanditPowerController.h"
#include "variant.h"

enum class ArbiterState : uint8_t {
  IDLE_RX = 0,
  PRE_TX_SETTLING,
  TX_ACTIVE,
  POST_TX_SETTLING,
  FAULT_LOCKOUT
};

// Deterministic RF/I2C arbiter for NANO_B_V1.4 (Option A):
//   - GPIO 12 remains strictly owned by TwoWire I2C SCL (idle HIGH via pull-up).
//   - Defers all OLED I2C transfers while SX1276 RX/CAD or TX is active.
//   - Sequences SKY66122 TXEN (GPIO 33) with microsecond dead-times around DAC bias.
//   - Enforces boot-safe RF arming gate and hard TX duration watchdog cutoff.
class BanditRfDisplayArbiter {
public:
  BanditRfDisplayArbiter(IBanditHal& hal, BanditPowerController& power);

  void begin(bool startArmed);

  // Boot-safe RF arming gate (Companion boots SAFE; Repeater/Room Server boot ARMED at 100 mW)
  void setRfArmed(bool armed);
  bool isRfArmed() const { return _rfArmed; }

  // TX gating & deterministic sequencing
  bool canTransmit() const;
  bool beginTransmit();
  void endTransmit();

  // OLED I2C protection gate (zero GPIO 12 clocks during active RX/CAD or TX)
  bool beginOledTransfer();
  void endOledTransfer();
  void requestOledDeferred();
  bool hasPendingOledFlush() const { return _oledDeferred; }
  void clearPendingOledFlush() { _oledDeferred = false; }

  // Periodic watchdog & runaway TX cutoff enforcement (call from loop() / timer)
  void tick();
  void forceSafeStateFromFault(bool enterLockout);
  void clearFaultLockout();

  // Status & diagnostic counters
  ArbiterState getState() const { return _state; }
  bool isTransmitting() const { return _txActive; }
  bool isFaultLockout() const { return _state == ArbiterState::FAULT_LOCKOUT; }
  uint32_t getI2cDeferralCount() const { return _i2cDeferralCount; }
  uint32_t getI2cTransferCount() const { return _i2cTransferCount; }
  uint32_t getTxCount() const { return _txCount; }
  uint32_t getRxCount() const { return _rxCount; }
  void recordRxPacket() { _rxCount++; }
  uint32_t getTxWatchdogTrips() const { return _txWatchdogTrips; }
  uint32_t getTxInhibitCount() const { return _txInhibitCount; }

private:
  IBanditHal& _hal;
  BanditPowerController& _power;
  ArbiterState _state;
  bool _rfArmed;
  bool _txActive;
  bool _oledInTransfer;
  bool _oledDeferred;
  uint64_t _txStartUs;
  uint32_t _i2cDeferralCount;
  uint32_t _i2cTransferCount;
  uint32_t _txCount;
  uint32_t _rxCount;
  uint32_t _txWatchdogTrips;
  uint32_t _txInhibitCount;
};
