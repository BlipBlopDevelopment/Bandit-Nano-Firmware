#pragma once
#include <stddef.h>
#include <stdint.h>
#include "SPI.h"

#define RADIOLIB_ERR_NONE 0
#define RADIOLIB_ERR_INVALID_OUTPUT_POWER -12
#define RADIOLIB_ERR_LORA_HEADER_DAMAGED -16
#define RADIOLIB_CHANNEL_FREE -17
#define RADIOLIB_PREAMBLE_DETECTED -18
#define RADIOLIB_SX126X_SYNC_WORD_PRIVATE 0x12
#define RADIOLIB_SX127X_REG_VERSION 0x42
#define RADIOLIB_NC 0xFFFFFFFF

struct RadioHal {
  int digitalRead(uint32_t) { return 0; }
  void yield() {}
};

struct Module {
  RadioHal* hal = nullptr;
  Module(int, int, int, int, SPIClass&) {}
  Module(int, int, int, int) {}
  int16_t SPIgetRegValue(uint8_t) { return 0x12; }
  uint32_t getIrq() const { return 0; }
  uint32_t getGpio() const { return 0; }
};

struct PhysicalLayer {
  virtual ~PhysicalLayer() = default;
  virtual int16_t setOutputPower(int8_t) { return 0; }
  virtual void setPacketReceivedAction(void (*)()) {}
  virtual int16_t setPreambleLength(size_t) { return 0; }
  virtual int16_t standby() { return 0; }
  virtual int16_t sleep() { return 0; }
  virtual int16_t startReceive() { return 0; }
  virtual int16_t startTransmit(uint8_t*, size_t) { return 0; }
  virtual int16_t finishTransmit() { return 0; }
  virtual int16_t readData(uint8_t*, size_t) { return 0; }
  virtual size_t getPacketLength() { return 0; }
  virtual uint32_t getTimeOnAir(size_t) { return 1000; }
  virtual int16_t scanChannel() { return RADIOLIB_CHANNEL_FREE; }
  virtual int32_t random(int32_t) { return 42; }
  virtual uint8_t randomByte() { return 0x5A; }
  virtual float getRSSI() const { return -80.0f; }
  virtual float getSNR() const { return 7.5f; }
};

struct SX1278 : public PhysicalLayer {
  Module* mod = nullptr;
  uint8_t spreadingFactor = 7;
  SX1278(Module* m) : mod(m) {}
  Module* getMod() { return mod; }
  int16_t setOutputPower(int8_t) override { return 0; }
  int16_t setOutputPower(int8_t, bool) { return 0; }
  int16_t setCurrentLimit(uint8_t) { return 0; }
  int16_t setCRC(int) { return 0; }
  int16_t setFrequency(float) { return 0; }
  int16_t setSpreadingFactor(uint8_t) { return 0; }
  int16_t setBandwidth(float) { return 0; }
  int16_t setCodingRate(uint8_t) { return 0; }
  int16_t startChannelScan() { return 0; }
  uint8_t getModemStatus() { return 0x10; }
  float getRSSI(bool = true) const { return -80.0f; }
  void setRfSwitchPins(uint32_t, uint32_t) {}
};

struct SX1276 : public SX1278 {
  using SX1278::SX1278;
  int16_t begin(float, float, uint8_t, uint8_t, uint8_t, int8_t, uint16_t, uint8_t = 0) { return 0; }
};
#define RADIOLIB_ASSERT(STATE) do { if ((STATE) != RADIOLIB_ERR_NONE) { return (STATE); } } while (0)
