#include "BanditNanoBoard.h"

#include <cstdio>
#include <cstring>
#include <driver/rtc_io.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_wifi.h>

#include "target.h"

extern BanditSX1276 radio;

Esp32BanditHal::Esp32BanditHal()
    : _owner(nullptr),
      _i2cMutex(nullptr),
      _i2cMutexBuf(),
      _lastDac(PA_DAC_SAFE_IDLE),
      _fanOn(false),
      _radioReady(false),
      _wdtInitialized(false) {}

void Esp32BanditHal::initMutex() {
  if (_i2cMutex == nullptr) {
    _i2cMutex = xSemaphoreCreateMutexStatic(&_i2cMutexBuf);
  }
}

void Esp32BanditHal::setTxEn(bool high) {
  digitalWrite(PA_TXEN_PIN, high ? HIGH : LOW);
}

void Esp32BanditHal::setDacPower(uint8_t dacValue) {
  if (dacValue < PA_DAC_1000MW) {
    dacValue = PA_DAC_1000MW;
  }
  _lastDac = dacValue;
  dacWrite(PA_APC_DAC_PIN, dacValue);
}

void Esp32BanditHal::setFan(bool on) {
  _fanOn = on;
  digitalWrite(FAN_ENABLE_PIN, on ? HIGH : LOW);
}

