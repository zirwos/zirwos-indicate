# Zirwos Indicate

An open-source desk and cubicle status light shaped like a small traffic signal.

![Zirwos Indicate, front three-quarter view](hardware/renders/01-front-three-quarter.png)

- **Red:** busy (in a meeting, in a call, presenting or Do not disturb).
- **Amber:** away.
- **Green:** available.
- **Purple-pink:** out of office.

A 2.8 in touchscreen beside the lights shows the meeting you are in, who it's with, a countdown to the next one, today's agenda, a focus timer and a clock. Visitors can tap **Knock**, and you get a message in Teams, Slack or on your phone.

It runs on its own over Wi-Fi from any USB-C charger and never plugs into your work computer. Your status comes in through a small relay that you host for free on your own Cloudflare account. Sources include Microsoft Teams presence and your Outlook calendar (through Power Automate), Slack, and anything that can send an HTTP request.

| | |
|---|---|
| Size | 56 W x 68 D x 152 H mm body, 116 mm wide with the screen. 182 mm tall on the desk stand. |
| Brain and screen | [Waveshare ESP32-S3-Touch-LCD-2.8](https://www.waveshare.com/product/esp32-related/displays/esp32-s3-touch-lcd-2.8.htm) (Wi-Fi, Bluetooth LE, 2.8 in IPS touch) |
| Lights | 21 WS2812B LEDs on three 7-LED round boards, one sealed cell per colour |
| Power | 5 V USB-C on the underside, any 2 A wall charger (about 0.5 A at the brightness cap) |
| Mounting | Desk stand, 1/4 in glass-panel clip, cubicle-wall hook, or a 1/4"-20 tripod thread |
| Parts cost | About $45 per unit at late-2026 prices, including about $5 of filament |
| Build time | About an hour with a soldering iron and two small screwdrivers |

## What's in this repository

| Folder | What it holds |
|---|---|
| [`hardware/`](hardware/) | Print-ready STLs, STEP files of every printed part and the assembly, renders, the wiring diagram and the logo |
| [`firmware/`](firmware/) | The ESP32-S3 firmware (Arduino, LVGL 9) and a USB setup script |
| [`relay/`](relay/) | The Cloudflare Worker relay, with the setup and configuration web app it serves |
| [`docs/`](docs/) | The guides |

## Guides

1. **[Build guide](docs/build-guide.md):** parts list, printing, wiring and assembly.
2. **[Software setup](docs/software-setup.md):** flash the firmware, deploy your relay, connect the Indicate.
3. **[Connect your status sources](docs/connect-sources.md):** Teams and Outlook through Power Automate, Slack, webhooks and knock alerts.
4. **[Control protocol](docs/protocol.md):** every JSON command the board understands, over USB, Bluetooth or the relay.

## How it fits together

```
Teams / Outlook ──► Power Automate ──┐
Slack workflow ──────────────────────┼──► your relay (Cloudflare Worker) ◄── Indicate polls every few seconds
scripts, Home Assistant, CI ─────────┘        │                             over your Wi-Fi
                                              └── setup web app (/), config web app (/app)
```

Nothing reaches into your company's systems from outside. Your work account pushes out, the relay holds the latest state, and the Indicate reads it. Keys are stored only as SHA-256 hashes on the relay. Firmware updates over Wi-Fi are signed with a key that never leaves your PC.

## Screen on the left or right

There is one set of parts. The display wing slides into either side of the housing, and a blank panel with the engraved logo fills the other side. For the screen on the left, the same wing goes in upside down.

![Screen on the left](hardware/renders/05-screen-on-left.png)

Then turn on **Rotate screen 180°** (Menu, Settings, or the Device tab of the web app). The picture and the touch turn together, and the setting is kept across restarts.

## License

See [LICENSE](LICENSE). "Zirwos" and the Zirwos logo are trademarks; see [TRADEMARKS.md](TRADEMARKS.md).

## Contributing

Issues and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).
