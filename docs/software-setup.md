# Software setup

There are three parts to this:

1. Deploy your own relay on Cloudflare (free plan).
2. Create a signing key, then build and flash the firmware.
3. Connect the Indicate to Wi-Fi and to your relay.

Then [connect your status sources](connect-sources.md).

You need a Windows, macOS or Linux PC with [Node.js](https://nodejs.org) 20 or newer, a free [Cloudflare account](https://dash.cloudflare.com/sign-up), and Chrome or Edge for the setup page (it uses Web Serial and Web Bluetooth).

## 1. Deploy the relay

The relay is a Cloudflare Worker with one Durable Object per Indicate. It holds your latest status, merges your sources, and answers the Indicate's polls. It also serves two web pages: a setup page at `/`, and a sign-in config app at `/app`.

```sh
cd relay
npm install
npx wrangler login              # opens a browser to sign in to Cloudflare
npm run deploy                  # builds app.js from webapp-src/ and deploys
```

Wrangler prints your relay address, for example `https://zirwos-indicate-relay.<your-subdomain>.workers.dev`. Open `<address>/health` and check that it answers `{"ok":true,...}`.

Then set the secrets. Each command asks for the value, and the values are never stored in the repository.

| Secret | What it is | Required |
|---|---|---|
| `ADMIN_KEY` | A long random string. Used once per device to create its keys. | Yes |
| `APP_PASSWORD` | The password for the config app at `/app` | Yes, for `/app` |
| `APP_SESSION_SECRET` | Another long random string. Signs the config app's sign-in cookie. | Recommended |
| `APP_DEVICE` | The device ID the config app manages (default `indicate-01`) | Only if you use another ID |
| `KNOCK_WEBHOOK`, `KNOCK_SLACK`, `KNOCK_NTFY` | Fallback knock destinations. You can also paste these in the config app. | No |

```sh
npx wrangler secret put ADMIN_KEY
npx wrangler secret put APP_PASSWORD
npx wrangler secret put APP_SESSION_SECRET
```

A quick way to make a random string: `node -e "console.log(require('crypto').randomBytes(24).toString('base64url'))"`.

### Create keys for your device

Each Indicate has an ID (letters, numbers and dashes, such as `indicate-01`) and two keys:

| Key | Starts with | Who uses it |
|---|---|---|
| Device key | `zdv_` | Only the Indicate, to read its status |
| Ingest key | `zin_` | Your Power Automate flows, Slack workflows and scripts, to send status in |

The easiest way to create them is step 3 of the setup page (**Create keys for this device**), using your `ADMIN_KEY`. Or with curl:

```sh
curl -X POST https://<your-relay>/v1/admin/devices/indicate-01 -H "x-zirwos-admin: <your ADMIN_KEY>"
```

The keys are shown once. The relay stores only their SHA-256 hashes.

Copy `relay/SECRETS.example.json` to `relay/SECRETS-do-not-share.json` and fill it in. That file is git-ignored. The firmware publisher and the USB setup script read it.

## 2. Firmware

### Signing key (once)

Updates over Wi-Fi are signed with ECDSA P-256. The board only installs a file signed with your key. Create the key once:

```sh
cd relay
node publish-firmware.js --init
```

This writes your private key to `firmware/OTA-SIGNING-KEY-do-not-share.pem`, and writes the matching public key into `firmware/zirwos_indicate/ota_key.h`. **Back up the .pem file somewhere safe and never commit or share it.** If you lose it, the board can only be updated over USB again. If someone else gets it, they can push firmware to your board through your relay.

Until you run `--init`, the placeholder in `ota_key.h` makes the board refuse all Wi-Fi updates. Updates over USB always work.

### Build and flash

The firmware is an Arduino sketch for the ESP32-S3. These are the versions it was built and tested with:

| Item | Version |
|---|---|
| Arduino ESP32 core (`esp32` by Espressif) | 3.3.12 |
| LVGL | 9.2.2 (the repository's `lv_conf.h` sits next to the sketch) |
| GFX Library for Arduino | 1.7.0 |
| Adafruit NeoPixel | 1.15.6 |
| ArduinoJson | 7.4.2 |

**Board settings:** ESP32S3 Dev Module, USB CDC On Boot: Enabled, USB Mode: Hardware CDC and JTAG, Flash Size: 16MB, Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS), PSRAM: OPI PSRAM, Flash Mode: QIO.

With [arduino-cli](https://arduino.github.io/arduino-cli/):

```sh
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "lvgl@9.2.2" "GFX Library for Arduino@1.7.0" "Adafruit NeoPixel@1.15.6" "ArduinoJson@7.4.2"

# LVGL looks for its config next to its own folder:
cp firmware/zirwos_indicate/lv_conf.h <your Arduino libraries folder>/lv_conf.h

arduino-cli compile --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,FlashMode=qio,USBMode=hwcdc" \
  --output-dir firmware/build firmware/zirwos_indicate

arduino-cli upload -p <port> --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,FlashMode=qio,USBMode=hwcdc" \
  --input-dir firmware/build firmware/zirwos_indicate
```

The port is `COM3` or similar on Windows, and `/dev/ttyACM0` or `/dev/cu.usbmodem…` on Linux or macOS. If upload can't connect, hold **BOOT** on the board, tap **RESET**, release BOOT and try again.

The libraries folder is `Documents/Arduino/libraries` by default (`arduino-cli config get directories.user` shows it). In the Arduino IDE, install the same core and libraries, copy `lv_conf.h` the same way, and set the board options under Tools.

### Personal defaults

`firmware/zirwos_indicate/config.h` has the defaults a fresh board starts with, such as `DEFAULT_OWNER` and `DEFAULT_TZ` (a POSIX time zone; Pacific by default). You don't need to change them. You can set both later from the setup page or with a USB command.

### Later updates over Wi-Fi

Bump `FW_VERSION` in `config.h`, build, then:

```sh
cd relay
node publish-firmware.js            # or: node publish-firmware.js path/to/zirwos_indicate.ino.bin
```

Then press **Install update** in the config app (Software page), or on the board (Settings > Software). If the new version can't reach your relay within 10 minutes, or crashes first, the board goes back to the previous one.

## 3. Connect the Indicate

Plug the Indicate into your PC and open your relay's address (the setup page) in Chrome or Edge.

1. **Connect:** pick USB, or hold the screen for 3 s and use Bluetooth with the 6-digit code it shows.
2. **Wi-Fi:** send a 2.4 GHz network and its password. You can also pick a network on the Indicate's own Wi-Fi screen. It keeps up to 5 networks.
3. **Relay account:** fill in your relay address, device ID and device key (or create keys here), then **Send to Indicate**.
4. **Preferences:** your first name for the Knock screen, your time zone, visitor lock, and demo mode off.
5. **Sources and test:** press **Busy** and check that the lamp turns red within a few seconds.

Or use the script, which reads `relay/SECRETS-do-not-share.json` and asks for the Wi-Fi password locally (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File firmware\tools\indicate-setup.ps1
```

Now the Indicate can run from any USB-C charger. Go on to [connect your status sources](connect-sources.md).

## The config app

Open `<your relay>/app` and sign in with `APP_PASSWORD`. It works on a phone too, follows your system's light or dark theme, and refreshes itself every 15 seconds while it is open. Its pages:

| Page | What it does |
|---|---|
| Overview | What the light shows and why, the meeting you're in (with a progress bar) or a countdown to the next one, today's agenda, a status you set by hand with how long it holds, and a test notification to the screen |
| Sources | Each source's live state, its address to copy, and an example request. Switch a source off to stop listening to it. |
| Rules | Which source wins when they disagree (drag to reorder), how Teams Away, Offline and tentative meetings count, and work hours |
| Knock | Where a knock goes (Teams, Slack, phone), a test knock, and recent knocks with what happened to each delivery |
| Device | Your name and time zone, lamp brightness and colours with a live preview, office hours, visitor lock, and light shows |
| Software | Install an update, restart the board, Wi-Fi signal, uptime, memory, crashes, and what the board reported |
| Setup & keys | Other ways to set the board up, keyboard shortcuts, and replacing a key (type `replace` to confirm) |

Keyboard shortcuts: `1` to `4` set Busy, Away, Available or Out of office, `0` goes back to automatic, `R` refreshes, and `Ctrl+S` saves.

## Troubleshooting

| Symptom | What to check |
|---|---|
| The board shows demo screens | Turn demo mode off on the setup page, or send `{"demo":false}`. Demo mode also turns off by itself when the first real status arrives. |
| Sources screen says Wi-Fi not set up | The board only joins 2.4 GHz networks. Send Wi-Fi again from the setup page. |
| `{"get":"relay"}` shows `last_code` 401 | Wrong device key or device ID. Send the relay settings again. |
| Times are off by hours | Set your time zone, for example `{"tz":"EST5EDT,M3.2.0,M11.1.0"}`. |
| Install update does nothing | Check that `ota_key.h` has your public key (run `--init` before the USB flash), and that the published version is newer than the running one. |

USB commands are one JSON object per line at 115200 baud. Close the Arduino Serial Monitor before you use the setup page or script. The full list is in [protocol.md](protocol.md).
