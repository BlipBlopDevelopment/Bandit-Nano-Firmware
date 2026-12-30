#pragma once

#include <stdint.h>

// ============================================================================
// RadioMaster Bandit Nano (NANO_B_V1.4) — Verified Hardware Map
// ============================================================================
// Cross-verified against:
//   - ExpressLRS/targets (master @ 04f001a):
//       TX/Radiomaster Bandit Micro.json
//       targets.json (radiomaster.tx_900.bandit-nano)
//       commit 55fa882 ("power_rxen does not exist and conflicts with screen_sck")
//   - Skyworks SKY66122-11 Datasheet (204782G, March 2024):
//       Mode logic (CSD, CTX, CPS): RX LNA = (1,0,1), TX PA = (1,1,1), Sleep = (0,x,x)
//       Absolute max TX input power Pin_tx_max = +16 dBm; tON = 3 us typ, tOFF = 3 us typ
//   - meshcore-dev/MeshCore (main @ 0ec9083, v1.19.0) & PR #1676
//   - meshtastic/firmware (variants/esp32/radiomaster_900_bandit_nano/variant.h)
// ============================================================================

#define BANDIT_NANO_VARIANT_ID   "NANO_B_V1.4"
#define BANDIT_NANO_FW_VERSION   "1.0.0"

// --- Semtech SX1276 LoRa Transceiver (SPI, 915 MHz US ISM Band 902-928 MHz) ---
#define P_LORA_SCLK              18
#define P_LORA_MISO              19
#define P_LORA_MOSI              23
#define P_LORA_NSS               4
#define P_LORA_RESET             5
#define P_LORA_DIO_0             22
#define P_LORA_DIO_1             21
#define SX1276_USE_RFO_HF        1
#define SX1276_EXPECTED_VERSION  0x12
#define SX1276_MIN_RFO_DBM       (-4)
#define SX1276_MAX_RFO_DBM       12   // +12 dBm max into SKY66122 (Pin_tx_max = +16 dBm abs max)
#define SX127X_CURRENT_LIMIT     120

// --- SKY66122 Front-End Module (PA / LNA) ---
// OPTION A (Verified Hardware & Datasheet):
//   SKY66122 has NO separate RXEN pin; CSD=1, CPS=1 on PCB, and CTX (GPIO 33)
//   alone selects RX LNA (LOW) vs TX PA (HIGH).
//   GPIO 12 is strictly owned by TwoWire I2C SCL (idles HIGH via external pull-up)
//   and is NEVER driven LOW as a raw GPIO during TX (see ExpressLRS/targets commit 55fa882).
//
// ESP32 GPIO 12 (MTDI) Strapping Safety:
//   GPIO 12 selects internal VDD_SDIO flash voltage at reset (LOW = 3.3V, HIGH = 1.8V).
//   RadioMaster units boot 3.3V flash via hardware pull-down/eFuse VDD_SDIO=3.3V
//   configuration. Firmware MUST NEVER drive GPIO 12 during boot/reset and MUST NEVER
//   automatically burn ESP32 eFuses.
#define PA_TXEN_PIN              33   // SKY66122 CTX (active HIGH = TX PA, LOW = RX LNA)
#define PA_GPIO12_SHARED_SCL_PIN 12   // I2C SCL ONLY (Option A); idle HIGH via pull-up
#define PA_APC_DAC_PIN           26   // ESP32 DAC2 -> SKY66122 supply bias (inverse curve)

// Deterministic RF switching guards (SKY66122 tON/tOFF = 3 us typ; large safety margin)
#define SKY66122_PRE_TX_SETTLE_US   50U
#define SKY66122_POST_TX_SETTLE_US  20U
// Hard max continuous TX duration cutoff preventing PA thermal runaway on firmware hang
#define BANDIT_MAX_TX_DURATION_MS   5000U
// Hardware Task Watchdog Timer timeout (seconds)
#define BANDIT_TWDT_TIMEOUT_SEC     8U

// --- Calibrated Inverse DAC & SX1276 RFO_HF Table ---
// Lower DAC value => higher PA rail voltage => higher RF output power.
#define PA_DAC_100MW             168  // 20 dBm (~2.11 V) — safe default active tier
#define PA_DAC_250MW             148  // 24 dBm (~1.87 V) — auto fan ON
#define PA_DAC_500MW             128  // 27 dBm (~1.63 V) — fan forced ON + user confirm
#define PA_DAC_1000MW            90   // 30 dBm (~1.16 V) — fan forced ON + 12V XT30 confirm
#define PA_DAC_SAFE_IDLE         PA_DAC_100MW

