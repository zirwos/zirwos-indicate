# Build guide

This guide covers the parts, printing, wiring and assembly of one Zirwos Indicate. When the hardware is built, go on to [software setup](software-setup.md).

![Exploded view of every printed part](../hardware/renders/07-exploded.png)

## Tools

- A soldering iron, solder and flush cutters
- A small Phillips or hex driver for M2, M2.5 and M3 screws
- A lighter or heat gun for heat-shrink
- A 3D printer with a bed of at least 180 x 180 mm (every part fits a 256 mm Bambu bed in two or three plates)
- Medium CA glue, for the visors

## Parts list

Prices are typical as of late 2026. Buying every pack for the first unit costs about $165. Those packs then cover about 10 units, at about $45 each.

### Electronics

| Part | Qty | Where to buy | About | Notes |
|---|---|---|---|---|
| Waveshare ESP32-S3-Touch-LCD-2.8, **touch version** | 1 | [Waveshare](https://www.waveshare.com/product/esp32-related/displays/esp32-s3-touch-lcd-2.8.htm), Amazon | $26 | Comes with M2.5 standoffs on the back and a 12-pin cable |
| WS2812B 7-LED round board, 23 mm | 3 | Amazon 10-pack, or [Adafruit Jewel 2226](https://www.adafruit.com/product/2226) | $1.20 | The Adafruit Jewel is a drop-in premium option |
| Adafruit USB Type-C breakout (4090) | 1 | [DigiKey](https://www.digikey.com/en/products/detail/adafruit-industries-llc/4090/9951930), Adafruit | $3 | Has the 5.1 k CC resistors, so any charger gives 5 V |
| JST SH 1.0 mm 12-pin single-ended pigtail, 150–200 mm | 1 | Amazon | $1 | Skip it if your board came with its 12-pin cable |
| 330 Ω 1/4 W resistor | 1 | Any kit | | LED data line |
| 28 AWG silicone wire, red, black, yellow | 1 m | Any | $0.30 | LED harness |
| 2 mm heat-shrink | 10 cm | Any | | |
| 5 V / 2 A USB charger and USB-C cable | 1 | Any | | Never power it from a work PC. Use a 90° cable on the desk stand. |

Optional protection at the breakout: a 1.5 A polyfuse in VBUS, a 5 V TVS diode across VBUS and GND, and a 470 µF 10 V capacitor at the red lamp.

### Hardware

| Part | Qty | Used for |
|---|---|---|
| M2.5 x 6 socket-head screw | 4 | Display board to its back cover, into the board's own standoffs. **Must be 6 mm:** a 10 mm screw reaches the back of the LCD. |
| M2.5 x 10 socket or pan-head screw (head 4.5 mm or smaller) | 8 | LED carrier (4), USB-C breakout (2), display back cover into the wing (2) |
| M2 x 5 pan-head self-tapping screw | 2 | Front plate, from underneath |
| M3 x 15 screw | 2–3 | Desk stand (2, from underneath), or the glass clip or cubicle hook (1) |
| 1/4"-20 hex nut | 1 | Optional tripod thread, pressed into the floor |
| Self-adhesive rubber feet, 12.7 x 3.5 mm | 4 | Desk stand |

Every screw except the four display screws cuts its own thread in plastic: M2.5 into 2.1 mm pilots, M3 into 2.6 mm and M2 into 1.7 mm. There are no heat-set inserts, magnets, washers or metal pins.

## Printing

All the files are in [`hardware/print-files/`](../hardware/print-files/). Each one is already turned the way it should sit on the bed, and none of them needs supports.

Suggested settings for a 0.4 mm nozzle: 0.2 mm layers, 3 walls (4 for the housing if you want it stiffer), 5 top and 4 bottom layers, 15% gyroid, X-Y hole compensation 0. Matte PLA works for the shells; the original colour is a dark navy (#0e1f3b). Use PETG if the light will sit in a sunny window.

| File | Part | Qty | Material | On the bed |
|---|---|---|---|---|
| `P1-housing.stl` | Housing | 1 | Matte PLA | On its back |
| `P2-display-wing.stl` | Display wing (slot insert and screen pod in one part) | 1 | Matte PLA | Glass face down |
| `P3-display-back-cover.stl` | Display back cover | 1 | Matte PLA | Outer face down |
| `P4-side-panel-logo.stl` | Blank side panel with the engraved logo | 1 | Matte PLA | Logo face down |
| `P5-front-plate.stl` | Front plate | 1 | Matte PLA | Front face down |
| `P6-led-carrier-black.stl` | LED carrier, one sealed cell per colour | 1 | **Black** PLA (stops light bleeding between colours) | Back face down |
| `S2-lens-x3-white-petg.stl` | Domed lenses | 3 | **White** PETG | Flange down |
| `S3-visor-x3.stl` | Visors | 3 | Matte PLA | Ring down |
| `S5-desk-stand.stl` | Desk stand | 1 | Matte PLA, 5 walls, 40%+ infill for weight | Bottom down |
| `S6-glass-clip-quarter-inch.stl` | Glass panel clip (1/4 in glass) | 1 | PLA or PETG | On its side |
| `S6b-glass-clip-pad-tpu.stl` | Clip pad | 1 | TPU 95A | Flat |
| `S7-cubicle-hook-60mm.stl` | Cubicle wall hook, 60 mm (2⅜ in) panel | 1 | PLA or PETG | On its side |
| `S7-cubicle-hook-3in-76mm.stl` | Cubicle wall hook, 76 mm (3 in) panel | 1 | PLA or PETG | On its side |
| `S7b-cubicle-hook-pad-tpu.stl` or `S7b-cubicle-hook-pad-3in-tpu.stl` | Hook pad, matching your hook | 1 | TPU 95A | Flat |

Print only the mount you need: S5, S6 and S6b, or one S7 hook and its S7b pad. Measure your cubicle wall at the top: the 60 mm hook fits 58–60 mm walls and the 3 in hook fits 74–76 mm walls (the TPU pad takes up about 1 mm). For another thickness, edit the `S7-cubicle-hook` STEP: the gap is the distance from the inner face of the short leg to the pad. The parts take about 200 g of filament in total.

What's left is short bridges: screw-hole roofs, the tops of the side slots, and a 10 mm bridge over the cable channel in P2. Every ledge inside the housing is angled at 45°. The display back cover has two 0.2 mm sacrificial layers over each counterbore, so the screw seats print flat. Clear them with a screwdriver tip.

## Wiring

![Wiring diagram](../hardware/wiring/wiring.png)

Everything meets at the Waveshare board's 12-pin connector. 5 V and GND fan out from the USB-C breakout, one pair to the board and one to the LED chain, so LED current never runs through the board.

| From | Wire | To | Notes |
|---|---|---|---|
| Breakout GND | black | 12-pin pin 1 (GND) | |
| Breakout VBUS | red | 12-pin pin 2 (VBUS) | 5 V into the board |
| Breakout D- | white | 12-pin pin 3 (D-, GPIO19) | Twist D+ and D- together |
| Breakout D+ | green | 12-pin pin 4 (D+, GPIO20) | The board's native USB, for flashing and USB setup through the bottom port |
| Breakout VBUS, second wire | red | 5 V on the red, amber and green boards | One bus behind the carrier, a short stub to each board |
| Breakout GND, second wire | black | GND on the red, amber and green boards | Same |
| 12-pin pin 11 (GPIO18) | yellow, through 330 Ω | Red board DIN | Resistor near the board end, in heat-shrink |
| Red board DOUT | yellow | Amber board DIN | |
| Amber board DOUT | yellow | Green board DIN | LEDs 0–6 red, 7–13 amber, 14–20 green |

Cut back and insulate the unused pigtail leads (pins 5–10 and 12). Check the 12-pin numbering against Waveshare's pinout before you solder.

The 21 LEDs draw about 1.2 A at full white. The firmware caps them at 40% (about 0.5 A), so a 2 A charger covers the whole unit. Don't raise `LED_CAP` in `config.h` on USB power.

## Assembly

1. **Visors.** Glue a visor over each opening on the front of the front plate (P5), hood on top. Press the three lenses (S2) in from behind.
2. **Housing.** Press the 1/4"-20 nut into its pocket in the floor if you want the tripod thread. Screw the USB-C breakout onto its two posts with 2x M2.5 x 10, port pointing down through the floor. A rib above it takes the force when you plug a cable in.
3. **LED harness.** Solder the 5 V bus, GND bus and data chain to the three LED boards as in the table, leaving enough lead to reach the breakout. Seat the boards in the LED carrier (P6) with their solder pads over the carrier's wire slots. The boards cover the slots completely, so no light leaks into the housing.
4. **Display.** Plug the 12-pin cable into the board. Lay the board face down on a soft cloth, put the back cover (P3) on its four metal standoffs and drive 4x M2.5 x 6 until snug. They are small threads, so don't crank them.
5. **Into the wing.** Push the board into the wing's pod (P2) from behind until the glass sits flush in the front opening. Lay the cable flat behind the board and feed it through the side channel into the hollow insert. Fit the cover and drive 2x M2.5 x 10 into the pod.
6. **Pick a side.** For the screen on the right, use the wing as printed. For the screen on the left, turn it upside down, then turn on **Rotate screen 180°** in the Indicate's Settings (see the [README](../README.md)). Slide the wing's insert into that side's slot from the front, pushing the cable through the window in the inner wall. Slide the logo panel (P4) into the other side.
7. **Wiring.** Join the display cable to the breakout and to the resistor and data wire. Twist D+ and D- together. Leave about 40 mm of slack.
8. **LED carrier.** Screw the carrier into the housing with 4x M2.5 x 10.
9. **Front plate.** Hook the plate's top tongue into the slot under the housing top, swing it down and fit 2x M2 x 5 from underneath. The plate also locks the wing and the panel in place.
10. **Mount.** For the desk stand, stick the four rubber feet on and fit 2x M3 x 15 from underneath. For the glass clip or cubicle hook, fit its TPU pad and screw it to the boss in the top with 1x M3 x 15.

Then plug in a USB-C charger. A fresh board shows the boot animation and demo screens until you set it up; see [software setup](software-setup.md).

## Check on your first build

- **Display fit.** The glass should sit flush with the front of the pod. The cover bosses set the depth, and the glass takes no screw load.
- **12-pin cable.** The plug should click into the board's connector.
- **USB-C breakout holes.** They are taken from Adafruit's rev B board file: ±7.62 mm from the centre, 2.54 mm above the port edge. Check your board if Adafruit ships a newer revision.

## Hardware source files

STEP files for every printed part, and an assembly with the wiring and simple models of the purchased parts, are in [`hardware/cad/`](../hardware/cad/). The Waveshare board model is not included because it is Waveshare's file; download it from Waveshare's product page if you need it.
