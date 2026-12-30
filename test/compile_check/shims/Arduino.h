#pragma once
#include <time.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <cmath>
#include <string>

#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define ADC_11db 3
#define ESP_PLATFORM 1
#define ESP32 1
#define ICACHE_RAM_ATTR

using std::isnan;

struct Print {
  virtual ~Print() = default;
  virtual size_t write(uint8_t) { return 1; }
  void print(const char*) {}
  void print(int) {}
  void println(const char* = "") {}
  void println(int) {}
  void printf(const char*, ...) {}
};

struct Stream : public Print {
  int available() { return 0; }
  int read() { return -1; }
  int peek() { return -1; }
  void flush() {}
};

struct HardwareSerial : public Stream {
  void begin(unsigned long) {}
  void flush() {}
};
extern HardwareSerial Serial;

struct IPAddress {
  uint8_t b[4] = {0, 0, 0, 0};
  uint8_t operator[](int i) const { return b[i]; }
};

struct EspClass {
  uint32_t getFreeHeap() const { return 180000; }
};
extern EspClass ESP;

inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return 0; }
inline void dacWrite(int, uint8_t) {}
inline int analogRead(int) { return 4095; }
inline uint32_t analogReadMilliVolts(int) { return 0; }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline void adcAttachPin(int) {}
inline uint32_t millis() { return 0; }
inline void delay(uint32_t) {}
inline void delayMicroseconds(uint32_t) {}
inline float temperatureRead() { return 25.0f; }
inline void setCpuFrequencyMhz(int) {}
inline long random(long, long) { return 0; }
