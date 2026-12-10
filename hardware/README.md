# Hardware

| Folder | What it holds |
|---|---|
| `print-files/` | STL files, already oriented for printing. See the [build guide](../docs/build-guide.md#printing) for materials and settings. |
| `cad/parts/` | A STEP file for each printed part, to edit in any CAD program |
| `cad/zirwos-indicate-assembly.step` | The full assembly with the screen on the right, including wiring and simple models of the LEDs, the USB-C breakout, screws and the nut |
| `renders/` | Pictures of the finished design |
| `wiring/` | Wiring diagram (SVG and PNG) |
| `branding/` | The engraved logo as an SVG (34.5 x 3.8 mm). This is a trademark; see [TRADEMARKS.md](../TRADEMARKS.md). |

The display board (Waveshare ESP32-S3-Touch-LCD-2.8) is not modelled here. Waveshare publishes its STEP file and drawings on the [product page](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8).

Key dimensions:

- Body: 56 W x 68 D x 152 H mm.
- Width with the screen: 116 mm.
- Height on the desk stand: 182 mm.
- Display window: 51 x 73.4 mm. The glass is clamped from behind and takes no screw load.
- Cubicle hooks: S7 fits a 60 mm wall and S7 3 in fits a 76.2 mm (3 in) wall, with 0.6 mm of clearance once the TPU pad is fitted.

![The 3 in cubicle hook over a 3 in wall](renders/08-cubicle-hook-3in-wall.png)

Licensed under CC BY-SA 4.0 ([LICENSE](LICENSE)).