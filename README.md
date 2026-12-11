# Zirwos Indicate

**An open-source smart status light for your desk, glass office wall or cubicle.** Three traffic-signal lamps show at a glance whether you're busy, away, available or out of office, and a 2.8 in touchscreen beside them shows the details. Your status comes live from Microsoft Teams, your Outlook calendar, Slack or any webhook.

The whole project is open source: a 3D-printable body that needs no supports, about $45 of off-the-shelf parts, ESP32-S3 firmware with signed updates over Wi-Fi, and a relay you host yourself on Cloudflare's free plan.

![Zirwos Indicate, front three-quarter view](hardware/renders/01-front-three-quarter.png)

| Lamp | Means |
|---|---|
| 🔴 Red | **Busy.** In a meeting, on a call, presenting or Do not disturb. It breathes slowly while you're in a meeting. |
| 🟡 Amber | **Away.** |
| 🟢 Green | **Available.** Come on over. |
| 🟣 Purple-pink | **Out of office.** The screen says when you're back. |

The touchscreen shows what you're in and for how long, a countdown to your next meeting, today's agenda, a focus timer and a clock. Visitors can tap **Knock**, and you get a message in Teams, Slack or on your phone.

It runs over Wi-Fi from any USB-C phone charger. **It never plugs into your work computer**, and nothing reaches into your company's systems from outside.

## Is this project for me?

You'll be comfortable if you can:

- 3D print parts (or have a friend or print service do it)
- solder about 15 joints (a beginner can do this, nothing is surface mount)
- copy and paste commands into a terminal

You **don't** need to write code, and the cloud part runs on Cloudflare's free plan.

| | |
|---|---|
| Parts cost | About **$45** per unit (the first one costs about $165 because parts come in packs; those packs cover about 10 units) |
| Time | Roughly 6 to 8 h of printing (about 150 to 280 g of filament, depending on the mount), 1 h to build, 1 h of software setup |
| Size | 56 x 68 x 152 mm body, 116 mm wide with the screen, 182 mm tall on the desk stand |
| Mounting | Desk stand, clip for 1/4 in glass, cubicle-wall hook (60 mm or 3 in walls), or a tripod thread |

## Building one, step by step

Follow the guides in order. Each one starts with what you need and ends with a check that it worked.

| Step | Guide | Time |
|---|---|---|
| 1 | [Get the parts and tools](docs/1-parts-and-tools.md) | Ordering |
| 2 | [Print the parts](docs/2-print-the-parts.md) | 6 to 8 h, mostly unattended |
| 3 | [Wire the electronics](docs/3-wire-the-electronics.md) | 30 min |
| 4 | [Put it together](docs/4-assemble.md) | 30 min |
| 5 | [Set up your relay (the free cloud part)](docs/5-set-up-the-relay.md) | 20 min |
| 6 | [Put the software on the board](docs/6-flash-the-firmware.md) | 20 min |
| 7 | [Connect the Indicate to Wi-Fi and your relay](docs/7-connect-the-indicate.md) | 10 min |
| 8 | [Connect Teams, Outlook, Slack and more](docs/8-connect-status-sources.md) | 15 min per source |
| 9 | [Everyday use](docs/9-everyday-use.md) | |

> **Tip:** Steps 5 to 7 don't need the printed parts. Do them while your printer runs, with the bare display board on your desk, so you know the board works before you build it in.

Stuck? See [FAQ and troubleshooting](docs/faq-and-troubleshooting.md). New words? See the [glossary](docs/glossary.md).

## How it works

```
 Teams / Outlook ──► Power Automate ──┐
 Slack workflow ──────────────────────┼──►  your relay  ◄──── the Indicate asks for its status
 scripts, Home Assistant, CI ─────────┘   (Cloudflare,         every few seconds over Wi-Fi
                                           free plan)
                                              │
                                              └── web pages: setup (/) and settings (/app)
```

1. Your **sources** (Teams, Outlook, Slack...) send your status **out** to your relay.
2. The **relay** is a small program you run on your own free Cloudflare account. It keeps your latest status and decides which source wins when they disagree.
3. The **Indicate** checks the relay every few seconds and lights the right lamp.

Your keys are stored on the relay only as one-way hashes, and software updates over Wi-Fi are signed with a key that never leaves your computer.

## What's in this repository

| Folder | What's inside | Open it when you want to |
|---|---|---|
| [`docs/`](docs/) | The step-by-step guides above, the FAQ, a glossary, and the command reference | Build or set up an Indicate |
| [`hardware/print-files/`](hardware/print-files/) | Ready-to-print STL files, split into `1-body` (print all) and `2-mounts` (pick one) | Print the parts |
| [`hardware/cad/`](hardware/cad/) | STEP files of every printed part and the whole assembly | Change the design in a CAD program |
| [`hardware/renders/`](hardware/renders/), [`hardware/wiring/`](hardware/wiring/) | Pictures of the design and the wiring diagram | See how it goes together |
| [`firmware/`](firmware/) | The program that runs on the display board (Arduino, LVGL) and a USB setup script | Flash or change the board's software |
| [`relay/`](relay/) | The Cloudflare relay and its web pages | Deploy or change the cloud part |

## Screen on the left or right

There is one set of parts. The display wing slides into either side of the body, and a blank panel with the engraved logo fills the other side. For the screen on the left, the same wing goes in upside down.

![Screen on the left](hardware/renders/05-screen-on-left.png)

> **Screen on the left:** turn on **Menu > Settings > Rotate screen** (at the bottom of Settings) on the Indicate, or **Rotate screen 180°** on the settings app's **Device** page. The picture and touch turn together, and the setting is kept across restarts. Needs firmware 2.2.0 or newer. *This setting is new and hasn't been tested on a built Indicate yet.*

## License

- Software (`firmware/`, `relay/`): [MIT](LICENSE).
- Hardware design files and guides (`hardware/`, `docs/`): [CC BY-SA 4.0](hardware/LICENSE).
- "Zirwos", "Zirwos Indicate" and the logo are trademarks and are not covered by either license. See [TRADEMARKS.md](TRADEMARKS.md) before you sell or publish your own version.

## Contributing

Ideas, fixes and photos of your build are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).
