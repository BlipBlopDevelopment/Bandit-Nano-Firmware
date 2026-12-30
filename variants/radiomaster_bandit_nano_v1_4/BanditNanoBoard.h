#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <esp_timer.h>
#include <helpers/ESP32Board.h>

#include "BanditArbiter.h"
#include "BanditHal.h"
#include "BanditJoystick.h"
#include "BanditPowerController.h"
#include "variant.h"

class BanditNanoBoard;

// ESP32 implementation of IBanditHal using static FreeRTOS mutex (zero heap allocation).
class Esp32BanditHal : public IBanditHal {
public:
  Esp32BanditHal();

  void initMutex();
  void setBoardOwner(BanditNanoBoard* owner) { _owner = owner; }
  void setRadioReady(bool ready) { _radioReady = ready; }
  bool isRadioReady() const { return _radioReady; }
  void setWatchdogInitialized(bool init) { _wdtInitialized = init; }

  void setTxEn(bool high) override;
  void setDacPower(uint8_t dacValue) override;
  uint8_t getDacReadback() const override { return _lastDac; }
  void setFan(bool on) override;
  bool getFanState() const override { return _fanOn; }
  void setLed(bool on) override;
  bool lockI2c(uint32_t timeoutUs) override;
  void unlockI2c() override;
  bool isI2cBusy() const override { return false; }
  void flushI2c() override {}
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

private:
  BanditNanoBoard* _owner;
  SemaphoreHandle_t _i2cMutex;
  StaticSemaphore_t _i2cMutexBuf;
  volatile uint8_t _lastDac;
  volatile bool _fanOn;
  volatile bool _radioReady;
  volatile bool _wdtInitialized;
};

class BanditNanoBoard : public ESP32Board {
public:
  BanditNanoBoard();

  void begin();
  void markRadioReady();
  void onBootComplete() override;
  void loop() override;

  const char* getManufacturerName() const override { return "RadioMaster Bandit Nano"; }
  uint32_t getIRQGpio() override { return P_LORA_DIO_0; }  // SX1276 uses DIO0 (GPIO 22)
  uint16_t getBattMilliVolts() override { return 0; }      // No VBAT ADC divider on NANO_B_V1.4

  void onBeforeTransmit() override;
  void onAfterTransmit() override;
  void powerOff() override;
  bool handleCommand(const char* command, uint32_t sender_timestamp, char* reply) override;

  BanditPowerController& powerController() { return _power; }
  BanditRfDisplayArbiter& arbiter() { return _arbiter; }
  BanditJoystick& joystick() { return _joystick; }
  Esp32BanditHal& hal() { return _hal; }

  static bool routePowerFromRadio(int8_t dbm, void* ctx);
  static void onTxCutoffTimer(void* arg);

private:
  Esp32BanditHal _hal;
  BanditPowerController _power;
  BanditRfDisplayArbiter _arbiter;
  BanditJoystick _joystick;
  esp_timer_handle_t _txCutoffTimer;
  volatile bool _txCutoffFired;

  void armTxCutoffTimer();
  void disarmTxCutoffTimer();
};
