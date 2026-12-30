#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "BanditArbiter.h"
#include "BanditJoystick.h"
#include "BanditPowerController.h"
#include "BanditUiModel.h"
#include "MockBanditHardware.h"
#include "SafetyAssertionEngine.h"
#include "VirtualOledFramebuffer.h"
#include "variant.h"

// Minimal zero-dependency test harness capturing text draws for UI assertions too.
class RecordingCanvas : public IBanditCanvas {
public:
  VirtualOledFramebuffer fb;
  std::string text;

  void clear() override {
    fb.clear();
    text.clear();
  }
  void setCursor(int x, int y) override { fb.setCursor(x, y); }
  void setTextSize(int sz) override { fb.setTextSize(sz); }
  void setColor(bool white) override { fb.setColor(white); }
  void print(const char* str) override {
    if (str) {
      text += str;
      text += '\n';
      fb.print(str);
    }
  }
  void drawRect(int x, int y, int w, int h) override { fb.drawRect(x, y, w, h); }
  void fillRect(int x, int y, int w, int h) override { fb.fillRect(x, y, w, h); }
  void drawTextCentered(int midX, int y, const char* str) override {
    if (str) {
      text += str;
      text += '\n';
      fb.drawTextCentered(midX, y, str);
    }
  }
  int width() const override { return fb.width(); }
  int height() const override { return fb.height(); }

  bool contains(const char* needle) const {
    return text.find(needle) != std::string::npos;
  }
};

static int g_passed = 0;
static int g_failed = 0;
static bool g_currentFailed = false;

