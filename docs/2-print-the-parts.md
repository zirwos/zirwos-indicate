# Step 2: Print the parts

[← Parts and tools](1-parts-and-tools.md) · Next: [Wire the electronics →](3-wire-the-electronics.md)

![Exploded view of every printed part](../hardware/renders/07-exploded.png)

All the print files are in [`hardware/print-files/`](../hardware/print-files/):

- **`1-body/`**: print **everything** in this folder.
- **`2-mounts/`**: print **one** folder, for how you'll use it.

Every file is already turned the right way up for the bed, and **nothing needs supports**. The file name tells you the material: `-PLA`, `-BLACK-PLA`, `-WHITE-PETG` or `-TPU`.

## Slicer settings

These work for a 0.4 mm nozzle on any common printer:

| Setting | Value |
|---|---|
| Layer height | 0.2 mm |
| Walls | 3 (4 for the housing if you want it stiffer) |
| Top / bottom layers | 5 / 4 |
| Infill | 15% gyroid |
| X-Y hole compensation | 0 |
| Supports | **Off** |

## 1-body: print all of these

| File | What it is | Material | Goes on the bed |
|---|---|---|---|
| `P1-housing-PLA.stl` | The main body | Matte PLA | On its back |
| `P2-display-wing-PLA.stl` | Holds the screen beside the lights | Matte PLA | Glass face down |
| `P3-display-back-cover-PLA.stl` | Closes the back of the screen | Matte PLA | Outer face down |
| `P4-side-panel-logo-PLA.stl` | Fills the side without the screen, with the engraved logo | Matte PLA | Logo face down |
| `P5-front-plate-PLA.stl` | The front, with the three lamp openings | Matte PLA | Front face down |
| `P6-led-carrier-BLACK-PLA.stl` | Holds the three LED boards, one sealed cell each | **Black** PLA | Back face down |
| `S2-lenses-set-of-3-WHITE-PETG.stl` | The three domed lenses (all three are in this one file) | **White** PETG | Flange down |
| `S3-visor-print-3-PLA.stl` | One visor (the hood over a lamp). **Print it 3 times.** | Matte PLA | Ring down |

## 2-mounts: print one folder

| Folder | Use it for | Notes |
|---|---|---|
| `desk-stand/` | Standing on a desk | Use 5 walls and 40% infill or more, so it's heavy and stable |
| `glass-clip-quarter-inch/` | Clipping onto a 1/4 in (6 mm) glass panel | The clip in PLA or PETG, the pad in TPU. Print the clip on its side. |
| `cubicle-hook-60mm/` | Hanging over a cubicle wall 58 to 60 mm thick | Same as above |
| `cubicle-hook-76mm-3in/` | Hanging over a 3 in cubicle wall (74 to 76 mm thick) | Same as above |

**Which cubicle hook?** Measure the thickness of your cubicle wall at the very top, where the hook sits. The TPU pad takes up about 1 mm. If neither size fits, open the matching `S7-cubicle-hook` STEP file in [`hardware/cad/parts/`](../hardware/cad/parts/) and change the gap (the distance from the inside of the short leg to the pad).

![The 3 in cubicle hook over a 3 in wall](../hardware/renders/08-cubicle-hook-3in-wall.png)

The TPU pads are optional but stop the mount scratching or sliding.

## Good to know

- **Short bridges are normal.** The roofs of screw holes, the tops of the side slots, and a 10 mm bridge over the cable channel in the display wing print in mid-air. Every ledge inside the housing is angled at 45° so it prints cleanly.
- **The display back cover has thin "sacrificial" layers** (0.2 mm) over each screw hole, so the screw seats print flat. Poke through them with a small screwdriver before assembly.
- **PLA or PETG?** PLA is easiest. Use PETG for the body if the light will sit in a sunny window.

## Check before moving on

- [ ] 8 different body parts, and 3 visors
- [ ] One complete mount (and its TPU pad if it has one)
- [ ] Screw holes are open, and the back cover's thin layers are cleared

Next: [Wire the electronics →](3-wire-the-electronics.md)
