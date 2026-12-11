# FAQ and troubleshooting

[← All guides](README.md)

## Questions

**Does it plug into my work computer?**
No, and it shouldn't. It runs from any USB-C phone charger and gets your status over Wi-Fi from your own relay. Use a home computer for setup.

**Does my company need to install or approve anything?**
Nothing is installed on company machines. Your status reaches the relay through Power Automate flows that you build in your own work account. Some companies block Power Automate's HTTP action or Microsoft Graph; see [If something is blocked](8-connect-status-sources.md#if-something-is-blocked). Slack and scripts work without Power Automate. If you're not sure, ask your IT team before you set up flows.

**What does it cost to run?**
Nothing beyond electricity. The relay fits easily in Cloudflare's free plan for a handful of Indicates. The Teams and Outlook flows use the HTTP action, which needs a Power Automate premium licence; many work accounts already have one.

**What data leaves my company?**
Only what your flows send. The calendar flow sends each event's subject, start, end, time zone, "show as", all-day flag and location. It never sends meeting bodies or attendee lists. You can turn titles off on the Indicate (**Menu > Titles**).

**Who can see my status?**
Anyone with your ingest key can send status, and anyone with your device key can read it. Your settings app is behind your `APP_PASSWORD`. The relay stores keys only as one-way hashes.

**Does it work on 5 GHz Wi-Fi?**
No, only 2.4 GHz. Most routers broadcast both. Guest networks with a sign-in web page ("captive portals") don't work either.

**Can I use Google Calendar or Google Meet?**
Not built in yet. Anything that can send a web request can use the [`/push` address](8-connect-status-sources.md#webhooks-and-scripts), for example a Google Apps Script. Contributions welcome.

**Can I put the screen on the left?**
Yes. The wing goes in upside down, then turn on **Menu > Settings > Rotate screen** (at the bottom of Settings) on the Indicate, or **Rotate screen 180°** on the settings app's **Device** page. It's off by default, needs firmware 2.2.0 or newer, and hasn't been tested on a built Indicate yet.

**Can I have more than one Indicate?**
Yes. Create keys for each device ID (`indicate-01`, `indicate-02`...) on the setup page. The settings app manages one device at a time (set by the `APP_DEVICE` secret).

**Can I change the lamp colours or brightness?**
Yes: **Menu > Settings** on the Indicate, or the **Device** page in the settings app. Brightness is capped so a phone charger can always power it.

**Can I sell these?**
The designs are open source, but "Zirwos" and the logo are trademarks. Read [TRADEMARKS.md](../TRADEMARKS.md) first.

## Troubleshooting

### Building

| Problem | Try this |
|---|---|
| The lamp colours bleed into each other | The LED carrier must be printed in **black**, and each LED board should cover its wire slot completely |
| One lamp, or the lamps below it, stay dark | Data runs red → amber → green. Check the yellow wire into **DIN** of the first dark lamp, and **DOUT** of the lamp above it. Check its 5 V and GND too. |
| No lamps at all, but the screen works | Check the 330 Ω resistor and the yellow wire from 12-pin pin 11 to the red board's **DIN** (not DOUT) |
| The screen glass doesn't sit flush | Check the back cover's 0.2 mm sacrificial layers are cleared and the 4 standoff screws are seated |
| A screw spins without tightening | The plastic thread stripped. Use the next size longer, or a drop of CA glue in the hole, let it set, and try again gently |

### Flashing

| Problem | Try this |
|---|---|
| No port appears | Use a USB-C **data** cable (many are charge-only). Try another USB port. |
| Upload fails to connect | Hold **BOOT**, tap **RESET**, let go of BOOT, then upload again |
| `lv_conf.h` not found, or LVGL errors | Copy `firmware/zirwos_indicate/lv_conf.h` into your Arduino `libraries` folder, next to the `lvgl` folder |
| Build errors in a library | Install the exact versions listed in [step 6](6-flash-the-firmware.md#62-install-the-arduino-tools) |
| "Port busy" or "access denied" | Close the Arduino Serial Monitor, the setup page and any other program using the port |

### Setting up and everyday use

| Problem | Try this |
|---|---|
| The picture or touch is upside down | Turn **Rotate screen** on (or off) at the bottom of **Menu > Settings**. |
| The screen shows demo screens | Turn demo mode off on the setup page (step 4), or send `{"demo":false}` over USB. It also turns off by itself when the first real status arrives. |
| **Menu > Sources** says Wi-Fi isn't connected | Only 2.4 GHz networks work. Check the password and send Wi-Fi again, or use **Menu > Wi-Fi**. |
| The setup page can't find the Indicate | Use Chrome or Edge, not Safari or Firefox. Close anything else using the USB port. |
| The relay rejects the Indicate (`{"get":"relay"}` shows `last_code` 401) | Wrong device key or device ID. Send the relay settings again from the setup page. |
| A Power Automate HTTP step returns 401 | Wrong or missing `x-zirwos-key`. Copy the ingest key again, with no spaces. |
| A flow runs fine but the light doesn't change | A status you set by touch may be holding (until your meeting ends). Check **Menu > Sources**, or open `<relay>/v1/d/<id>/debug` with your ingest key. |
| Times are off by hours | Set your time zone on the setup page or in the settings app |
| Lamps are off during the day | Check office hours (**Menu > Settings**). After hours the lamps are off on purpose. |
| **Install update** does nothing | Check that you ran `node publish-firmware.js --init` *before* the first USB flash, and that the new `FW_VERSION` is higher than the one on the board |
| The board restarts by itself | It restarts on purpose if it loses touch with the relay for 15 minutes or freezes. If it keeps crashing, it goes into a dim **safe mode**; the settings app's **Software** page shows the crash report. |

### If a key leaks

Create new keys with **Replace keys** on the setup page (or **Setup & keys** in the settings app). The old keys stop working at once. Then update your flows and send the new device key to the Indicate.

## Still stuck?

Open an issue on GitHub. Include your firmware version (**Menu > Settings**), what you expected, and what happened. **Never paste keys, passwords, webhook addresses or your relay's secrets** into an issue.
