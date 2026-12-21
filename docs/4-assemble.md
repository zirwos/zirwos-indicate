# Step 4: Put it together

[← Wire the electronics](3-wire-the-electronics.md) · Next: [Set up your relay →](5-set-up-the-relay.md)

![How the parts fit together](../hardware/renders/07-exploded.png)

**You need:** the printed parts, the wired LED chain, the display board with its 12-pin cable, the USB-C socket board, and the screws from [step 1](1-parts-and-tools.md).

**Screws into plastic:** apart from the four display screws, every screw cuts its own thread. Turn it in slowly and stop as soon as it's snug. Over-tightening strips the plastic.

## 1. Front plate: visors and lenses

1. Glue a visor (S3) over each opening on the **front** of the front plate (P5), with the hood at the top. A thin line of CA glue is enough.
2. From **behind**, press the three lenses (S2) into the openings.

## 2. Housing: tripod nut and USB-C socket

1. *(Optional)* Press the 1/4"-20 nut into its pocket in the floor of the housing (P1). This gives you a camera-tripod thread underneath. Three small ribs in the pocket grip the nut so it can't rattle. If it's too tight to push in, put a 1/4"-20 bolt up through the hole from below and tighten it to pull the nut down.
2. Screw the USB-C socket board onto its two posts with **2x M2.5 x 6**, with the socket pointing **down** through the floor. The LED carrier bosses sit in front of the screws, so use a 2 mm ball-end hex driver and tilt it slightly over them. A rib above it takes the force when you plug a cable in.

## 3. LED boards into the carrier

Seat the three LED boards in the black LED carrier (P6): **red at the top, amber in the middle, green at the bottom**. Line each board's solder pads up over the carrier's wire slots. The boards cover the slots completely, so no light leaks into the housing.

## 4. Display into its back cover

1. Plug the 12-pin cable into the display board until it clicks.
2. Lay the board **face down** on a soft cloth.
3. Put the back cover (P3) on the board's four metal standoffs and drive in **4x M2.5 x 6**. Stop when snug: these are small threads.

> Use **6 mm** screws here. A longer screw can reach the back of the screen and crack it.

## 5. Display into the wing

1. Push the board into the wing (P2) from behind, until the glass sits **flush** with the front opening.
2. Lay the 12-pin cable flat behind the board and feed it through the side channel into the hollow part of the wing that slides into the housing.
3. Fit the cover and drive **2x M2.5 x 10 countersunk** screws into the wing. Their heads sit flush with the cover.

## 6. Pick a side for the screen

The wing (with the screen) slides into one side of the housing, and the logo panel (P4) fills the other side.

- **Screen on the right:** use the wing the way it's printed.
- **Screen on the left:** turn the wing upside down. Once the Indicate is running, turn on **Menu > Settings > Rotate screen** (at the bottom of Settings) on the Indicate, or **Rotate screen 180°** on the settings app's **Device** page so the picture and touch are the right way up. This needs firmware 2.2.0 or newer, and is new: it hasn't been tested on a built Indicate yet.

Slide the wing in from the front, pushing the cable through the window in the inner wall. Slide the logo panel into the other side.

## 7. Join the wires

Inside the housing, join the display cable to the USB-C socket and to the LED chain, following the table in [step 3](3-wire-the-electronics.md#connection-list). Twist the white and green USB data wires together. Leave about **40 mm of slack** so nothing pulls when you close it up. Cover every joint in heat-shrink.

Then thread a 2.5 mm cable tie through the small loop on the back wall, just above the USB-C board, and tie the USB-C wires to it. A tug on the cable then pulls on the loop, not on the solder joints. Trim the tail.

![Wires inside the housing](../hardware/renders/06-inside-wiring.png)

## 8. LED carrier into the housing

Screw the carrier into the housing with **4x M2.5 x 10**. Check that no wire is pinched under it.

## 9. Close the front

Hook the front plate's top tongue into the slot under the housing top, swing the plate down, and fit **2x M2 x 6 countersunk** screws from underneath. Their heads sit flush with the base. The front plate also locks the wing and the logo panel in place: its back edges are angled to match the wing, so the wing can't be pulled forward.

## 10. Fit the mount

- **Desk stand:** stick the four rubber feet into the round dimples underneath. Plug the 90° USB-C cable into the Indicate with the cable pointing to the back, feed the plug down through the pocket in the stand and lay the cable in the channel underneath so it leaves at the back. Sit the Indicate in the recess on top and screw it on with **2x M3 x 15** from underneath.
- **Glass clip or cubicle hook:** stick or slip on its TPU pad, then screw it to the boss on top of the Indicate with **1x M3 x 15**.

## First power-on

Plug in a USB-C phone charger. If you haven't put the Indicate software on yet, the screen shows whatever the board came with, or nothing. That's fine: go on to the software steps. If you've already flashed it, you'll see the boot animation and then demo screens until you finish [step 7](7-connect-the-indicate.md).

## Check before moving on

- [ ] The screen glass sits flush with the front of the wing
- [ ] The 12-pin plug is clicked fully into the board
- [ ] Nothing rattles, and no wire is pinched

> **For tinkerers:** the USB-C board's holes are taken from Adafruit's rev B board file (±7.62 mm from the centre, 2.54 mm above the port edge). If Adafruit ships a newer revision, check it against your board.

Next: [Set up your relay →](5-set-up-the-relay.md)
