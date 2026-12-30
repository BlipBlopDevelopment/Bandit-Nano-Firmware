# RadioMaster Bandit Nano (`NANO_B_V1.4`) — MeshCore 3-in-1 Firmware Suite

Hardware-safe MeshCore firmware suite for the **RadioMaster Bandit Nano 915 MHz** (`ESP32-D0WDQ6`, 8 MB Puya `25Q64` flash, Semtech `SX1276` on `RFO_HF`, Skyworks `SKY66122-11` 1 W FEM, flipped `SSD1306` 128×64 OLED, 5-way analog joystick, cooling fan).

Anchored to upstream **`meshcore-dev/MeshCore` @ `0ec908371c9e3e6c9244edff323990cfcf794a88` (`v1.19.0`)**.

## Safety First
Always attach a **915 MHz antenna or 50 Ω dummy load** before powering or transmitting.
- `SX1276` is locked to **`RFO_HF` only** (max `+12 dBm`, safely below `SKY66122` `+16 dBm` absolute maximum input).
- **`GPIO 12` (Option A):** Owned strictly by `TwoWire` I2C `SCL` (idle HIGH via pull-up) per `ExpressLRS/targets` commit `55fa882` and `SKY66122-11` datasheet `204782G`. `BanditRfDisplayArbiter` defers all OLED I2C transfers during active RX/CAD/TX and sequences `TXEN` (`GPIO 33`) with microsecond dead-times, DAC safe-idle reset, `8 s` TWDT, and `5000 ms` hardware TX cutoff timer.
- **Thermal & High-Power Interlocks:** Cooling fan (`GPIO 2`) turns ON automatically at `>= 250 mW` with a `30 s` cooldown timer. `500 mW` and `1 W` modes hard-block fan `OFF` and require explicit on-screen confirmation (`CONFIRM 12V XT30 + 915MHz ANTENNA`).
- **Companion Boot-Safe Default:** Companion firmware boots `RF:SAFE` (TX inhibited) until explicitly armed (long-press `ENTER` on Page 1 or CLI `bandit arm`).

## Build Targets (PlatformIO)
- `bandit_nano_companion_all` — USB Serial + BLE (PIN `123456`) + Wi-Fi TCP (port `5000`)
- `bandit_nano_companion_usb` — USB Serial only
- `bandit_nano_repeater` — Autonomous repeater + remote admin CLI + OLED
- `bandit_nano_room_server` — Persistent BBS room server (`SPIFFS`) + remote admin CLI + OLED
- `bandit_nano_native_test` — Host hardware safety assertion & unit tests

## Local Verification (No Hardware Required)
```bash
# 1. Hardware safety & unit test suite (-Wall -Wextra -Werror)
g++ -std=c++17 -Wall -Wextra -Werror -O2 \
  -Ivariants/radiomaster_bandit_nano_v1_4 -Itest/mock_hal \
  variants/radiomaster_bandit_nano_v1_4/BanditArbiter.cpp \
  variants/radiomaster_bandit_nano_v1_4/BanditPowerController.cpp \
  variants/radiomaster_bandit_nano_v1_4/BanditJoystick.cpp \
  variants/radiomaster_bandit_nano_v1_4/BanditUiModel.cpp \
  test/mock_hal/SafetyAssertionEngine.cpp \
  test/mock_hal/MockBanditHardware.cpp \
  test/mock_hal/VirtualOledFramebuffer.cpp \
  test/test_bandit_safety.cpp -o /tmp/test_bandit_safety && /tmp/test_bandit_safety

# 2. Interactive Virtual OLED & Joystick simulator
g++ -std=c++17 -Wall -Wextra -Werror -O2 \
  -Ivariants/radiomaster_bandit_nano_v1_4 -Itest/mock_hal \
  variants/radiomaster_bandit_nano_v1_4/BanditArbiter.cpp \
  variants/radiomaster_bandit_nano_v1_4/BanditPowerController.cpp \
  variants/radiomaster_bandit_nano_v1_4/BanditJoystick.cpp \
  variants/radiomaster_bandit_nano_v1_4/BanditUiModel.cpp \
  test/mock_hal/SafetyAssertionEngine.cpp \
  test/mock_hal/MockBanditHardware.cpp \
  test/mock_hal/VirtualOledFramebuffer.cpp \
  test/sim_cli.cpp -o /tmp/sim_cli && /tmp/sim_cli

# 3. Release packager unit tests
python3 -m unittest discover -s tools -p 'test_*.py' -v
```

## 5-Page OLED UI (5-Way Joystick on `GPIO 39`)
1. **Status** — Role, callsign, freq/BW/SF, TX tier, RF `SAFE`/`ARMED`, RSSI/SNR, uptime (`ENTER`: advert, long `ENTER`: toggle arm/safe)
2. **Messages** — Message count, sender, wrapped snippet (`UP`/`DOWN`: scroll)
3. **Connectivity** — Active transport, client status, BLE PIN, Wi-Fi IP, peers, TX/RX counts
4. **RF & Fan Control** — `100mW`/`250mW`/`500mW`/`1W` selector with confirmation modal for `>=500mW`, Fan `AUTO`/`FORCE ON`/`OFF` (long `ENTER` cycles; `OFF` blocked at `>=500mW`)
5. **Diagnostics & Self-Test** — SX1276 `RegVersion` (`0x12`), live DAC readback, I2C deferral counter, WDT trips, free heap, reset reason, live joystick ADC (`ENTER`: run self-test)

## Staging into Upstream MeshCore
Copy `variants/radiomaster_bandit_nano_v1_4/`, `boards/radiomaster_bandit_nano.json`, `partitions/bandit_nano_8MB.csv`, and `tools/package_release.py` into a checkout of `meshcore-dev/MeshCore` at commit `0ec908371c9e3e6c9244edff323990cfcf794a88`. Do **not** append to `MeshCore/platformio.ini` (it already globs `variants/*/platformio.ini`).