#define SX1276_DRIVE_100MW       2    // +2 dBm RFO_HF
#define SX1276_DRIVE_250MW       6    // +6 dBm RFO_HF
#define SX1276_DRIVE_500MW       9    // +9 dBm RFO_HF
#define SX1276_DRIVE_1000MW      12   // +12 dBm RFO_HF

#define BANDIT_POWER_TIER_COUNT  4
#define BANDIT_SAFE_DEFAULT_TIER 0    // 100 mW (20 dBm)
#define BANDIT_MIN_OUTPUT_DBM    20
#define BANDIT_MAX_OUTPUT_DBM    30

// --- Cooling Fan & Status LED ---
// ESP32 GPIO 2 Strapping Safety:
//   GPIO 2 must stay LOW or floating at reset for UART download boot mode.
//   NEVER enable INPUT_PULLUP on GPIO 2. Boot default is OUTPUT LOW (fan OFF).
#define FAN_ENABLE_PIN               2    // Active HIGH
#define FAN_AUTO_THRESHOLD_TIER      1    // Auto fan ON at >= 250 mW (tier 1)
#define FAN_MANDATORY_THRESHOLD_TIER 2    // Mandatory fan ON + interlock at >= 500 mW (tier 2+)
#define FAN_COOLDOWN_MS              30000U  // 30 s post-TX / post-stepdown cooldown

// ESP32 GPIO 15 (MTDO) controls ROM boot log verbosity (external pull-up on LED anode/circuit).
#define PIN_LED_RED              15   // Active LOW (inverted: LOW = ON, HIGH = OFF)
#define LED_RED_INVERT           1

// --- Secondary ESP8285 Backpack (Bypassed / Held in Reset) ---
#define BACKPACK_EN_PIN          25   // Driven LOW at boot to keep ESP8285 off
#define BACKPACK_BOOT_PIN        32   // Left as INPUT

// --- OLED Display (SSD1306 128x64 I2C @ 0x3C, 180-deg Flipped) ---
// CRITICAL: PIN_BOARD_SDA / PIN_BOARD_SCL MUST be defined so MeshCore ESP32Board::begin()
// initializes Wire on GPIO 14/12 instead of defaulting to GPIO 21/22 (SX1276 DIO1/DIO0).
#ifndef PIN_BOARD_SDA
#define PIN_BOARD_SDA            14
#endif
#ifndef PIN_BOARD_SCL
#define PIN_BOARD_SCL            12
#endif
// CRITICAL: Override MeshCore SSD1306Display.h default PIN_OLED_RESET=21 (clashes with DIO1).
#ifndef PIN_OLED_RESET
#define PIN_OLED_RESET           (-1)
#endif
#ifndef DISPLAY_ADDRESS
#define DISPLAY_ADDRESS          0x3C
#endif
#ifndef DISPLAY_ROTATION
#define DISPLAY_ROTATION         2    // 180-degree rotation (screen_reversed = true)
#endif
#define OLED_I2C_FREQ_HZ         400000U
#define OLED_WIDTH               128
#define OLED_HEIGHT              64

// --- 5-Way Analog Joystick (GPIO 39 / ADC1_CH3, input-only, Wi-Fi safe) ---
// Verified nominal 12-bit ADC values from ExpressLRS/targets Bandit Micro.json:
// Order: UP, DOWN, LEFT, RIGHT, ENTER, IDLE
#define PIN_JOYSTICK_ADC         39
#define JOY_ADC_UP               3227
#define JOY_ADC_DOWN             0
#define JOY_ADC_LEFT             1961
#define JOY_ADC_RIGHT            2668
#define JOY_ADC_ENTER            1290
#define JOY_ADC_IDLE             4095
#define JOY_DEBOUNCE_MS          35U
#define JOY_LONG_PRESS_MS        900U

// --- Default Radio Parameters (MeshCore US/CA Narrowband in 902-928 MHz) ---
#ifndef LORA_FREQ
#define LORA_FREQ                910.525f
#endif
#ifndef LORA_BW
#define LORA_BW                  62.5f
#endif
#ifndef LORA_SF
#define LORA_SF                  7
#endif
#ifndef LORA_CR
#define LORA_CR                  5
#endif
#ifndef LORA_TX_POWER
#define LORA_TX_POWER            20
#endif
#ifndef MAX_LORA_TX_POWER
#define MAX_LORA_TX_POWER        30
#endif

// Prevent MeshCore core from claiming floating digital button or single-axis analog button.
#undef PIN_USER_BTN
#undef PIN_USER_BTN_ANA
