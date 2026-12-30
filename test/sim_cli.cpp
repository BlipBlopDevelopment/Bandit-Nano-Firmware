#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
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

static void tapDirection(MockBanditHardware& hw, BanditJoystick& joy, BanditUiModel& ui,
                         int targetAdc, uint32_t holdMs) {
  hw.setJoystickAdcRaw(targetAdc);
  hw.advanceMs(5);
  (void)joy.poll(targetAdc, hw.millisNow());
  hw.advanceMs(holdMs);
  JoyEvent ev = joy.poll(targetAdc, hw.millisNow());
  if (ev != JoyEvent::NONE) {
    ui.handleEvent(ev);
  }
  hw.setJoystickAdcRaw(JOY_ADC_IDLE);
  hw.advanceMs(5);
  (void)joy.poll(JOY_ADC_IDLE, hw.millisNow());
  hw.advanceMs(JOY_DEBOUNCE_MS + 10);
  ev = joy.poll(JOY_ADC_IDLE, hw.millisNow());
  if (ev != JoyEvent::NONE) {
    ui.handleEvent(ev);
  }
}

static void renderFrameSafe(MockBanditHardware& hw, BanditRfDisplayArbiter& arbiter,
                            BanditUiModel& ui, VirtualOledFramebuffer& oled) {
  if (arbiter.beginOledTransfer()) {
    ui.render(oled, hw.readJoystickAdcRaw());
    hw.performOledI2cFlush(1024);
    arbiter.endOledTransfer();
  } else {
    printf("[ARB] OLED flush deferred (total deferrals=%u)\n",
           static_cast<unsigned>(arbiter.getI2cDeferralCount()));
  }
}

static void applyCommand(const std::string& cmd, MockBanditHardware& hw,
                         BanditPowerController& power, BanditRfDisplayArbiter& arbiter,
                         BanditJoystick& joy, BanditUiModel& ui,
                         VirtualOledFramebuffer& oled, SafetyAssertionEngine& safety) {
  auto syncConfirmHint = [&]() {
    safety.onHighPowerConfirmChanged(hw.microsNow(), power.isHighPowerConfirmed());
  };

  if (cmd == "w" || cmd == "up") {
    tapDirection(hw, joy, ui, JOY_ADC_UP, JOY_DEBOUNCE_MS + 10);
    syncConfirmHint();
  } else if (cmd == "s" || cmd == "down") {
    tapDirection(hw, joy, ui, JOY_ADC_DOWN, JOY_DEBOUNCE_MS + 10);
    syncConfirmHint();
  } else if (cmd == "a" || cmd == "left") {
    tapDirection(hw, joy, ui, JOY_ADC_LEFT, JOY_DEBOUNCE_MS + 10);
    syncConfirmHint();
  } else if (cmd == "d" || cmd == "right") {
    tapDirection(hw, joy, ui, JOY_ADC_RIGHT, JOY_DEBOUNCE_MS + 10);
    syncConfirmHint();
  } else if (cmd == "e" || cmd == "enter") {
    tapDirection(hw, joy, ui, JOY_ADC_ENTER, JOY_DEBOUNCE_MS + 20);
    syncConfirmHint();
  } else if (cmd == "l" || cmd == "long") {
    hw.setJoystickAdcRaw(JOY_ADC_ENTER);
    hw.advanceMs(5);
    joy.poll(JOY_ADC_ENTER, hw.millisNow());
    hw.advanceMs(JOY_DEBOUNCE_MS + 10);
    joy.poll(JOY_ADC_ENTER, hw.millisNow());
    hw.advanceMs(JOY_LONG_PRESS_MS + 20);
    ui.handleEvent(joy.poll(JOY_ADC_ENTER, hw.millisNow()));
    hw.setJoystickAdcRaw(JOY_ADC_IDLE);
    hw.advanceMs(5);
    joy.poll(JOY_ADC_IDLE, hw.millisNow());
    hw.advanceMs(JOY_DEBOUNCE_MS + 10);
    joy.poll(JOY_ADC_IDLE, hw.millisNow());
    syncConfirmHint();
  } else if (cmd == "rx") {
    hw.setRadioCadActive(false);
    hw.setRadioRxActive(true);
    printf("[RF] RX active\n");
  } else if (cmd == "cad") {
    hw.setRadioRxActive(false);
    hw.setRadioCadActive(true);
    printf("[RF] CAD active\n");
  } else if (cmd == "idle") {
    hw.setRadioRxActive(false);
    hw.setRadioCadActive(false);
    printf("[RF] Idle RX window\n");
  } else if (cmd == "tx") {
    if (arbiter.beginTransmit()) {
      hw.advanceMs(120);
      arbiter.endTransmit();
      printf("[RF] TX burst complete (txCount=%u)\n",
             static_cast<unsigned>(arbiter.getTxCount()));
    } else {
      printf("[RF] TX inhibited (armed=%d, fault=%d)\n",
             arbiter.isRfArmed() ? 1 : 0, arbiter.isFaultLockout() ? 1 : 0);
    }
  } else if (cmd.rfind("adc ", 0) == 0) {
    int val = atoi(cmd.c_str() + 4);
    hw.setJoystickAdcRaw(val);
    printf("[JOY] ADC set to %d -> class=%d\n", val, static_cast<int>(joy.classifyAdc(val)));
  } else if (cmd.rfind("png ", 0) == 0) {
    renderFrameSafe(hw, arbiter, ui, oled);
    const char* path = cmd.c_str() + 4;
    if (oled.writePng(path, 4)) {
      printf("[PNG] Saved %s\n", path);
    } else {
      fprintf(stderr, "[PNG] Failed to write %s\n", path);
    }
  } else if (cmd == "ascii") {
    renderFrameSafe(hw, arbiter, ui, oled);
    printf("%s", oled.toAsciiArt(true).c_str());
  } else if (cmd == "help") {
    printf("Commands: w/a/s/d/e/l, rx, cad, idle, tx, adc <N>, png <path>, ascii, quit\n");
  }
  power.tick();
  arbiter.tick();
}