#define EXPECT_TRUE(cond) do { \
  if (!(cond)) { \
    fprintf(stderr, "  FAIL [%s:%d]: EXPECT_TRUE(%s)\n", __FILE__, __LINE__, #cond); \
    g_currentFailed = true; \
  } \
} while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b) do { \
  auto _va = (a); auto _vb = (b); \
  if (!(_va == _vb)) { \
    fprintf(stderr, "  FAIL [%s:%d]: EXPECT_EQ(%s, %s) got %lld vs %lld\n", \
            __FILE__, __LINE__, #a, #b, (long long)_va, (long long)_vb); \
    g_currentFailed = true; \
  } \
} while (0)

#define EXPECT_STREQ(a, b) do { \
  const char* _sa = (a); const char* _sb = (b); \
  if (!_sa || !_sb || strcmp(_sa, _sb) != 0) { \
    fprintf(stderr, "  FAIL [%s:%d]: EXPECT_STREQ(%s, %s) got '%s' vs '%s'\n", \
            __FILE__, __LINE__, #a, #b, _sa ? _sa : "(null)", _sb ? _sb : "(null)"); \
    g_currentFailed = true; \
  } \
} while (0)

static void runTest(const char* name, void (*fn)()) {
  g_currentFailed = false;
  fn();
  if (g_currentFailed) {
    g_failed++;
    printf("[FAIL] %s\n", name);
  } else {
    g_passed++;
    printf("[PASS] %s\n", name);
  }
}

struct TestRig {
  SafetyAssertionEngine safety;
  MockBanditHardware hw;
  BanditPowerController power;
  BanditRfDisplayArbiter arbiter;
  BanditJoystick joystick;
  BanditUiModel ui;

  explicit TestRig(bool abortOnViolation = true)
      : safety(abortOnViolation),
        hw(safety),
        power(hw),
        arbiter(hw, power),
        joystick(),
        ui(hw, power, arbiter) {
    power.begin();
  }
};

// ---------------- Arbiter Tests ----------------

static void testArbiterBootSafeIdle() {
  TestRig rig;
  rig.arbiter.begin(false);
  EXPECT_FALSE(rig.hw.getTxEnPin());
  EXPECT_EQ(rig.hw.getDacReadback(), PA_DAC_100MW);
  EXPECT_FALSE(rig.hw.isI2cLocked());
  EXPECT_FALSE(rig.arbiter.isRfArmed());
  EXPECT_FALSE(rig.arbiter.canTransmit());
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testArbiterCompanionRfSafeInhibit() {
  TestRig rig;
  rig.arbiter.begin(false);
  EXPECT_FALSE(rig.arbiter.beginTransmit());
  EXPECT_FALSE(rig.hw.getTxEnPin());
  EXPECT_EQ(rig.arbiter.getTxInhibitCount(), 1u);
  rig.arbiter.setRfArmed(true);
  EXPECT_TRUE(rig.arbiter.canTransmit());
  EXPECT_TRUE(rig.arbiter.beginTransmit());
  EXPECT_TRUE(rig.hw.getTxEnPin());
  rig.arbiter.endTransmit();
  EXPECT_FALSE(rig.hw.getTxEnPin());
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testArbiterTxSequenceAndSettlingTimes() {
  TestRig rig;
  rig.arbiter.begin(true);
  rig.hw.setI2cBusy(true);
  rig.hw.resetEventCounters();

  EXPECT_TRUE(rig.arbiter.beginTransmit());
  EXPECT_EQ(rig.hw.getI2cLockCount(), 1u);
  EXPECT_TRUE(rig.hw.isI2cLocked());
  EXPECT_TRUE(rig.hw.getTxEnPin());
  EXPECT_TRUE(rig.hw.getLedLogical());
  EXPECT_FALSE(rig.hw.getLedPinPhysical());  // GPIO 15 active LOW
  EXPECT_TRUE(rig.hw.getLastDacWriteUs() <= rig.hw.getLastTxEnHighUs());
  EXPECT_TRUE(rig.hw.getTotalDelayUs() >= SKY66122_PRE_TX_SETTLE_US);
  EXPECT_EQ(rig.arbiter.getTxCount(), 1u);

  uint32_t delayBeforeEnd = rig.hw.getTotalDelayUs();
  rig.arbiter.endTransmit();
  EXPECT_FALSE(rig.hw.getTxEnPin());
  EXPECT_EQ(rig.hw.getDacReadback(), PA_DAC_SAFE_IDLE);
  EXPECT_TRUE(rig.hw.getLastTxEnLowUs() <= rig.hw.getLastDacWriteUs());
  EXPECT_TRUE((rig.hw.getTotalDelayUs() - delayBeforeEnd) >= SKY66122_POST_TX_SETTLE_US);
  EXPECT_FALSE(rig.hw.isI2cLocked());
  EXPECT_EQ(rig.hw.getI2cUnlockCount(), 1u);
  EXPECT_FALSE(rig.hw.getLedLogical());
  EXPECT_TRUE(rig.hw.getLedPinPhysical());  // Active LOW => HIGH = OFF
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testArbiterDefersOledDuringRxCadAndTx() {
  TestRig rig;
  rig.arbiter.begin(true);

  // Active RX preamble/packet reception => OLED must defer (0 I2C pulses)
  rig.hw.setRadioRxActive(true);
  EXPECT_FALSE(rig.arbiter.beginOledTransfer());
  EXPECT_TRUE(rig.arbiter.hasPendingOledFlush());
  EXPECT_EQ(rig.arbiter.getI2cDeferralCount(), 1u);
  EXPECT_EQ(rig.safety.getI2cClockPulseCount(), 0u);

  // Active CAD => OLED must defer
  rig.hw.setRadioRxActive(false);
  rig.hw.setRadioCadActive(true);
  EXPECT_FALSE(rig.arbiter.beginOledTransfer());
  EXPECT_EQ(rig.arbiter.getI2cDeferralCount(), 2u);
  EXPECT_EQ(rig.safety.getI2cClockPulseCount(), 0u);

  // Clear RX/CAD, enter TX => OLED must defer
  rig.hw.setRadioCadActive(false);
  EXPECT_TRUE(rig.arbiter.beginTransmit());
  EXPECT_FALSE(rig.arbiter.beginOledTransfer());
  EXPECT_EQ(rig.arbiter.getI2cDeferralCount(), 3u);
  EXPECT_EQ(rig.safety.getI2cClockPulseCount(), 0u);

  // Finish TX => idle RX window => deferred OLED transfer succeeds cleanly
  rig.arbiter.endTransmit();
  EXPECT_TRUE(rig.arbiter.beginOledTransfer());
  rig.hw.performOledI2cFlush(512);
  rig.arbiter.endOledTransfer();
  EXPECT_FALSE(rig.arbiter.hasPendingOledFlush());
  EXPECT_EQ(rig.arbiter.getI2cTransferCount(), 1u);
  EXPECT_EQ(rig.safety.getI2cClockPulseCount(), 512u);
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testArbiterTxRefusedIfRxActive() {
  TestRig rig;
  rig.arbiter.begin(true);
  rig.hw.setRadioRxActive(true);
  EXPECT_FALSE(rig.arbiter.beginTransmit());
  EXPECT_FALSE(rig.hw.getTxEnPin());
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testArbiterTxWatchdogRunawayCutoff() {
  TestRig rig;
  rig.arbiter.begin(true);
  EXPECT_TRUE(rig.arbiter.beginTransmit());
  EXPECT_TRUE(rig.hw.getTxEnPin());

  // Advance just past 5000 ms TX cutoff and tick arbiter
  rig.hw.advanceMs(BANDIT_MAX_TX_DURATION_MS + 10);
  rig.arbiter.tick();

  EXPECT_FALSE(rig.hw.getTxEnPin());
  EXPECT_EQ(rig.hw.getDacReadback(), PA_DAC_SAFE_IDLE);
  EXPECT_EQ(rig.arbiter.getTxWatchdogTrips(), 1u);
  EXPECT_TRUE(rig.arbiter.isFaultLockout());
  EXPECT_TRUE(rig.hw.getAbortTxCount() >= 1u);
  EXPECT_FALSE(rig.arbiter.canTransmit());
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);

  // Explicit fault clear restores normal safe armed state
  rig.arbiter.clearFaultLockout();
  EXPECT_FALSE(rig.arbiter.isFaultLockout());
  EXPECT_TRUE(rig.arbiter.canTransmit());
}

// ---------------- Power & Fan Controller Tests ----------------

static void testPowerAllCalibratedTiersAndClamping() {
  TestRig rig;
  rig.arbiter.begin(true);

  // Tier 0: 100 mW / 20 dBm -> RFO +2 / DAC 168
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(0)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_EQ(rig.power.getOutputMw(), 100u);
  EXPECT_EQ(rig.power.getOutputDbm(), 20);
  EXPECT_EQ(rig.power.getSx1276RfoDbm(), 2);
  EXPECT_EQ(rig.power.getActiveDacValue(), 168u);
  EXPECT_FALSE(rig.power.isFanOn());

  // Tier 1: 250 mW / 24 dBm -> RFO +6 / DAC 148, auto fan ON
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(1)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_EQ(rig.power.getOutputMw(), 250u);
  EXPECT_EQ(rig.power.getOutputDbm(), 24);
  EXPECT_EQ(rig.power.getSx1276RfoDbm(), 6);
  EXPECT_EQ(rig.power.getActiveDacValue(), 148u);
  EXPECT_TRUE(rig.power.isFanOn());

  // Unconfirmed Tier 2 (500 mW) & Tier 3 (1000 mW) MUST be rejected
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(2)), static_cast<int>(PowerSetStatus::REJECTED_NEEDS_CONFIRM));
  EXPECT_EQ(rig.power.getPowerTier(), 1u);
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(3)), static_cast<int>(PowerSetStatus::REJECTED_NEEDS_CONFIRM));
  EXPECT_EQ(rig.power.getPowerTier(), 1u);

  // Grant confirmation -> 500 mW & 1000 mW succeed with fan forced ON
  rig.power.grantHighPowerConfirm();
  rig.hw.setHighPowerConfirmedHint(true);
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(2)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_EQ(rig.power.getOutputMw(), 500u);
  EXPECT_EQ(rig.power.getSx1276RfoDbm(), 9);
  EXPECT_EQ(rig.power.getActiveDacValue(), 128u);
  EXPECT_TRUE(rig.power.isFanOn());

  // Fan OFF must be hard-blocked at 500 mW
  EXPECT_FALSE(rig.power.setFanMode(FanMode::OFF));
  EXPECT_TRUE(rig.power.isFanOn());

  // Tier 3: 1000 mW / 30 dBm -> RFO +12 / DAC 90
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(3)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_EQ(rig.power.getOutputMw(), 1000u);
  EXPECT_EQ(rig.power.getSx1276RfoDbm(), 12);
  EXPECT_EQ(rig.power.getActiveDacValue(), 90u);
  EXPECT_TRUE(rig.power.isFanOn());

  // Fan OFF hard-blocked at 1000 mW too
  EXPECT_FALSE(rig.power.setFanMode(FanMode::OFF));
  EXPECT_TRUE(rig.power.isFanOn());

  // Applying TX bias sets DAC=90 safely (fan ON + confirmed)
  rig.power.applyActiveBiasForTx();
  EXPECT_EQ(rig.hw.getDacReadback(), 90u);
  rig.power.applySafeIdleBias();
  EXPECT_EQ(rig.hw.getDacReadback(), 168u);

  // Overdrive dBm clamped safely to 30 dBm / RFO +12 / DAC 90
  EXPECT_EQ(static_cast<int>(rig.power.setPowerDbm(40)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_EQ(rig.power.getPowerTier(), 3u);
  EXPECT_EQ(rig.power.getSx1276RfoDbm(), 12);
  EXPECT_EQ(rig.power.getActiveDacValue(), 90u);

  // Invalid tier rejected
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(9)), static_cast<int>(PowerSetStatus::REJECTED_INVALID_TIER));

  // Revoking confirmation forces safe fallback to 100 mW
  rig.power.revokeHighPowerConfirm();
  rig.hw.setHighPowerConfirmedHint(false);
  EXPECT_EQ(rig.power.getPowerTier(), 0u);
  EXPECT_EQ(rig.hw.getDacReadback(), 168u);
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testPowerFanCooldownTimer() {
  TestRig rig;
  rig.arbiter.begin(true);

  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(1)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_TRUE(rig.power.isFanOn());

  // Transmit finishes, then step down to 100 mW => fan stays ON for 30 s cooldown
  rig.power.notifyTxFinished();
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(0)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_TRUE(rig.power.isFanOn());
  EXPECT_TRUE(rig.power.isCooldownActive());

  rig.hw.advanceMs(FAN_COOLDOWN_MS - 1000);
  rig.power.tick();
  EXPECT_TRUE(rig.power.isFanOn());
  EXPECT_TRUE(rig.power.getCooldownRemainingMs() > 0u);

  rig.hw.advanceMs(1500);
  rig.power.tick();
  EXPECT_FALSE(rig.power.isFanOn());
  EXPECT_FALSE(rig.power.isCooldownActive());

  // FORCE_ON stays ON even at 100 mW
  EXPECT_TRUE(rig.power.setFanMode(FanMode::FORCE_ON));
  EXPECT_TRUE(rig.power.isFanOn());
  EXPECT_EQ(static_cast<int>(rig.power.setPowerTier(0)), static_cast<int>(PowerSetStatus::OK));
  EXPECT_TRUE(rig.power.isFanOn());
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

static void testPowerDbmRejectsHighPowerWithoutConfirm() {
  TestRig rig;
  EXPECT_EQ(static_cast<int>(rig.power.setPowerDbm(27)), static_cast<int>(PowerSetStatus::REJECTED_NEEDS_CONFIRM));
  EXPECT_EQ(rig.power.getPowerTier(), 0u);
  EXPECT_EQ(static_cast<int>(rig.power.setPowerDbm(30)), static_cast<int>(PowerSetStatus::REJECTED_NEEDS_CONFIRM));
  EXPECT_EQ(rig.power.getPowerTier(), 0u);
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

// ---------------- Joystick Tests ----------------

static void testJoystickClassificationAndDeadZones() {
  TestRig rig;
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc(JOY_ADC_UP)), static_cast<int>(JoyEvent::UP));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc(JOY_ADC_DOWN)), static_cast<int>(JoyEvent::DOWN));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc(JOY_ADC_LEFT)), static_cast<int>(JoyEvent::LEFT));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc(JOY_ADC_RIGHT)), static_cast<int>(JoyEvent::RIGHT));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc(JOY_ADC_ENTER)), static_cast<int>(JoyEvent::ENTER));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc(JOY_ADC_IDLE)), static_cast<int>(JoyEvent::NONE));

  // Midpoint dead zones between adjacent resistor-ladder voltages must return NONE
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc((JOY_ADC_DOWN + JOY_ADC_ENTER) / 2)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc((JOY_ADC_ENTER + JOY_ADC_LEFT) / 2)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.classifyAdc((JOY_ADC_RIGHT + JOY_ADC_UP) / 2)), static_cast<int>(JoyEvent::NONE));
}

