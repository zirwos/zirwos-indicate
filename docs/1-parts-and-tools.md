# Step 1: Get the parts and tools

[← All guides](README.md) · Next: [Print the parts →](2-print-the-parts.md)

Everything here is easy to find on Amazon or at the big electronics shops. Prices are typical for late 2026 in US dollars.

**Cost in short:** about **$165** for the first unit, because screws, LEDs and wire come in packs. Those packs cover about 10 units, so each one after the first costs about **$45**.

## Electronics

| ✓ | Part | Qty | Where to buy | About | Notes |
|---|---|---|---|---|---|
| ☐ | **Waveshare ESP32-S3-Touch-LCD-2.8**, the **touch** version | 1 | [Waveshare](https://www.waveshare.com/product/esp32-related/displays/esp32-s3-touch-lcd-2.8.htm) or Amazon | $26 | The brain and the screen in one. Comes with four metal standoffs on the back and a 12-pin cable. Make sure the listing says **Touch**. |
| ☐ | WS2812B round LED board, **7 LEDs, 23 mm** across | 3 | Amazon (search "WS2812B 7 bit round ring 23mm", usually a 10-pack) or [Adafruit Jewel 2226](https://www.adafruit.com/product/2226) | $1.20 each | One per lamp. The Adafruit Jewel is a premium drop-in. |
| ☐ | Adafruit USB Type-C breakout board, **product 4090** | 1 | [DigiKey](https://www.digikey.com/en/products/detail/adafruit-industries-llc/4090/9951930) or [Adafruit](https://www.adafruit.com/product/4090) | $3 | The power socket. It has the resistors that make any USB-C charger give 5 V. Use this exact board: its screw holes are built into the housing. |
| ☐ | JST SH 1.0 mm, 12-pin, single-ended cable, 150 to 200 mm | 1 | Amazon | $1 | **Skip it** if your display board came with its 12-pin cable. |
| ☐ | 330 Ω resistor, 1/4 W | 1 | Any resistor kit | | Protects the LED data line |
| ☐ | 28 AWG silicone wire in red, black and yellow | about 1 m | Amazon | $0.30 | Silicone wire is soft and easy to route |
| ☐ | 2 mm heat-shrink tube | about 10 cm | Amazon | | Covers the resistor and joints |
| ☐ | 5 V / 2 A USB wall charger and a USB-C cable | 1 | Any | | Any phone charger works. **Never power it from a work computer.** **On the desk stand you need a cable with a 90° (right-angle) USB-C plug**: the plug turns inside the stand and the cable leaves out of the back. Get the kind where the cable leaves from the **flat side** of the plug (often sold as "up/down angle"), with a plug body no wider than 13 mm. |

**Optional extra protection** at the USB-C breakout: a 1.5 A resettable fuse (polyfuse) in the 5 V line, a 5 V TVS diode across 5 V and ground, and a 470 µF 10 V capacitor at the red lamp. The Indicate works without them.

## Screws and small hardware

The easiest way is one **M2 / M2.5 / M3 socket-head screw assortment** and one small **countersunk (flat-head) assortment** from Amazon, plus the few items below.

| ✓ | Part | Qty | What it holds |
|---|---|---|---|
| ☐ | M2.5 x **6** mm screw | 6 | The display board to its back cover (4), into the board's own standoffs. **Must be 6 mm:** a longer screw can crack the screen. USB-C board (2): a longer screw comes out of the back. |
| ☐ | M2.5 x 10 mm socket-head screw (head 4.5 mm or smaller) | 4 | LED carrier |
| ☐ | M2.5 x 10 mm **countersunk** (flat-head) screw | 2 | Display back cover. The heads sit flush with the back. |
| ☐ | M2 x 6 mm **countersunk** (flat-head) screw | 2 | Front plate, from underneath. The heads sit flush with the base. |
| ☐ | Cable tie, 2.5 mm wide, about 100 mm long | 1 | Holds the USB-C wires to the back wall so a tug never reaches the solder joints |
| ☐ | M3 x 15 mm screw | 2 or 3 | Desk stand (2), or the glass clip or cubicle hook (1) |
| ☐ | 1/4"-20 hex nut (the camera-tripod size) | 1 | Optional: makes a tripod thread in the base |
| ☐ | Self-adhesive rubber feet, about 12.7 x 3.5 mm | 4 | Desk stand |

Apart from the four display screws, every screw cuts its own thread into the plastic. There are **no heat-set inserts, magnets, washers or metal pins** to buy.

## Filament

| Filament | Used for | How much (estimate) |
|---|---|---|
| Matte PLA in your main colour (the original is dark navy, #0e1f3b) | The body, wing, panels, visors and mount | About 150 g, plus about 75 g if you print the desk stand |
| **Black** PLA | The LED carrier. Black stops the colours bleeding into each other. | About 10 g |
| **White** PETG | The three lenses. White diffuses the LEDs into an even glow. | About 20 g |
| TPU 95A (optional) | The soft pad on the glass clip or cubicle hook | Under 1 g |

Use PETG for the body instead of PLA if the light will sit in a sunny window, because PLA softens in heat.

## Tools

| ✓ | Tool | Why |
|---|---|---|
| ☐ | 3D printer, bed at least 180 x 180 mm | Every part fits a Bambu Lab bed in two or three plates |
| ☐ | Soldering iron and solder | About 15 joints on the LED boards and wires |
| ☐ | Flush cutters and wire strippers | Wires |
| ☐ | Small hex key or Phillips driver for M2, M2.5 and M3 | Screws |
| ☐ | Lighter or heat gun | Heat-shrink |
| ☐ | Medium CA glue (super glue) | Visors |
| ☐ | A computer with Chrome or Edge and a USB-C data cable | Software setup (a home computer, not your work one) |

## Before you start

- Check that the display board says **Touch** and that the 12-pin cable is in the box.
- Check that the LED boards have **7 LEDs** and are **23 mm** across. Bigger rings won't fit the carrier.

Next: [Print the parts →](2-print-the-parts.md)
