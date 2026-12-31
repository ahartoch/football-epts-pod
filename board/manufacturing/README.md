# Build package for any PCB assembler, Rev D

**Not released for production.** Use it for quotes and design review only. No board has been built yet.

| File | Use |
|---|---|
| `gerbers.zip` | Gerber X2 and drill files |
| `board-ODB++.zip` or `board-IPC-2581.xml` | The same board in one file, if you prefer it |
| `netlist-IPC-D-356.d356` | Electrical test of the bare boards |
| `assembly-BOM.csv` | 43 lines, 81 parts, each with maker and maker part number |
| `pick-and-place.csv` | Part positions in mm, KiCad rotation convention |
| `assembly-drawing-top.pdf`, `assembly-drawing-bottom.pdf` | Pads and part names, enlarged (not to scale); the bottom is shown as seen from below |

## Bare board
| Item | Requirement |
|---|---|
| Size | 31.0 x 61.4 mm, including the 25 mm wide USB tongue |
| Layers, thickness | 4 layers, 1.2 mm +/- 0.1 finished (needed by the USB-C connector) |
| Material, finish | FR4, ENIG |
| Tracks | 0.15 mm minimum |
| Vias | 0.5 mm pad, 0.3 mm hole, through only, tented. No filled or capped vias |
| 50 ohm nets | `GNSS_RF_IN`, `GNSS_ANT_FEED` (0.35 mm wide) |
| USB data | `USB_D+`, `USB_D-` (0.15 mm wide): **no impedance control.** USB runs at 12 Mbit/s and the tracks are not routed as a coupled pair |
| Stackup | **Propose yours, with about 0.2 mm between each outer layer and the copper layer next to it.** By our calculation the 0.35 mm tracks are then 50 to 52 ohm. Send the thicknesses, the dielectric constant and your own width for 50 ohm; do not change any track without approval |

## Assembly
- Parts are on both sides. `C31` and `C32` stay empty.
- Buy from any authorised distributor. No distributor codes are required.
- Ask before using any alternate part.
- Send your placement preview with pin 1 marked for approval: rotation conventions differ between machines.
- Follow the moisture and reflow limits of the module and sensor makers.
- The battery, USB gasket and case are not part of board assembly.

## Please quote
Bare boards, parts, assembly, stencil, X-ray of the parts with hidden pads, and electrical test, for 5, 50 and 500 units.