void Esp32BanditHal::setLed(bool on) {
  digitalWrite(PIN_LED_RED, LED_RED_INVERT ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
}

bool Esp32BanditHal::lockI2c(uint32_t timeoutUs) {
  if (_i2cMutex == nullptr) return false;
  TickType_t ticks = (timeoutUs == 0) ? 0 : pdMS_TO_TICKS((timeoutUs + 999U) / 1000U);
  return xSemaphoreTake(_i2cMutex, ticks) == pdTRUE;
}

void Esp32BanditHal::unlockI2c() {
  if (_i2cMutex != nullptr) {
    xSemaphoreGive(_i2cMutex);
  }
}

bool Esp32BanditHal::isRadioRxOrCadActive() const {
  if (!_radioReady) return false;
  return radio.isReceiving();
}

void Esp32BanditHal::abortRadioTx() {
  if (!_radioReady) return;
  radio.forceStandby();
}

int16_t Esp32BanditHal::setRadioRfoPowerDbm(int8_t rfoDbm) {
  if (!_radioReady) return 0;  // Deferred until markRadioReady() post-radio_init()
  return radio.applyRawRfoPower(rfoDbm);
}

uint8_t Esp32BanditHal::readRadioVersionRegister() const {
  if (!_radioReady) return 0;
  return radio.readVersionRegister();
}

int Esp32BanditHal::readJoystickAdcRaw() const {
  int sum = 0;
  for (int i = 0; i < 4; ++i) {
    sum += analogRead(PIN_JOYSTICK_ADC);
  }
  return sum / 4;
}

uint32_t Esp32BanditHal::millisNow() const {
  return millis();
}

uint64_t Esp32BanditHal::microsNow() const {
  return static_cast<uint64_t>(esp_timer_get_time());
}

void Esp32BanditHal::delayUs(uint32_t us) {
  delayMicroseconds(us);
}

void Esp32BanditHal::feedWatchdog() {
  if (_wdtInitialized) {
    esp_task_wdt_reset();
  }
}

uint32_t Esp32BanditHal::getFreeHeapBytes() const {
  return ESP.getFreeHeap();
}

const char* Esp32BanditHal::getResetReasonStr() const {
  if (_owner != nullptr) {
    return _owner->getResetReasonString(esp_reset_reason());
  }
  return "Unknown";
}

BanditNanoBoard::BanditNanoBoard()
    : _hal(),
      _power(_hal),
      _arbiter(_hal, _power),
      _joystick(),
      _txCutoffTimer(nullptr),
      _txCutoffFired(false) {
  _hal.setBoardOwner(this);
}

void BanditNanoBoard::onTxCutoffTimer(void* arg) {
  BanditNanoBoard* self = static_cast<BanditNanoBoard*>(arg);
  if (self == nullptr) return;
  // Immediate hardware fail-safe even if main loop is hung: drop TXEN & bias to safe idle
  digitalWrite(PA_TXEN_PIN, LOW);
  dacWrite(PA_APC_DAC_PIN, PA_DAC_SAFE_IDLE);
  self->_txCutoffFired = true;
}

void BanditNanoBoard::armTxCutoffTimer() {
  if (_txCutoffTimer != nullptr) {
    esp_timer_stop(_txCutoffTimer);
    esp_timer_start_once(_txCutoffTimer,
                         static_cast<uint64_t>(BANDIT_MAX_TX_DURATION_MS) * 1000ULL);
  }
}

void BanditNanoBoard::disarmTxCutoffTimer() {
  if (_txCutoffTimer != nullptr) {
    esp_timer_stop(_txCutoffTimer);
  }
}

bool BanditNanoBoard::routePowerFromRadio(int8_t dbm, void* ctx) {
  BanditNanoBoard* self = static_cast<BanditNanoBoard*>(ctx);
  if (self == nullptr) return false;
  return self->_power.setPowerDbm(dbm) == PowerSetStatus::OK;
}

void BanditNanoBoard::begin() {
  _hal.initMutex();

  // 1. Safe boot states BEFORE Wire.begin() so no peripheral glitches during init.
  // Disable ESP8285 backpack cleanly (held in reset).
  pinMode(BACKPACK_EN_PIN, OUTPUT);
  digitalWrite(BACKPACK_EN_PIN, LOW);
  pinMode(BACKPACK_BOOT_PIN, INPUT);

  // Inverted red status LED OFF (GPIO 15 active LOW).
  pinMode(PIN_LED_RED, OUTPUT);
  digitalWrite(PIN_LED_RED, LED_RED_INVERT ? HIGH : LOW);

  // Cooling fan GPIO 2: release RTC hold, OUTPUT LOW (never enable INPUT_PULLUP).
  rtc_gpio_hold_dis(static_cast<gpio_num_t>(FAN_ENABLE_PIN));
  pinMode(FAN_ENABLE_PIN, OUTPUT);
  digitalWrite(FAN_ENABLE_PIN, LOW);

  // SKY66122 TXEN LOW + safe idle DAC bias (168 = 100 mW).
  pinMode(PA_TXEN_PIN, OUTPUT);
  digitalWrite(PA_TXEN_PIN, LOW);
  dacWrite(PA_APC_DAC_PIN, PA_DAC_SAFE_IDLE);

  // 2. Call ESP32Board::begin() — PIN_BOARD_SDA=14 & PIN_BOARD_SCL=12 ensure Wire uses
  //    correct I2C pins instead of clashing with SX1276 DIO1/DIO0 (GPIO 21/22).
  ESP32Board::begin();
  Wire.setClock(OLED_I2C_FREQ_HZ);

  // 3. Configure 5-way analog joystick (GPIO 39 / ADC1_CH3, safe with Wi-Fi active).
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_JOYSTICK_ADC, ADC_11db);

  // 4. Create one-shot hardware timer for TX runaway thermal protection (active from boot).
  esp_timer_create_args_t timerArgs;
  memset(&timerArgs, 0, sizeof(timerArgs));
  timerArgs.callback = &BanditNanoBoard::onTxCutoffTimer;
  timerArgs.arg = this;
  timerArgs.dispatch_method = ESP_TIMER_TASK;
  timerArgs.name = "bandit_tx_wdt";
  esp_timer_create(&timerArgs, &_txCutoffTimer);

  // 5. Initialize power controller and arbiter (Companion boots RF_SAFE; infra boots ARMED @ 100 mW).
  //    Note: _hal.isRadioReady() stays false until radio_init() succeeds and calls markRadioReady().
  _power.begin();
#ifdef BANDIT_ROLE_COMPANION
  _arbiter.begin(false);
#else
  _arbiter.begin(true);
#endif
  radio.attachPowerRouter(&BanditNanoBoard::routePowerFromRadio, this);
  radio_driver.attachArbiter(&_arbiter);
  display.attachArbiter(&_arbiter);

  // 6. Enable Wi-Fi modem sleep when both BLE and Wi-Fi are compiled in.
#if defined(BLE_PIN_CODE) && defined(ENABLE_WIFI_INTERFACE)
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
#endif
}

