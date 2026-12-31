# Design audit: case v12 draft and board Rev D

**Branch:** `reference-design-audit` (from `main` at `30806e0`)
**Date:** 31 December 2026. Corrected the same day after each claim was checked against the books, the STEP file, the board file, the simulation logs and the firmware.
**Status:** E1 is done on the board and M8 is done (31 December 2026). M7 and the weak corner are addressed in case draft v13. M6 and E2 are updated with new calculations. No other finding has been applied. Nothing here has been tested on hardware.

## Sources, and what they support

| Source | Used for | Limit |
|---|---|---|
| Malloy, *Plastic Part Design for Injection Molding* | Prototype versus moulded parts (p. 290, p. 313) | The PDF in the folder is **sample chapter 5 only**. It has no draft, rib, boss or minimum-wall rules |
| Serksnis, *Designing Electronic Product Enclosures* | Uniform walls, draft, ribs, weld lines (section 4.6); face seals (section 7.6) | General advice. No O-ring fill limit was found |
| Ott, *Electromagnetic Compatibility Engineering* | Clocks (16.1.4), return paths (16.3), ESD (chapter 15) | |

Numbers marked **[rule of thumb]** are common practice, not taken from these books. Confirm them with the moulder, or the screw or cord maker.

---

## 1. Case v12

### Checked and good
- 15 of 15 solids are valid.
- No unwanted overlaps. The cord overlaps the shells by 31.8 mm³ (top) and 0.8 mm³ (bottom), which is the intended squeeze. Battery to bottom shell is 0.007 mm³, a nominal touch.
- The top shell touches the main board area with no overlap; the load webs are meant to press there. The 0.079 mm gap is only at the USB tongue.

### Findings

| # | Area | Measured | Action |
|---|---|---|---|
| **M1** | Seal groove fill | 0.8 mm cord in a 1.10 x 0.60 mm groove, R0.3: 81 % full, 25 % squeeze. With a 0.88 mm cord: 98 %. If the groove is also 0.05 mm undersize both ways: about 113 %, so the case could not close | Redesign with the cord maker's tolerances, then do a water test. See the options below |
| **M2** | Seal groove lips | Outer lip 0.55 mm all round. Inner lip about 2.1 mm along most of the sides, where the v12 belts back it, and 0.55 mm at the ends | Ask the moulder whether 0.55 mm will fill. Moving the groove inward would thicken the outer lip, but the 2.2 mm top wall must still cover the cord |
| **M3** | Screw posts | 3.8 mm outside, 1.70 mm hole, M2 screw (1.9 x screw size; 2.0 to 2.5 is usual **[rule of thumb]**) | **Do not enlarge the two USB-end posts to 4.2 mm:** they are 0.05 mm from the battery space and would enter it by about 0.15 mm. The two ESP32-end posts have 1.5 mm left at 4.2 mm. Confirm hole size with the screw maker |
| **M4** | Moulding | No draft. Thick haunches | Before tooling, not now: add draft (1.0 to 1.5 degrees **[rule of thumb]**; Serksnis gives no number) and core out thick areas |
| **M5** | Test samples | Machined or printed parts lack moulded fibre direction and weld lines (Malloy p. 290) | Use them for fit, water and early pressure checks. Run the final FIFA Basic test on moulded parts |
| **M6** | Board bending | 99 % level 3,230 to 3,240 millionths at 6.5 kN on all three meshes; local peaks 7,901 to 8,416. Strain at each part is in the table below | Capacitors are less exposed than the board-wide figure suggests. **Main concern now: solder joints of the larger battery-side chips, and resistor `R8`.** Check them on the first boards after a load test |
| **M7** | Swollen battery | v12: 1.55 mm gap; 1.49 to 1.52 mm lost at 8 kN, **0.03 to 0.06 mm left** | **Improved in draft v13:** 1.85 mm gap, 1.56 to 1.58 mm lost, **0.27 to 0.29 mm left**. Static load only |
| **M8** | Simulation evidence | **Done:** v12 has three meshes (Z22, Z18, Z17) and its peak plastic strain does not settle | **Weak corner fixed in draft v13:** 5.9, 6.0 and 5.9 % at 8 kN on the same three mesh sizes |

Three meshes of the exported v12 shape (static load, not the FIFA impact):

