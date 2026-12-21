# RadioMaster Bandit Nano (NANO_B_V1.4) — Full Unlocked Kit

**Important:** A `.json` file configures hardware pins and unlocked capabilities inside MeshCore Studio — it is **not** executable ESP32 flash firmware. To flash your Bandit Nano over USB, compile the included variant into `.bin` firmware (using PlatformIO locally or the included GitHub Actions workflow).

## Safety First
Attach a **915 MHz antenna or 50Ω dummy load** before powering up or flashing TX tests. The SKY66122 PA outputs up to **1 W (30 dBm)**.

## Quick Build & Flash (PlatformIO)
1. Copy `radiomaster_bandit_nano/` into your cloned `MeshCore/variants/` folder.
2. Append `radiomaster_bandit_nano/platformio_env.ini` to the bottom of `MeshCore/platformio.ini`.
3. Backup stock 8 MB flash first (in MeshCore Studio → **Backup 8MB**).
4. Erase & Flash:
   ```bash
   pio run -e radiomaster_bandit_nano_unlocked -t erase
   pio run -e radiomaster_bandit_nano_unlocked -t upload
   ```
5. Connect in MeshCore Studio over **USB Serial (115200)**, **BLE (PIN `123456`)**, or **Wi-Fi / TCP (port `4403`)**.

## Loading the JSON Profile in MeshCore Studio
1. Open MeshCore Studio → top hardware dropdown → **Custom Hardware (Import JSON / EEPROM Dump)...**
2. Select `radiomaster_bandit_nano_unlocked.json` to inspect all unlocked features, GPIOs, and PA DAC calibrations in the analyzer tab.
