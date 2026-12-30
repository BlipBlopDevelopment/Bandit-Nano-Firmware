# RadioMaster Bandit Nano (`NANO_B_V1.4`) — Build & Flash Instructions

## Safety First
Always attach a **915 MHz antenna or 50 Ω dummy load** before powering up or enabling TX. Supply **12 V via XT30** before confirming `500 mW` or `1 W` output modes.

## Flash Layout (8 MB Puya `25Q64`, `dio`, `40m`)
| Segment | Offset | Size |
|---|---|---|
| `bootloader.bin` | `0x1000` | variable |
| `partitions.bin` | `0x8000` | `0x0C00` |
| `boot_app0.bin` | `0xE000` | `0x2000` |
| `firmware.bin` (`app0`) | `0x10000` | up to `3 MB` (`0x300000`) |
| `spiffs` | `0x610000` | `1.875 MB` (`0x1E0000`) |
| `coredump` | `0x7F0000` | `64 KB` (`0x10000`) |

Each release build also outputs a single-file merged binary (`bandit-nano-<role>-v<ver>-merged.bin`) flashable at `0x0`, plus `SHA256SUMS.txt` and `flash-manifest.json`.

## Flashing via `esptool.py`
```bash
# Back up stock 8 MB flash first!
esptool.py --chip esp32 --baud 460800 read_flash 0x0 0x800000 bandit_nano_stock_backup.bin

# Verify checksum
sha256sum -c SHA256SUMS.txt

# Flash merged single-file image (Companion / Repeater / Room Server)
esptool.py --chip esp32 --baud 460800 write_flash --flash_mode dio --flash_freq 40m --flash_size 8MB \
  0x0 bandit-nano-companion_all-v1.0.0-merged.bin
```

## Flashing via MeshCore Studio (`esptool-js`)
Select the merged `.bin` at offset **`0x0`** (or use the individual offsets from `flash-manifest.json`) with flash mode `DIO`, flash frequency `40 MHz`, flash size `8 MB`.

## Building from Source with PlatformIO
```bash
git clone https://github.com/meshcore-dev/MeshCore.git meshcore
git -C meshcore checkout 0ec908371c9e3e6c9244edff323990cfcf794a88
cp -r variants/radiomaster_bandit_nano_v1_4 meshcore/variants/
cp boards/radiomaster_bandit_nano.json meshcore/boards/
cp partitions/bandit_nano_8MB.csv meshcore/partitions/
cp tools/package_release.py meshcore/tools/

cd meshcore
pio run -e bandit_nano_companion_all
pio run -e bandit_nano_companion_usb
pio run -e bandit_nano_repeater
pio run -e bandit_nano_room_server
```
All outputs land under `meshcore/.pio/build/<env>/release/`.