| Mesh | Peak plastic strain, 6.5 kN | Peak, 8 kN | Shell above 6 % at 8 kN | Rear left corner, 8 kN | Battery gap lost, 8 kN |
|---|---|---|---|---|---|
| 2.1 mm (Z22) | 3.6 % | 6.1 % | 0.03 mm³ | 5.3 % | 1.49 mm |
| 1.8 mm (Z18) | 4.1 % | 14.2 % (see note) | 0.002 mm³ | 5.8 % | 1.51 mm |
| 1.7 mm (Z17) | 5.2 % | 8.5 % | 0.20 mm³ | 8.5 % | 1.52 mm |

- The 14.2 % is one sliver element of under 0.001 mm³ at (-14.0, -9.2, 17.1). Treat it as a mesh fault, not a weak area.
- The rear left corner, near (-15.6, 23.6, 13.3), rises with each finer mesh. This is where the left rear rib ends on the board edge (z = 13.0), and v11 had a hot spot there too, so the v12 corner brace is not the cause. This is the real weak spot to fix.
- The brace ends beside the rear screw posts, near (13.9, 29.2, 13.7), are a smaller spot: 5.1, 6.2 and 6.5 %.
- 6 % is only a project marker, not a FIFA limit.

Draft v13 (`current/case/v13.py`, settings in `cfg13`) is v12 with 0.3 mm more height (20.6 mm), the left rear rib lifted 0.7 mm off the board, and sloped brace ends:

| Mesh | Peak plastic strain, 6.5 kN | Peak, 8 kN | Shell above 6 % at 8 kN | Battery gap lost, 8 kN | Gap left |
|---|---|---|---|---|---|
| 2.1 mm | 3.7 % | 5.9 % | under 0.001 mm³ | 1.56 mm | 0.29 mm |
| 1.8 mm | 3.8 % | 6.0 % | under 0.001 mm³ | 1.57 mm | 0.28 mm |
| 1.7 mm | 3.8 % | 5.9 % | under 0.001 mm³ | 1.58 mm | 0.27 mm |

Board bending is not improved: the 99 % level is 3,258 to 3,289 millionths at 6.5 kN, against 3,228 to 3,240 for v12. `R8` drops to 3,124 to 3,262. The seal groove (M1), lips (M2) and screw posts (M3) are the same as v12. The pocket is redrawn for 20.6 mm.

Board strain at the parts in v12, 6.5 kN, range over the three meshes (millionths, at the board surface; along the part for two-pad parts, larger of the two directions for chips):

| Part | Strain | Note |
|---|---|---|
| `C33` 100 nF | 1,706 to 1,727 | Highest capacitor. Flexible-end type |
| `C38` 10 uF | 1,336 to 1,377 | Highest standard capacitor |
| `C43` 10 uF | 1,080 to 1,234 (squeezed) | Standard type |
| Battery-side capacitors | 578 or less | They lie along the pod |
| `R8` 10k | 3,484 to 3,563 | Highest of all parts |
| `U10`, `J2`, `D2`, `U2`, `U4`, `U3`, `U9` | 2,106 to 2,634 | Battery side; `U4` is the ESP32 and `U9` the GPS module |

The model has a bare board with no parts or solder on it, so these are for comparing parts, not for predicting cracks.

Groove options for M1, by calculation only:

| Groove (mm) | Fill, 0.80 cord | Fill, 0.88 cord | Squeeze, 0.80 cord | Squeeze, 0.72 cord |
|---|---|---|---|---|
| 1.10 x 0.60 (now) | 81 % | 98 % | 25 % | 17 % |
| 1.20 x 0.60 | 74 % | 89 % | 25 % | 17 % |
| 1.20 x 0.65 | 68 % | 82 % | 19 % | 10 % |

1.20 x 0.60 still passes 85 % **[rule of thumb]** with a thick cord. 1.20 x 0.65 does not, but squeezes a thin cord very little. A tighter cord tolerance may be the better answer.

---

## 2. Board Rev D

### Checked and good
- The ground layer has no signal tracks. 209 vias, 74 of them ground.
- USB ESD chip D1 is well placed: its pads are about 2.2 mm from the USB connector pads. (9.75 mm is centre to centre.)
- Short switching loops and wide inductor-to-antenna and inductor-to-compass spacing were reported in the first version. Those distances were not rechecked.

### Findings

