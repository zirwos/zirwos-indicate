# Step 7: Connect the Indicate to Wi-Fi and your relay

[← Put the software on the board](6-flash-the-firmware.md) · Next: [Connect Teams, Outlook, Slack →](8-connect-status-sources.md)

Now you tell the Indicate two things: **which Wi-Fi to join**, and **where your relay is**.

**You need:** the Indicate plugged into your home computer with a USB-C data cable, **Chrome or Edge** (they can talk to USB and Bluetooth devices; Safari and Firefox can't), and the details you saved in [step 5](5-set-up-the-relay.md): relay address, device ID, device key and ingest key.

> Close the Arduino IDE's Serial Monitor first. Only one program can use the USB connection at a time.

## Using the setup page (recommended)

Open your relay address (for example `https://zirwos-indicate-relay.<your-name>.workers.dev`) in Chrome or Edge, and follow the five steps on the page:

1. **Connect.** Choose **USB** and pick the Indicate from the list. No cable handy? Hold your finger on the screen for 3 seconds, choose **Bluetooth**, and type the 6-digit code the Indicate shows.
2. **Wi-Fi.** Enter your network name and password. The Indicate only joins **2.4 GHz** networks (most home routers offer one). It remembers up to 5 networks, so you can add home and office.
3. **Relay account.** Fill in your relay address, device ID and device key (or create the keys right here), then press **Send to Indicate**.
4. **Preferences.** Your first name (shown on the Knock screen), your time zone, visitor lock, and **turn demo mode off**.
5. **Test.** Press **Busy**. The red lamp should light within a few seconds.

You can also add Wi-Fi on the Indicate itself: **Menu > Wi-Fi**, pick a network, and type the password on the screen.

## Or: the Windows setup script

If you filled in `relay/SECRETS-do-not-share.json` in [step 5.4](5-set-up-the-relay.md#54-optional-save-your-settings-in-a-local-file), this script sends everything over USB in one go. It asks for your Wi-Fi password on your computer and sends it only to the Indicate.

```powershell
powershell -ExecutionPolicy Bypass -File firmware\tools\indicate-setup.ps1
```

It finds the Indicate's port by itself if only one is plugged in. Otherwise add `-Port COM5` (your port). Add `-WifiOnly` or `-RelayOnly` to do just one half.

## Check before moving on

- [ ] **Menu > Sources** on the Indicate says **Wi-Fi: connected**
- [ ] Pressing **Busy** on the setup page turns the red lamp on
- [ ] Demo screens are gone (the screen shows your real status)

Now unplug it from your computer and plug it into any USB-C phone charger, wherever it's going to live.

## Lock away your ingest key (optional)

The Indicate has a **Secrets** screen (**Menu > Secrets**) that can show your ingest key behind a PIN you choose. That's handy when you set up Power Automate at work without your home computer. Nobody can read the key back out of the Indicate over USB.

Next: [Connect Teams, Outlook, Slack →](8-connect-status-sources.md)
