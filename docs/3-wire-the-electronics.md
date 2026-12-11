# Step 3: Wire the electronics

[← Print the parts](2-print-the-parts.md) · Next: [Put it together →](4-assemble.md)

There are only three things to connect: the **display board**, the **USB-C power socket**, and the **three LED boards**.

![Wiring diagram](../hardware/wiring/wiring.png)

## The idea in plain words

- **Power (red = 5 V, black = ground)** comes in at the USB-C socket and splits two ways: one pair to the display board, one pair to the LEDs. That way the LED current never flows through the display board.
- **USB data (white and green)** goes from the socket to the display board, so you can update the board through the socket on the bottom.
- **LED data (yellow)** comes from the display board, goes through a 330 Ω resistor, then hops from the red lamp to the amber lamp to the green lamp.

## Connection list

Everything on the display side meets at the board's 12-pin cable.

| From | Wire | To | Notes |
|---|---|---|---|
| USB-C socket **GND** | black | 12-pin **pin 1** (GND) | |
| USB-C socket **VBUS** | red | 12-pin **pin 2** (VBUS) | 5 V into the board |
| USB-C socket **D-** | white | 12-pin **pin 3** (D-, GPIO19) | Twist white and green together |
| USB-C socket **D+** | green | 12-pin **pin 4** (D+, GPIO20) | Lets you flash the board through the bottom socket |
| USB-C socket **VBUS**, second wire | red | **5V** pad on the red, amber and green LED boards | One wire running behind the carrier, with a short branch to each board |
| USB-C socket **GND**, second wire | black | **GND** pad on the red, amber and green LED boards | Same |
| 12-pin **pin 11** (GPIO18) | yellow, through the **330 Ω resistor** | Red LED board **DIN** | Put the resistor near the display-board end, inside heat-shrink |
| Red LED board **DOUT** | yellow | Amber LED board **DIN** | |
| Amber LED board **DOUT** | yellow | Green LED board **DIN** | |

The unused 12-pin wires (pins 5 to 10 and 12): cut them short and cover the ends with heat-shrink so they can't touch anything.

> **Check pin 1 before you solder.** Cable colours vary between sellers. Hold the cable against the connector and check the numbering against [Waveshare's pinout](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8) for your board.

## Order of work

1. **LED chain first, on the bench.** Lay the three LED boards in a row: red at the top, amber in the middle, green at the bottom. Solder the yellow data hops (DOUT to the next DIN), then the red 5 V wire and black GND wire past all three. Leave about 15 cm of lead at the top for reaching the USB-C socket.
2. **Resistor.** Solder the 330 Ω resistor between the yellow wire from 12-pin pin 11 and the red board's DIN. Slide heat-shrink over it and shrink it.
3. **The rest waits for assembly.** The display and USB-C socket get joined inside the housing in [step 4](4-assemble.md), because the cable has to pass through the housing wall first.

**DIN and DOUT matter.** Data only flows one way. On each LED board, the wire coming *in* goes to **DIN** (data in), and the wire going on to the next board leaves from **DOUT** (data out).

## Power, and why there's a limit

The 21 LEDs could draw about 1.2 A at full white. The firmware caps them at 40% (about 0.5 A), so a normal 2 A phone charger runs everything. Don't raise `LED_CAP` in `firmware/zirwos_indicate/config.h` while running on USB power.

## Check before moving on

- [ ] Each LED board: 5V, GND and DIN connected; DOUT goes to the next board (the green board's DOUT stays empty)
- [ ] The resistor is in the yellow line between the display cable and the red board, and is covered
- [ ] No bare copper can touch another joint

Next: [Put it together →](4-assemble.md)