static void testJoystickDebounceShortAndLongEnter() {
  TestRig rig;
  // Glitch shorter than debounceMs (35 ms) produces no event
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_RIGHT, 10)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 25)), static_cast<int>(JoyEvent::NONE));

  // Stable RIGHT >= 35 ms fires once
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_RIGHT, 100)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_RIGHT, 140)), static_cast<int>(JoyEvent::RIGHT));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_RIGHT, 200)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 250)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 300)), static_cast<int>(JoyEvent::NONE));

  // Short ENTER click fires on release
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_ENTER, 400)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_ENTER, 450)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 500)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 540)), static_cast<int>(JoyEvent::ENTER));

  // Long ENTER (>= 900 ms) fires ENTER_LONG once and does NOT emit short ENTER on release
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_ENTER, 1000)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_ENTER, 1050)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_ENTER, 1950)), static_cast<int>(JoyEvent::ENTER_LONG));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 2000)), static_cast<int>(JoyEvent::NONE));
  EXPECT_EQ(static_cast<int>(rig.joystick.poll(JOY_ADC_IDLE, 2050)), static_cast<int>(JoyEvent::NONE));
}

// ---------------- 5-Page OLED UI Tests ----------------

static BanditUiSnapshot makeSampleSnapshot() {
  BanditUiSnapshot s;
  memset(&s, 0, sizeof(s));
  s.role = BanditRole::COMPANION;
  strncpy(s.callsign, "KN6TEST-NANO", sizeof(s.callsign) - 1);
  s.freqMhz = 910.525f;
  s.bwKhz = 62.5f;
  s.sf = 7;
  s.cr = 5;
  s.lastRssi = -82;
  s.lastSnr = 7.5f;
  s.noiseFloor = -114;
  s.uptimeSec = 3665;
  strncpy(s.transport, "USB+BLE+WiFi", sizeof(s.transport) - 1);
  s.clientConnected = true;
  s.blePin = 482910;
  strncpy(s.wifiIp, "192.168.1.42", sizeof(s.wifiIp) - 1);
  s.contactCount = 12;
  s.radioOk = true;
  s.oledOk = true;
  return s;
}

