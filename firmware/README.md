# Firmware

ESP32-S3 Arduino firmware for the Waveshare ESP32-S3-Touch-LCD-2.8. It drives the LVGL 9 touchscreen, the 21 WS2812B lamp LEDs, Wi-Fi with up to 5 saved networks, the relay client, Bluetooth setup, signed updates over Wi-Fi and health monitoring with safe mode.

- Build, flash and set up the board: [docs/software-setup.md](../docs/software-setup.md)
- USB, Bluetooth and relay commands: [docs/protocol.md](../docs/protocol.md)

| File | What it does |
|---|---|
| `zirwos_indicate.ino` | Screens, touch, status logic, USB and Bluetooth command handling |
| `config.h` | Pins, version, LED power cap, defaults |
| `relay_client.ino` | Polls your relay, applies status, agenda and settings, and posts events and knocks |
| `wifi_multi.ino`, `wifi_screen.ino` | Saved networks and the on-screen Wi-Fi setup |
| `settings_screen.ino`, `secrets_screen.ino` | Settings screens, and a PIN-protected screen that shows the ingest key |
| `effects.ino` | Lamp animations and holiday light shows |
| `ota.ino`, `ota_hooks.cpp`, `ota_key.h` | Signed updates over Wi-Fi with rollback. `ota_key.h` holds **your** public key, written by `node relay/publish-firmware.js --init`. |
| `system_health.ino`, `health.h` | Crash reports, watchdogs, safe mode |
| `wordmark.c` | The boot-screen wordmark (a trademark; see TRADEMARKS.md) |
| `lv_conf.h` | LVGL configuration. Copy it next to the `lvgl` folder in your Arduino libraries folder. |
| `tools/indicate-setup.ps1` | Windows: send Wi-Fi and relay settings to the board over USB |

Pins: LEDs on GPIO18 (through 330 Ω). The display and touch use the Waveshare board's fixed wiring.