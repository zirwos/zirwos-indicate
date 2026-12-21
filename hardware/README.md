# Hardware

Everything you need to print and build the body of the Indicate.

**Just want to build one?** Follow the guides from [step 1](../docs/1-parts-and-tools.md). You only need the `print-files` folder.

| Folder | What's inside |
|---|---|
| [`print-files/0-fit-test/`](print-files/0-fit-test/) | Optional: three small slices to check the slide-in fit on your printer before the big prints |
| [`print-files/1-body/`](print-files/1-body/) | Print **all** of these. Already turned the right way up, no supports. |
| [`print-files/2-mounts/`](print-files/2-mounts/) | Print **one** folder: desk stand, glass clip, or a cubicle hook (60 mm or 3 in wall) |
| [`cad/parts/`](cad/parts/) | A STEP file of each printed part, to change the design in any CAD program |
| [`cad/zirwos-indicate-assembly.step`](cad/) | The whole thing assembled (screen on the right), with wiring and simple models of the LEDs, USB-C board, screws and nut |
| [`renders/`](renders/) | Pictures of the finished design |
| [`wiring/`](wiring/) | The wiring diagram (SVG and PNG) |
| [`branding/`](branding/) | The engraved logo, 34.5 x 3.8 mm SVG. It's a trademark; see [TRADEMARKS.md](../TRADEMARKS.md). |

## Part codes

Each file starts with a code, so you can match STL, STEP and the guides. The end of each print file's name is the material.

| Code | Part | Code | Part |
|---|---|---|---|
| P1 | Housing (the main body) | S2 | Lenses (3 in one file) |
| P2 | Display wing | S3 | Visor (print 3) |
| P3 | Display back cover | S5 | Desk stand |
| P4 | Side panel with the logo | S6, S6b | Glass clip and its TPU pad |
| P5 | Front plate | S7, S7b | Cubicle hook and its TPU pad |
| P6 | LED carrier (black) | T1 to T3 | Fit-test slices of P1, P2 and P5 |

The display board (Waveshare ESP32-S3-Touch-LCD-2.8) isn't modelled here because it's Waveshare's file. Get its STEP file and drawings from [Waveshare's wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8).

## Key dimensions

| | |
|---|---|
| Body | 56 W x 45 D x 152 H mm (68 mm deep before the screen was fixed open; see [the comparison](renders/10-depth-before-after-side.png)) |
| Width with the screen | 116 mm |
| Height on the desk stand | 168 mm |
| Desk stand | 96 W x 64 D x 16 H mm. The body sits in a 0.8 mm recess on top; the cable leaves through a channel underneath, out of the back ([top](renders/11-desk-stand-top.png), [underside](renders/12-desk-stand-underside.png)) |
| Display window | 51 x 73.4 mm. The glass is held from behind and takes no screw load. |
| Cubicle hooks | Fit 60 mm and 76.2 mm (3 in) walls, with 0.6 mm of clearance once the TPU pad is fitted |

![The 3 in cubicle hook over a 3 in wall](renders/08-cubicle-hook-3in-wall.png)

## Design notes

How it holds together, and the numbers behind the fits. Useful if you change a part.

| | |
|---|---|
| Slide-in fits | 0.2 mm a side between the wing or logo panel and the housing slots. The 45° rails sit in grooves with 0.55 mm of room. |
| Wing and panel, front to back | The front plate's back edges have a 1.2 mm 45° chamfer in the slot zone. The wing has a matching 45° face 0.1 mm away, so it can move about 0.15 mm forward before the plate stops it, along its full height. The logo panel stops 0.1 mm behind the plate. Nothing in the wing needs a screw. |
| Front plate | Hooked under the housing top by a 24 mm tongue, and held at the bottom by 2x M2 x 6 countersunk screws. The 90° countersinks seat each head across the whole 2.2 mm floor (the old counterbores left only 0.5 mm under the head), and each screw has 3.7 mm of thread in the plate boss. |
| Screw pilots (self-tapping into plastic) | M2: 1.7 mm. M2.5: 2.1 mm. M3: 2.6 mm. Thread in the plastic: LED carrier 8 mm, USB-C board 4.3 mm, desk stand 9 mm, display cover 8.8 mm. |
| Tripod nut | 11.4 mm across flats, with 3 crush ribs of 0.3 mm on alternate flats, so a 7/16 in nut presses in and stays. |
| Strain relief | A loop for a 2.5 mm cable tie on the back wall, 30 mm up, just above the USB-C board. A rib above the board takes the force of plugging in. |
| Printing | Every part prints without supports. The longest bridges are the 24.8 mm tongue slot under the housing top and the 14 mm cable channel in the stand. Every other down-facing surface is 45° or steeper. |
| Heat | Normal use draws about 2 W: the display board plus one lamp at the 40% power cap. Spread over the body, that warms it by roughly 5 to 10 °C, well below where PLA softens (about 55 °C). Use PETG for a sunny window. |

![Underneath: countersunk front plate screws, USB-C and tripod thread](renders/13-underside-screws.png)

## Changing the design

Import the STEP files into Fusion, FreeCAD, Onshape or any CAD program. If you change a part, please include the new STEP file with the STL when you share it, and say what printer you tested it on.

Licensed under CC BY-SA 4.0 ([LICENSE](LICENSE)).