static void testUiFivePagesAndConfirmModal() {
  TestRig rig;
  rig.arbiter.begin(false);
  rig.ui.setRole(BanditRole::COMPANION);
  rig.ui.updateSnapshot(makeSampleSnapshot());
  rig.ui.pushMessage("Alice", "Test packet 1", 1000);
  rig.ui.pushMessage("Bob", "Relay check OK", 2000);

  RecordingCanvas c;

  // Page 1: Status
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::STATUS));
  rig.ui.render(c, JOY_ADC_IDLE);
  EXPECT_TRUE(c.contains("COMPANION"));
  EXPECT_TRUE(c.contains("KN6TEST-NANO"));
  EXPECT_TRUE(c.contains("SAFE"));
  EXPECT_TRUE(c.contains("100mW"));
  EXPECT_TRUE(c.contains("910.525"));

  // Left wrap to Page 5, Right wrap back to Page 1
  rig.ui.handleEvent(JoyEvent::LEFT);
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::DIAGNOSTICS));
  rig.ui.handleEvent(JoyEvent::RIGHT);
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::STATUS));

  // Page 2: Messages + scroll
  rig.ui.handleEvent(JoyEvent::RIGHT);
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::MESSAGES));
  EXPECT_EQ(rig.ui.getMessageCount(), 2u);
  EXPECT_EQ(rig.ui.getSelectedMessageIndex(), 1u);
  rig.ui.render(c, JOY_ADC_IDLE);
  EXPECT_TRUE(c.contains("Bob"));
  rig.ui.handleEvent(JoyEvent::UP);
  EXPECT_EQ(rig.ui.getSelectedMessageIndex(), 0u);
  rig.ui.render(c, JOY_ADC_IDLE);
  EXPECT_TRUE(c.contains("Alice"));

  // Page 3: Connectivity
  rig.ui.handleEvent(JoyEvent::RIGHT);
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::CONNECTIVITY));
  rig.ui.render(c, JOY_ADC_IDLE);
  EXPECT_TRUE(c.contains("USB+BLE+WiFi"));
  EXPECT_TRUE(c.contains("192.168.1.42"));
  EXPECT_TRUE(c.contains("12"));

  // Page 4: RF & Fan Control + mandatory confirmation modal for 500mW / 1W
  rig.ui.handleEvent(JoyEvent::RIGHT);
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::RF_FAN_CONTROL));
  rig.ui.handleEvent(JoyEvent::UP);  // Select 250 mW
  rig.ui.handleEvent(JoyEvent::ENTER);
  EXPECT_EQ(rig.power.getPowerTier(), 1u);
  EXPECT_TRUE(rig.power.isFanOn());

  // Move to 500 mW -> press ENTER -> opens confirmation modal, power stays 250 mW
  rig.ui.handleEvent(JoyEvent::UP);
  EXPECT_EQ(rig.ui.getPowerCursorTier(), 2u);
  rig.ui.handleEvent(JoyEvent::ENTER);
  EXPECT_TRUE(rig.ui.isConfirmModalActive());
  EXPECT_EQ(rig.power.getPowerTier(), 1u);
  rig.ui.render(c, JOY_ADC_IDLE);
  EXPECT_TRUE(c.contains("CONFIRM 12V XT30"));
  EXPECT_TRUE(c.contains("915MHz ANTENNA"));

  // Default modal cursor is NO => ENTER cancels safely
  EXPECT_FALSE(rig.ui.isConfirmCursorYes());
  rig.ui.handleEvent(JoyEvent::ENTER);
  EXPECT_FALSE(rig.ui.isConfirmModalActive());
  EXPECT_EQ(rig.power.getPowerTier(), 1u);

  // Move to 1 W -> open modal -> switch to YES -> ENTER unlocks & forces fan ON
  rig.ui.handleEvent(JoyEvent::UP);
  EXPECT_EQ(rig.ui.getPowerCursorTier(), 3u);
  rig.ui.handleEvent(JoyEvent::ENTER);
  EXPECT_TRUE(rig.ui.isConfirmModalActive());
  rig.ui.handleEvent(JoyEvent::LEFT);  // Toggle to YES
  EXPECT_TRUE(rig.ui.isConfirmCursorYes());
  rig.ui.handleEvent(JoyEvent::ENTER);
  rig.hw.setHighPowerConfirmedHint(rig.power.isHighPowerConfirmed());
  EXPECT_FALSE(rig.ui.isConfirmModalActive());
  EXPECT_EQ(rig.power.getPowerTier(), 3u);
  EXPECT_TRUE(rig.power.isFanOn());

  // Page 5: Diagnostics & Self-Test
  rig.ui.handleEvent(JoyEvent::RIGHT);
  EXPECT_EQ(static_cast<int>(rig.ui.getPage()), static_cast<int>(BanditPage::DIAGNOSTICS));
  rig.ui.handleEvent(JoyEvent::ENTER);
  EXPECT_TRUE(rig.ui.isSelfTestExecuted());
  EXPECT_TRUE(rig.ui.isSelfTestPassed());
  rig.ui.render(c, 3227);
  EXPECT_TRUE(c.contains("0x12"));
  EXPECT_TRUE(c.contains("3227"));
  EXPECT_EQ(rig.safety.getViolationCount(), 0u);
}

