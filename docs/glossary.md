# Glossary

[← All guides](README.md)

Plain-language meanings of the words used in these guides.

| Word | Meaning |
|---|---|
| <a id="cloudflare-worker"></a>**Cloudflare Worker** | A small program that runs on Cloudflare's servers instead of your computer. Your relay is one. The free plan is plenty. |
| **Relay** | Your own copy of the Worker in [`relay/`](../relay/). Your sources send status to it, and the Indicate asks it for your status. |
| **Durable Object** | Cloudflare's way of giving a Worker a little memory. The relay keeps one per Indicate, holding its latest status. |
| **Source** | Anything that tells the relay your status: your Outlook calendar, Teams, Slack, a script. |
| **Device ID** | The name of your Indicate on the relay, such as `indicate-01`. |
| **Device key** (`zdv_...`) | The Indicate's password for reading its status from the relay. |
| **Ingest key** (`zin_...`) | The password your sources use to send status in. |
| **ADMIN_KEY** | A password only you know, used to create keys for a new Indicate. |
| **Secret** (Cloudflare) | A setting such as a password that Cloudflare stores privately for your Worker, set with `npx wrangler secret put`. |
| **Wrangler** | Cloudflare's command-line tool for deploying Workers. `npm install` installs it in the `relay` folder. |
| **Power Automate** | Microsoft's tool for small automations ("flows") in your work account. It sends your Teams and Outlook status to the relay. |
| **Webhook** | A web address that accepts messages. Knock alerts can go to a Teams, Slack or ntfy webhook. |
| **ntfy** | A free app and service for push notifications to your phone ([ntfy.sh](https://ntfy.sh)). |
| **Firmware** | The program that runs on the display board, in [`firmware/`](../firmware/). |
| **Flashing** | Copying firmware onto the board. |
| **OTA update** | "Over the air": installing new firmware over Wi-Fi instead of USB. |
| **Signing key** (`.pem`) | The private file that proves an update came from you. Keep it backed up and private. |
| **ESP32-S3** | The small computer chip on the display board. It has Wi-Fi and Bluetooth. |
| **LVGL** | The graphics library that draws the Indicate's screens. |
| **WS2812B** | A common type of LED with a tiny controller inside, so many can be chained on one data wire. |
| **DIN / DOUT** | Data in and data out on an LED board. Data flows from DOUT of one board into DIN of the next. |
| **JST SH** | A small 1 mm connector. The display board's 12-pin socket is one. |
| **VBUS** | The 5 V power line from USB. |
| **STL** | A 3D shape file that slicers read. Used for printing. |
| **STEP** | A 3D file with exact geometry. Used to edit the design in CAD programs such as Fusion, FreeCAD or Onshape. |
| **Slicer** | The program that turns an STL into printer instructions, such as Bambu Studio, OrcaSlicer or PrusaSlicer. |
| **PLA / PETG / TPU** | Filament types. PLA is easiest to print, PETG handles heat better, TPU is rubbery. |
| **Self-tapping** | A screw that cuts its own thread in plastic, so no nut or insert is needed. |
| **Sacrificial layer** | A very thin printed layer that bridges a hole so the layer above prints cleanly. You poke it out afterwards. |