| # | Area | Measured | Action |
|---|---|---|---|
| **E1** | GPS input `GNSS_RF_IN` | 8.19 mm, 0.35 mm wide, one layer change at (17.65, 67.30). The nearest ground vias were 2.63 and 2.90 mm away | **Done:** three ground vias added 1.1 mm away. 0 rule errors, package rebuilt |
| **E2** | 50 ohm width | No stackup is chosen, so 0.35 mm is unconfirmed. By calculation, 0.35 mm gives 50 to 52 ohm with 0.2 mm to the next copper layer | **Ask the fab for about 0.2 mm** between each outer layer and the copper next to it, and to confirm the width. Low risk: see below |
| **E3** | Cuts in the 3.3 V layer | 92 track pieces run in this layer. Bottom-layer tracks use it as their return path. No copper directly beneath: `USB_D-` 18.3 of 28.7 mm on outer layers, `USB_D+` 4.7 of 25.3, `SD_CLK` 4.4 of 12.0, `IMU_SPI_SCK` 2.8 of 12.4 (small parts of these are via clearances) | Rev E: move tracks out of this layer where possible |
| **E4** | USB pair | Three layers. Total copper 41.0 and 45.1 mm, which includes the links between duplicate connector pads, so 4.1 mm is not the true path difference | No effect expected at 12 Mbit/s. Rev E: keep over ground, or add a capacitor beside each layer change (Ott 16.3.3) |
| **E5** | SD card clock | 12.0 mm, no series resistor. Firmware already uses the 20 MHz default and does not set drive strength | Optional: try lower drive strength on the first board. Rev E: about 33 ohm at the ESP32 (Ott 16.1.4, clocks of 20 MHz and above) |
| **E6** | Motion sensor clock | 12.4 mm at 8 MHz, below Ott's 20 MHz guideline. But 197 x 8 MHz = 1,576 MHz, close to GPS L1 at 1,575.42 MHz | The effect may be tiny. On the first board, compare GPS signal strength with this clock off, at 8 MHz and at 10 MHz |

GPS track at 0.35 mm, by calculation (FR4 4.1 to 4.5, 35 um copper, no solder mask; loss assumes 50 ohm at both ends and only the 8.19 mm track):

| Gap to next copper | Impedance | Width for 50 ohm | Loss from mismatch |
|---|---|---|---|
| 0.08 mm | 27 to 28 ohm | 0.12 to 0.13 mm | 0.4 dB |
| 0.10 mm | 32 to 33 ohm | 0.16 to 0.17 mm | 0.2 dB |
| 0.15 mm | 42 to 43 ohm | 0.25 to 0.27 mm | 0.03 dB |
| 0.20 mm | 50 to 52 ohm | 0.34 to 0.37 mm | about 0 dB |
| 0.25 mm | 56 to 59 ohm | 0.44 to 0.47 mm | 0.02 dB |

USB pair, by 2D field calculation (0.15 mm tracks, FR4 4.3, no solder mask): the tracks run more than 1 mm apart for most of their length, so they act as two separate tracks. That gives about 146 ohm between them with a 0.2 mm gap to the next copper, not 90 ohm. No track width would make this routing a 90 ohm pair. At 12 Mbit/s and 41 to 45 mm this should not matter (see E4), so the 90 ohm request was removed from the build package. A Rev E with fast USB would need the pair rerouted.

---

## 3. Order of work

1. **Before ordering boards:** E2 (E1 is done).
2. **Before the next case prototype:** M1 and M2, on draft v13 (M7 and M8 are addressed there). Then load-test boards for M6.
3. **On the first board:** E5 and E6 measurements.
4. **Rev E:** E3, E4 and the clock resistor.
5. **Before tooling:** M3 and M4. Then M5, the FIFA test on moulded parts.

## 4. Corrected from the first version

- Moulding limits were credited to Malloy, and an 85 % fill limit to Serksnis. Neither is in the PDFs we have.
- Y17 was cited as a v12 hotspot. Its shell volume (22,111 mm³) matches v11, not v12 (21,789 mm³).
- "Up to 30 dB" was applied to tracks changing layers. Ott gives 28 to 32 dB (p. 630) for capacitors across split planes, at 300 MHz.
- Withdrawn: 4.2 mm for all screw posts, moving D1, the 20 MHz cap as a new action, and 1.20 x 0.60 mm as a full groove fix.
