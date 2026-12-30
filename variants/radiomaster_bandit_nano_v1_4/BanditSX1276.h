#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <helpers/radiolib/CustomSX1276Wrapper.h>

#include "BanditArbiter.h"
#include "BanditPowerController.h"
#include "variant.h"

// Hardware-safe Semtech SX1276 driver for RadioMaster Bandit Nano (NANO_B_V1.4).
// Enforces:
//   - RFO_HF output path ONLY (never PA_BOOST; SKY66122 Pin_tx_max = +16 dBm abs max)
//   - Safe +2 dBm startup drive inside std_init() (never MeshCore's +20 dBm default)
//   - All MeshCore setOutputPower() calls routed through BanditPowerController
//   - No RadioLib rfSwitchPins ownership of GPIO 12 (SCL) or GPIO 33 (sequenced by arbiter)
class BanditSX1276 : public CustomSX1276 {
public:
  typedef bool (*PowerRouteCallback)(int8_t dbm, void* ctx);

  explicit BanditSX1276(Module* mod)
      : CustomSX1276(mod), _powerCb(nullptr), _powerCtx(nullptr) {}

  void attachPowerRouter(PowerRouteCallback cb, void* ctx) {
    _powerCb = cb;
    _powerCtx = ctx;
  }

  bool std_init(SPIClass* spi = nullptr) {
    if (spi != nullptr) {
      // Do NOT pass P_LORA_NSS to spi->begin(); RadioLib toggles NSS manually.
      spi->begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
    }

    // Boot directly at safe RFO_HF drive (+2 dBm), NEVER LORA_TX_POWER (20 dBm).
    int16_t status = SX1276::begin(
        LORA_FREQ,
        LORA_BW,
        LORA_SF,
        LORA_CR,
        RADIOLIB_SX126X_SYNC_WORD_PRIVATE,
        SX1276_DRIVE_100MW,
        16);
    if (status != RADIOLIB_ERR_NONE) {
      return false;
    }

    // Explicitly lock SX1276 to RFO_HF pin and safe drive power immediately after init.
    if (applyRawRfoPower(SX1276_DRIVE_100MW) != RADIOLIB_ERR_NONE) {
      return false;
    }
    setCurrentLimit(SX127X_CURRENT_LIMIT);
    setCRC(1);
    return (readVersionRegister() == SX1276_EXPECTED_VERSION);
  }

  // Intercepts RadioLibWrapper::setTxPower() so MeshCore can never engage PA_BOOST
  // or bypass the SKY66122 DAC/fan/confirmation interlocks.
  int16_t setOutputPower(int8_t power) override {
    if (_powerCb != nullptr) {
      return _powerCb(power, _powerCtx) ? RADIOLIB_ERR_NONE : RADIOLIB_ERR_INVALID_OUTPUT_POWER;
    }
    // Fail-safe if called before router attachment: clamp to safe RFO_HF <= +2 dBm.
    return applyRawRfoPower(SX1276_DRIVE_100MW);
  }

  int16_t applyRawRfoPower(int8_t rfoDbm) {
    if (rfoDbm < SX1276_MIN_RFO_DBM) rfoDbm = SX1276_MIN_RFO_DBM;
    if (rfoDbm > SX1276_MAX_RFO_DBM) rfoDbm = SX1276_MAX_RFO_DBM;
    return SX1278::setOutputPower(rfoDbm, true);  // forceRfo = true (RFO_HF ONLY)
  }

  uint8_t readVersionRegister() const {
    Module* m = const_cast<BanditSX1276*>(this)->getMod();
    if (m == nullptr) return 0;
#ifdef RADIOLIB_SX127X_REG_VERSION
    return static_cast<uint8_t>(m->SPIgetRegValue(RADIOLIB_SX127X_REG_VERSION));
#else
    return static_cast<uint8_t>(m->SPIgetRegValue(0x42));
#endif
  }

  void forceStandby() {
    standby();
  }

private:
  PowerRouteCallback _powerCb;
  void* _powerCtx;
};

// Wrapper enforcing boot-safe RF arming gate and tracking RX packet counts/activity for Pages 2 & 3.
class BanditSX1276Wrapper : public CustomSX1276Wrapper {
public:
  typedef void (*RxActivityCallback)(int len, float rssi, float snr, void* ctx);

  BanditSX1276Wrapper(BanditSX1276& radio, mesh::MainBoard& board)
      : CustomSX1276Wrapper(radio, board),
        _arbiter(nullptr),
        _rxCb(nullptr),
        _rxCtx(nullptr) {}

  void attachArbiter(BanditRfDisplayArbiter* arbiter) {
    _arbiter = arbiter;
  }

  void attachRxActivityCallback(RxActivityCallback cb, void* ctx) {
    _rxCb = cb;
    _rxCtx = ctx;
  }

  bool startSendRaw(const uint8_t* bytes, int len) override {
    if (_arbiter != nullptr && !_arbiter->canTransmit()) {
      return false;
    }
    if (isReceivingPacket()) {
      return false;
    }
    return RadioLibWrapper::startSendRaw(bytes, len);
  }

  int recvRaw(uint8_t* bytes, int sz) override {
    int len = RadioLibWrapper::recvRaw(bytes, sz);
    if (len > 0) {
      if (_arbiter != nullptr) {
        _arbiter->recordRxPacket();
      }
      if (_rxCb != nullptr) {
        _rxCb(len, getLastRSSI(), getLastSNR(), _rxCtx);
      }
    }
    return len;
  }

private:
  BanditRfDisplayArbiter* _arbiter;
  RxActivityCallback _rxCb;
  void* _rxCtx;
};
