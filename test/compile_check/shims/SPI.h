#pragma once
#include <stdint.h>
constexpr int VSPI = 3;
struct SPIClass {
  explicit SPIClass(int = 0) {}
  void begin(int = -1, int = -1, int = -1, int = -1) {}
};