// ---------------- Negative Fault-Injection Tests ----------------
// Prove SafetyAssertionEngine catches every single forbidden hardware state.

static void testAssertionEngineCatchesAllFaults() {
  {
    TestRig rig(false);  // record-only
    rig.hw.setRadioRxActive(true);
    rig.hw.setTxEn(true);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::SHOOT_THROUGH_PA_LNA));
  }
  {
    TestRig rig(false);
    rig.hw.setRadioRxActive(true);
    rig.hw.performOledI2cFlush(64);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::I2C_DURING_RF_ACTIVITY));
  }
  {
    TestRig rig(false);
    rig.hw.setTxEn(true);
    rig.hw.performOledI2cFlush(64);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::I2C_DURING_RF_ACTIVITY));
  }
  {
    TestRig rig(false);
    rig.hw.injectRadioPaBoost(17);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::PA_INPUT_OVERDRIVE));
  }
  {
    TestRig rig(false);
    rig.hw.setDacPower(PA_DAC_500MW);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::HIGH_POWER_WITHOUT_FAN));
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::HIGH_POWER_UNCONFIRMED));
  }
  {
    TestRig rig(false);
    rig.hw.setTxEn(true);
    rig.hw.advanceMs(BANDIT_MAX_TX_DURATION_MS + 100);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::TX_WATCHDOG_RUNAWAY));
  }
  {
    TestRig rig(false);
    rig.hw.injectOledTouchPin(P_LORA_DIO_1);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::DIO_PIN_CLASH));
  }
  {
    TestRig rig(false);
    rig.hw.injectRawGpio12Low();
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::GPIO12_RAW_DRIVE_VIOLATION));
  }
  {
    TestRig rig(false);
    rig.hw.injectDiscreteRxEn(true);
    rig.hw.setTxEn(true);
    EXPECT_TRUE(rig.safety.hasViolation(ViolationCode::SHOOT_THROUGH_PA_LNA));
  }
}