static int runScriptedExport(const std::string& exportDir) {
  SafetyAssertionEngine safety(true);
  MockBanditHardware hw(safety);
  BanditPowerController power(hw);
  BanditRfDisplayArbiter arbiter(hw, power);
  BanditJoystick joy;
  BanditUiModel ui(hw, power, arbiter);
  VirtualOledFramebuffer oled;

  power.begin();
  arbiter.begin(false);  // Companion boots RF_SAFE

  BanditUiSnapshot snap;
  memset(&snap, 0, sizeof(snap));
  snap.role = BanditRole::COMPANION;
  strncpy(snap.callsign, "KN6BKT-NANO", sizeof(snap.callsign) - 1);
  snap.freqMhz = LORA_FREQ;
  snap.bwKhz = LORA_BW;
  snap.sf = LORA_SF;
  snap.cr = LORA_CR;
  snap.lastRssi = -84;
  snap.lastSnr = 7.2f;
  snap.noiseFloor = -114;
  snap.uptimeSec = 4215;
  strncpy(snap.transport, "USB+BLE+WiFi", sizeof(snap.transport) - 1);
  snap.clientConnected = true;
  snap.blePin = 482910;
  strncpy(snap.wifiIp, "192.168.1.42", sizeof(snap.wifiIp) - 1);
  snap.contactCount = 14;
  snap.radioOk = true;
  snap.oledOk = true;
  ui.updateSnapshot(snap);
  ui.pushMessage("Alice", "Beacon heard -84dBm on 910.525MHz", 1000);
  ui.pushMessage("K6RPT", "Repeater online, batt 12.1V XT30", 5000);

  auto saveStage = [&](const char* name) {
    renderFrameSafe(hw, arbiter, ui, oled);
    std::string path = exportDir + "/" + name + ".png";
    if (!oled.writePng(path.c_str(), 4)) {
      fprintf(stderr, "Failed to write %s\n", path.c_str());
      return false;
    }
    printf("=== %s ===\n%s", name, oled.toAsciiArt(true).c_str());
    return true;
  };

  bool ok = true;
  // Page 1: Status (boot SAFE)
  ok = ok && saveStage("page1_status");
  // Test RF deferral during active RX
  hw.setRadioRxActive(true);
  renderFrameSafe(hw, arbiter, ui, oled);
  hw.setRadioRxActive(false);

  // Page 2: Messages
  applyCommand("d", hw, power, arbiter, joy, ui, oled, safety);
  ok = ok && saveStage("page2_messages");

  // Page 3: Connectivity
  applyCommand("d", hw, power, arbiter, joy, ui, oled, safety);
  ok = ok && saveStage("page3_connectivity");

  // Page 4: RF & Fan Control (select 250 mW, then open 500 mW confirm modal)
  applyCommand("d", hw, power, arbiter, joy, ui, oled, safety);
  applyCommand("w", hw, power, arbiter, joy, ui, oled, safety);  // cursor -> 250mW
  applyCommand("e", hw, power, arbiter, joy, ui, oled, safety);  // apply 250mW (fan ON)
  ok = ok && saveStage("page4_rf_fan");

  applyCommand("w", hw, power, arbiter, joy, ui, oled, safety);  // cursor -> 500mW
  applyCommand("e", hw, power, arbiter, joy, ui, oled, safety);  // opens confirm modal
  ok = ok && saveStage("page4_confirm_modal");

  // Toggle YES and confirm 500mW
  applyCommand("a", hw, power, arbiter, joy, ui, oled, safety);
  applyCommand("e", hw, power, arbiter, joy, ui, oled, safety);
  // Arm RF & run a safe TX burst
  applyCommand("d", hw, power, arbiter, joy, ui, oled, safety);  // -> Page 5
  arbiter.setRfArmed(true);
  applyCommand("tx", hw, power, arbiter, joy, ui, oled, safety);
  // Trigger self-test on Page 5
  applyCommand("e", hw, power, arbiter, joy, ui, oled, safety);
  hw.setJoystickAdcRaw(JOY_ADC_UP);
  ok = ok && saveStage("page5_diagnostics");

  printf("[SIM] Safety violations: %zu | I2C deferrals: %u | TX count: %u | DAC: %u\n",
         safety.getViolationCount(),
         static_cast<unsigned>(arbiter.getI2cDeferralCount()),
         static_cast<unsigned>(arbiter.getTxCount()),
         static_cast<unsigned>(hw.getDacReadback()));
  return (ok && safety.getViolationCount() == 0 && arbiter.getI2cDeferralCount() >= 1) ? 0 : 1;
}

