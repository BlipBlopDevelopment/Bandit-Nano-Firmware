#pragma once

// --- SX1276 SPI & Control Pins (Verified from Bandit Nano hardware.json) ---
#define P_LORA_SCLK        18
#define P_LORA_MISO        19
#define P_LORA_MOSI        23
#define P_LORA_NSS          4
#define P_LORA_RESET        5
#define P_LORA_DIO_0       22
#define P_LORA_DIO_1       21

// --- Skyworks SKY66122 1W PA, LNA, Cooling Fan & ESP8285 Backpack ---
#define PA_TXEN_PIN        33   // SKY66122 TXEN
#define PA_RXEN_PIN        12   // SKY66122 RXEN (shared with OLED SCL; idles HIGH via I2C pull-up)
#define PA_APC_DAC_PIN     26   // ESP32 DAC2 (GPIO 26) -> SKY66122 APC bias
#define FAN_ENABLE_PIN      2   // Radial blower fan control
#define BACKPACK_EN_PIN    25   // Hold LOW to keep secondary ESP8285 disabled
#define BACKPACK_BOOT_PIN  32

// --- SKY66122 Factory Calibrated Power Table (power_values / power_values2) ---
#define SX1276_PA_DRIVE_100MW    2
#define SX1276_PA_DRIVE_250MW    6
#define SX1276_PA_DRIVE_500MW    9
#define SX1276_PA_DRIVE_1000MW  12

#define PA_DAC_100MW           168  // 20 dBm (100 mW)
#define PA_DAC_250MW           148  // 24 dBm (250 mW)
#define PA_DAC_500MW           128  // 27 dBm (500 mW)
#define PA_DAC_1000MW           90  // 30 dBm (1000 mW / 1W)

// --- Built-in SSD1306 OLED (128x64 I2C) ---
#define PIN_OLED_SDA          14
#define PIN_OLED_SCL          12
#define OLED_I2C_ADDR       0x3C
#define OLED_REVERSED       true

// --- Status LED & 5-Way Analog Nav Switch (ADC1_CH3) ---
#define PIN_LED_RED           15
#define LED_RED_INVERT      true
#define PIN_JOYSTICK_ADC      39
#define JOY_ADC_UP          3227
#define JOY_ADC_DOWN           0
#define JOY_ADC_LEFT        1961
#define JOY_ADC_RIGHT       2668
#define JOY_ADC_ENTER       1290
#define JOY_ADC_IDLE        4095