void BanditNanoBoard::markRadioReady() {
  _hal.setRadioReady(true);
  _power.setPowerTier(BANDIT_SAFE_DEFAULT_TIER);
}

void BanditNanoBoard::onBootComplete() {
  // Initialize ESP32 Task Watchdog Timer AFTER SPIFFS.begin(true) finishes so first-boot
  // 1.875 MB flash formatting cannot trigger an 8-second panic reboot loop.
  esp_task_wdt_init(BANDIT_TWDT_TIMEOUT_SEC, true);
  esp_task_wdt_add(nullptr);
  _hal.setWatchdogInitialized(true);
}

void BanditNanoBoard::onBeforeTransmit() {
  if (_arbiter.beginTransmit()) {
    armTxCutoffTimer();
  }
}

void BanditNanoBoard::onAfterTransmit() {
  disarmTxCutoffTimer();
  _arbiter.endTransmit();
}

void BanditNanoBoard::loop() {
  if (_txCutoffFired) {
    _txCutoffFired = false;
    _arbiter.forceSafeStateFromFault(true);
  }
  _power.tick();
  _arbiter.tick();
  display.flushPending();
}

void BanditNanoBoard::powerOff() {
  disarmTxCutoffTimer();
  _arbiter.forceSafeStateFromFault(false);
  _hal.setFan(false);
  ESP32Board::powerOff();
}

bool BanditNanoBoard::handleCommand(const char* command, uint32_t sender_timestamp, char* reply) {
  (void)sender_timestamp;
  if (command == nullptr || reply == nullptr) return false;

  if (strcmp(command, "bandit status") == 0) {
    snprintf(reply, 159,
             "NANO_B_V1.4 %umW DAC=%u RFO=+%d FAN=%s(%s) RF=%s DEF=%lu WDT=%lu",
             static_cast<unsigned>(_power.getOutputMw()),
             static_cast<unsigned>(_hal.getDacReadback()),
             static_cast<int>(_power.getSx1276RfoDbm()),
             _power.isFanOn() ? "ON" : "OFF",
             BanditPowerController::fanModeName(_power.getFanMode()),
             _arbiter.isFaultLockout() ? "FAULT" : (_arbiter.isRfArmed() ? "ARMED" : "SAFE"),
             static_cast<unsigned long>(_arbiter.getI2cDeferralCount()),
             static_cast<unsigned long>(_arbiter.getTxWatchdogTrips()));
    return true;
  }
  if (strcmp(command, "bandit arm") == 0) {
    _arbiter.clearFaultLockout();
    _arbiter.setRfArmed(true);
    strcpy(reply, "RF ARMED");
    return true;
  }
  if (strcmp(command, "bandit disarm") == 0) {
    _arbiter.setRfArmed(false);
    strcpy(reply, "RF SAFE (TX INHIBITED)");
    return true;
  }
  if (strcmp(command, "bandit fan auto") == 0) {
    _power.setFanMode(FanMode::AUTO);
    strcpy(reply, "FAN MODE: AUTO");
    return true;
  }
  if (strcmp(command, "bandit fan on") == 0) {
    _power.setFanMode(FanMode::FORCE_ON);
    strcpy(reply, "FAN MODE: FORCE ON");
    return true;
  }
  if (strcmp(command, "bandit fan off") == 0) {
    if (_power.setFanMode(FanMode::OFF)) {
      strcpy(reply, "FAN MODE: OFF");
    } else {
      strcpy(reply, "BLOCKED: FAN REQUIRED >= 500mW");
    }
    return true;
  }
  if (strcmp(command, "bandit selftest") == 0) {
    uint8_t ver = _hal.readRadioVersionRegister();
    uint8_t dac = _hal.getDacReadback();
    int adc = _hal.readJoystickAdcRaw();
    bool ok = (ver == SX1276_EXPECTED_VERSION && dac >= PA_DAC_1000MW && adc >= 0 && adc <= 4095);
    snprintf(reply, 159, "SELFTEST %s SX=0x%02X DAC=%u ADC=%d HEAP=%lu",
             ok ? "PASS" : "FAIL",
             static_cast<unsigned>(ver),
             static_cast<unsigned>(dac),
             adc,
             static_cast<unsigned long>(_hal.getFreeHeapBytes()));
    return true;
  }
  return false;
}
