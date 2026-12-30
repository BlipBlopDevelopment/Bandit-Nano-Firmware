#pragma once

#include <stdint.h>

// Portable, zero-heap hardware abstraction layer for RadioMaster Bandit Nano (NANO_B_V1.4).
// Implemented by Esp32BanditHal on target hardware and MockBanditHardware in native tests/sim.
class IBanditHal {
public:
  virtual ~IBanditHal() = default;

  // SKY66122 TXEN (GPIO 33) — active HIGH = TX PA, LOW = RX LNA
  virtual void setTxEn(bool high) = 0;

  // SKY66122 APC2 DAC (GPIO 26) — inverse curve (168=100mW, 148=250mW, 128=500mW, 90=1W)
  virtual void setDacPower(uint8_t dacValue) = 0;
  virtual uint8_t getDacReadback() const = 0;

  // Cooling fan (GPIO 2) — active HIGH
  virtual void setFan(bool on) = 0;
  virtual bool getFanState() const = 0;

  // Status LED (GPIO 15) — logical ON/OFF; HAL handles active-LOW inversion
  virtual void setLed(bool on) = 0;

  // Shared I2C bus arbitration (GPIO 14 SDA, GPIO 12 SCL idle-high under Option A)
  virtual bool lockI2c(uint32_t timeoutUs) = 0;
  virtual void unlockI2c() = 0;
  virtual bool isI2cBusy() const = 0;
  virtual void flushI2c() = 0;

  // SX1276 RF state & control (RFO_HF only; never PA_BOOST)
  virtual bool isRadioRxOrCadActive() const = 0;
  virtual void abortRadioTx() = 0;
  virtual int16_t setRadioRfoPowerDbm(int8_t rfoDbm) = 0;
  virtual uint8_t readRadioVersionRegister() const = 0;

  // 5-way analog joystick (GPIO 39 / ADC1_CH3)
  virtual int readJoystickAdcRaw() const = 0;

  // Timekeeping & watchdog
  virtual uint32_t millisNow() const = 0;
  virtual uint64_t microsNow() const = 0;
  virtual void delayUs(uint32_t us) = 0;
  virtual void feedWatchdog() = 0;

  // Diagnostics
  virtual uint32_t getFreeHeapBytes() const = 0;
  virtual const char* getResetReasonStr() const = 0;
};
