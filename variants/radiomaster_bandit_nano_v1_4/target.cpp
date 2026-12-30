#include "target.h"

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

BanditNanoBoard board;

static SPIClass lora_spi(VSPI);
static Module lora_module(P_LORA_NSS, P_LORA_DIO_0, P_LORA_RESET, P_LORA_DIO_1, lora_spi);
BanditSX1276 radio(&lora_module);
WRAPPER_CLASS radio_driver(radio, board);

ESP32RTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);
SensorManager sensors;

DISPLAY_CLASS display;
UITask ui_task(&board, &display);

bool radio_init() {
  fallback_clock.begin();
  rtc_clock.begin(Wire);
  if (!radio.std_init(&lora_spi)) {
    return false;
  }
  board.markRadioReady();
  return true;
}

mesh::LocalIdentity radio_new_identity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
