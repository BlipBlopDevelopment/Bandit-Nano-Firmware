#pragma once
#include <stdint.h>
#include "Wire.h"
#include "SPI.h"
#define SSD1306_BLACK 0
#define SSD1306_WHITE 1
struct Adafruit_SSD1306 {
  Adafruit_SSD1306(int, int, TwoWire*, int) {}
  Adafruit_SSD1306(int, int, SPIClass*, int, int, int) {}
};
