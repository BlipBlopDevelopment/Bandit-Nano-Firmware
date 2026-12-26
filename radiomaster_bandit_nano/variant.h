#pragma once

// --- SX1276 LoRa SPI & Control (NANO_B_V1.4) ---
#define P_LORA_SCLK         18
#define P_LORA_MISO         19
#define P_LORA_MOSI         23
#define P_LORA_NSS          4
#define P_LORA_RESET        5
#define P_LORA_DIO_0        22
#define P_LORA_DIO_1        21
#define SX1276_USE_RFO_HF   true

// --- SKY66122 Front-End PA / LNA ---
#define PA_TXEN_PIN         33
#define PA_RXEN_PIN         12   // SHARED with OLED SCL — never toggle as raw GPIO
#define PA_APC_DAC_PIN      26   // ESP32 DAC2

// Factory calibration from hardware.json (100mW, 250mW, 500mW, 1000mW)
#define PA_DAC_100MW        168
#define PA_DAC_250MW        148
#define PA_DAC_500MW        128
#define PA_DAC_1000MW       90

#define SX1276_DRIVE_100MW  2
#define SX1276_DRIVE_250MW  6
#define SX1276_DRIVE_500MW  9
#define SX1276_DRIVE_1000MW 12

// --- Cooling Fan & Status LED ---
#define FAN_ENABLE_PIN      2    // Active HIGH
#define PIN_LED_RED         15   // Active LOW (led_red_invert = true)
#define LED_RED_INVERT      true

// --- Secondary ESP8285 Backpack (Disabled in MeshCore) ---
#define BACKPACK_EN_PIN     25
#define BACKPACK_BOOT_PIN   32

// --- OLED Display (SSD1306 128x64, 180-deg Flipped) ---
#define PIN_OLED_SDA        14
#define PIN_OLED_SCL        12   // SHARED with SKY66122 RXEN
#define OLED_I2C_ADDR       0x3C
#define OLED_FLIP_180       true

// --- 5-Way Analog Joystick (GPIO 39 / ADC1_CH3) ---
#define PIN_JOYSTICK_ADC    39
#define JOY_ADC_UP          3227
#define JOY_ADC_DOWN        0
#define JOY_ADC_LEFT        1961
#define JOY_ADC_RIGHT       2668
#define JOY_ADC_ENTER       1290
#define JOY_ADC_IDLE        4095
#define JOY_ADC_TOLERANCE   220

// Disable floating digital button so MeshCore does not falsely enter CLI Rescue
#undef PIN_USER_BTN
