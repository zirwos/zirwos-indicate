# Firmware

The program that runs on the display board (a Waveshare ESP32-S3-Touch-LCD-2.8). It draws the touchscreen (LVGL 9), drives the 21 lamp LEDs, joins Wi-Fi (up to 5 saved networks), talks to your relay, handles Bluetooth setup, installs signed updates over Wi-Fi, and watches its own health.

**Just want to flash it?** Follow [Step 6: Put the software on the board](../docs/6-flash-the-firmware.md). You don't need to change any code.

- Every USB, Bluetooth and relay command: [command reference](../docs/reference-protocol.md)

## What each file does

| File | What it does |
|---|---|
| `zirwos_indicate/zirwos_indicate.ino` | The main program: screens, touch, status logic, USB and Bluetooth commands |
| `zirwos_indicate/config.h` | Pins, version number, LED power cap, and the defaults a new board starts with. **Start here if you want to change something.** |
| `zirwos_indicate/relay_client.ino` | Asks your relay for your status, applies it, and sends knocks and events |
| `zirwos_indicate/wifi_multi.ino`, `wifi_screen.ino` | Saved networks and the on-screen Wi-Fi setup |
| `zirwos_indicate/settings_screen.ino`, `secrets_screen.ino` | The Settings screens, and the PIN-protected screen that shows your ingest key |
| `zirwos_indicate/effects.ino` | Lamp animations and holiday light shows |
| `zirwos_indicate/ota.ino`, `ota_hooks.cpp`, `ota_key.h` | Signed updates over Wi-Fi, with automatic rollback. `ota_key.h` holds **your** public key, written by `node relay/publish-firmware.js --init`. |
| `zirwos_indicate/system_health.ino`, `health.h` | Crash reports, watchdogs and safe mode |
| `zirwos_indicate/wordmark.c` | The boot-screen logo (a trademark; see [TRADEMARKS.md](../TRADEMARKS.md)) |
| `zirwos_indicate/lv_conf.h` | LVGL settings. Copy it into your Arduino `libraries` folder, next to the `lvgl` folder. |
| `tools/indicate-setup.ps1` | Windows: sends Wi-Fi and relay settings to the board over USB |

**Pins:** the LEDs are on GPIO18 (through a 330 Ω resistor). The display and touch use the Waveshare board's own wiring.

The sketch folder must stay named `zirwos_indicate`, because Arduino needs the folder and the main `.ino` file to have the same name.