int main(int argc, char** argv) {
  std::string exportDir;
  for (int i = 1; i + 1 < argc; ++i) {
    if (strcmp(argv[i], "--export-dir") == 0) {
      exportDir = argv[i + 1];
    }
  }
  if (!exportDir.empty()) {
    return runScriptedExport(exportDir);
  }

  SafetyAssertionEngine safety(true);
  MockBanditHardware hw(safety);
  BanditPowerController power(hw);
  BanditRfDisplayArbiter arbiter(hw, power);
  BanditJoystick joy;
  BanditUiModel ui(hw, power, arbiter);
  VirtualOledFramebuffer oled;
  power.begin();
  arbiter.begin(false);

  BanditUiSnapshot snap;
  memset(&snap, 0, sizeof(snap));
  snap.role = BanditRole::COMPANION;
  strncpy(snap.callsign, "BanditNano-Sim", sizeof(snap.callsign) - 1);
  snap.freqMhz = LORA_FREQ;
  snap.bwKhz = LORA_BW;
  snap.sf = LORA_SF;
  snap.cr = LORA_CR;
  strncpy(snap.transport, "USB+BLE+WiFi", sizeof(snap.transport) - 1);
  strncpy(snap.wifiIp, "OFF", sizeof(snap.wifiIp) - 1);
  snap.radioOk = true;
  snap.oledOk = true;
  ui.updateSnapshot(snap);

  printf("Virtual RadioMaster Bandit Nano (NANO_B_V1.4) Simulator\n");
  printf("Type 'help' for commands, 'quit' to exit.\n");
  renderFrameSafe(hw, arbiter, ui, oled);
  printf("%s", oled.toAsciiArt(true).c_str());

  std::string line;
  while (printf("bandit> "), fflush(stdout), std::getline(std::cin, line)) {
    if (line == "quit" || line == "exit") break;
    if (line.empty()) continue;
    applyCommand(line, hw, power, arbiter, joy, ui, oled, safety);
    if (line != "ascii" && line.rfind("png ", 0) != 0) {
      renderFrameSafe(hw, arbiter, ui, oled);
      printf("%s", oled.toAsciiArt(true).c_str());
    }
  }
  return safety.getViolationCount() == 0 ? 0 : 1;
}
