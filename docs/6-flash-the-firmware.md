# Step 6: Put the software on the board

[← Set up your relay](5-set-up-the-relay.md) · Next: [Connect the Indicate →](7-connect-the-indicate.md)

"Flashing" means copying the Indicate's program (the **firmware**) onto the display board over USB. You do this once over USB; after that, updates can come over Wi-Fi.

**You need:** your home computer with Node.js (from [step 5](5-set-up-the-relay.md)), a USB-C **data** cable (some cheap cables only charge), and the display board, built in or bare on your desk.

## 6.1 Make your signing key (once, before the first flash)

Updates over Wi-Fi are signed, so your board only ever installs software that you made. In a terminal in the `relay` folder:

```sh
node publish-firmware.js --init
```

This does two things:

- writes your **private key** to `firmware/OTA-SIGNING-KEY-do-not-share.pem`
- writes the matching **public key** into `firmware/zirwos_indicate/ota_key.h`, which gets built into the firmware

> **Back up the `.pem` file** (for example on a USB stick or in your password manager) and never share it or upload it anywhere. If you lose it, you can still update over USB. If someone else gets it, they could push software to your board through your relay.

If you skip this step, the board still works, but it refuses every update over Wi-Fi. Updates over USB always work.

## 6.2 Install the Arduino tools

These are the exact versions the firmware was built and tested with. Newer versions will *probably* work, but if something fails to build, use these.

| Item | Version |
|---|---|
| Arduino ESP32 boards (`esp32` by Espressif Systems) | 3.3.12 |
| `lvgl` library | 9.2.2 |
| `GFX Library for Arduino` | 1.7.0 |
| `Adafruit NeoPixel` | 1.15.6 |
| `ArduinoJson` | 7.4.2 |

### Option A: Arduino IDE (easiest)

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) (version 2).
2. **Boards:** open **Tools > Board > Boards Manager**, search `esp32`, and install **esp32 by Espressif Systems**, version **3.3.12**. If it isn't listed, add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` under **File > Preferences > Additional boards manager URLs** first.
3. **Libraries:** open **Tools > Manage Libraries** and install the four libraries above, at those versions.
4. **LVGL settings file:** copy `firmware/zirwos_indicate/lv_conf.h` into your Arduino **libraries** folder, next to the `lvgl` folder (not inside it). The libraries folder is usually `Documents/Arduino/libraries`.
5. Open `firmware/zirwos_indicate/zirwos_indicate.ino`.
6. Under **Tools**, set:

   | Setting | Value |
   |---|---|
   | Board | ESP32S3 Dev Module |
   | USB CDC On Boot | Enabled |
   | USB Mode | Hardware CDC and JTAG |
   | Flash Size | 16MB (128Mb) |
   | Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
   | PSRAM | OPI PSRAM |
   | Flash Mode | QIO 80MHz |
   | Port | The port that appears when you plug the board in |

7. Click **Upload** (the → arrow). The first build takes a few minutes.

### Option B: the command line (arduino-cli)

From the top folder of this repository, with [arduino-cli](https://arduino.github.io/arduino-cli/) installed:

```sh
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "lvgl@9.2.2" "GFX Library for Arduino@1.7.0" "Adafruit NeoPixel@1.15.6" "ArduinoJson@7.4.2"

# LVGL looks for its settings file next to its own folder.
# "arduino-cli config get directories.user" shows where your Arduino folder is.
cp firmware/zirwos_indicate/lv_conf.h <your Arduino folder>/libraries/lv_conf.h

arduino-cli compile --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,FlashMode=qio,USBMode=hwcdc" \
  --output-dir firmware/build firmware/zirwos_indicate

arduino-cli upload -p <port> --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,FlashMode=qio,USBMode=hwcdc" \
  --input-dir firmware/build firmware/zirwos_indicate
```

**Which port?** On Windows it's `COM3` or similar (Device Manager > Ports). On macOS it's `/dev/cu.usbmodem…`, and on Linux `/dev/ttyACM0`. `arduino-cli board list` shows it.

## If the upload can't connect

Put the board into download mode by hand: **hold BOOT**, tap **RESET**, let go of BOOT, then upload again. Press RESET once more after the upload finishes.

## Check before moving on

- [ ] The screen shows the Zirwos boot animation, then demo screens
- [ ] The lamps light (if the LEDs are wired)

## Later: updates over Wi-Fi

Once your Indicate is on Wi-Fi ([step 7](7-connect-the-indicate.md)), you don't need the USB cable for updates:

1. Raise `FW_VERSION` in `firmware/zirwos_indicate/config.h` (for example from `2.1.3` to `2.1.4`).
2. Build it. With Option B, the `compile` command above puts the file in `firmware/build/`. In the IDE, use **Sketch > Export Compiled Binary**, which puts it in a `build` folder inside `firmware/zirwos_indicate/`.
3. In the `relay` folder, run `node publish-firmware.js`. If you built in the IDE, add the path to the file: `node publish-firmware.js <path to>/zirwos_indicate.ino.bin`. This needs `relay/SECRETS-do-not-share.json` from [step 5.4](5-set-up-the-relay.md#54-optional-save-your-settings-in-a-local-file).
4. Press **Install update** in the settings app (Software page), or on the board (**Menu > Settings > Software**).

If the new version can't reach your relay within 10 minutes, or crashes first, the board goes back to the previous version by itself.

## Change the defaults (optional)

`firmware/zirwos_indicate/config.h` has the settings a brand-new board starts with, such as `DEFAULT_OWNER` (your first name) and `DEFAULT_TZ` (time zone, Pacific by default). You don't need to change them: you can set both from the setup page in the next step.

Next: [Connect the Indicate →](7-connect-the-indicate.md)
