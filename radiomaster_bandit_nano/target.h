#pragma once

#include <MeshCore.h>
#include <helpers/esp32/ESP32Board.h>
#include <helpers/radiolib/CustomSX1276Wrapper.h>
#include <helpers/ui/SSD1306Display.h>

extern ESP32Board board;
extern WRAPPER_CLASS radio_driver;
extern SSD1306Display display;

bool radio_init();
uint32_t radio_get_rng_seed();
void radio_set_params(float freq, float bw, uint8_t sf, uint8_t cr);
void radio_set_tx_power(uint8_t dbm);
bool display_init();
