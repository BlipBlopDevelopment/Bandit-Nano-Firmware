[README.md](https://github.com/user-attachments/files/36877181/README.md)
# RadioMaster Bandit Nano (NANO_B_V1.4) — MeshCore Variant

## Installation into MeshCore Repository
1. Fork or clone the official `meshcore-dev/MeshCore` repository.
2. Extract this archive directly into the root of your MeshCore repository:
   - `variants/radiomaster_bandit_nano/` (variant headers, board target, UI, and PlatformIO targets)
   - `.github/workflows/build_bandit_nano.yml` (optional GitHub Actions cloud compiler)
3. Ensure your root `platformio.ini` includes `variants/radiomaster_bandit_nano/platformio.ini` under `extra_configs`.
4. Commit and push to your GitHub fork (Actions will automatically compile all four `.bin` targets) OR build locally with PlatformIO:
   ```bash
   pio run -e bandit_nano_companion_all -t upload
   pio run -e bandit_nano_repeater -t upload
   pio run -e bandit_nano_room_server -t upload
   ```

## Safety Notice
Always attach a 915 MHz antenna or 50-ohm dummy load before powering or flashing the Bandit Nano.