int main() {
  printf("=== RadioMaster Bandit Nano (NANO_B_V1.4) Safety & Unit Test Suite ===\n");
  runTest("ArbiterBootSafeIdle", testArbiterBootSafeIdle);
  runTest("ArbiterCompanionRfSafeInhibit", testArbiterCompanionRfSafeInhibit);
  runTest("ArbiterTxSequenceAndSettlingTimes", testArbiterTxSequenceAndSettlingTimes);
  runTest("ArbiterDefersOledDuringRxCadAndTx", testArbiterDefersOledDuringRxCadAndTx);
  runTest("ArbiterTxRefusedIfRxActive", testArbiterTxRefusedIfRxActive);
  runTest("ArbiterTxWatchdogRunawayCutoff", testArbiterTxWatchdogRunawayCutoff);
  runTest("PowerAllCalibratedTiersAndClamping", testPowerAllCalibratedTiersAndClamping);
  runTest("PowerFanCooldownTimer", testPowerFanCooldownTimer);
  runTest("PowerDbmRejectsHighPowerWithoutConfirm", testPowerDbmRejectsHighPowerWithoutConfirm);
  runTest("JoystickClassificationAndDeadZones", testJoystickClassificationAndDeadZones);
  runTest("JoystickDebounceShortAndLongEnter", testJoystickDebounceShortAndLongEnter);
  runTest("UiFivePagesAndConfirmModal", testUiFivePagesAndConfirmModal);
  runTest("AssertionEngineCatchesAllFaults", testAssertionEngineCatchesAllFaults);
  printf("=== Summary: %d passed, %d failed ===\n", g_passed, g_failed);
  return g_failed == 0 ? 0 : 1;
}
