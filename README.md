# Football EPTS pod

An open design for a small wearable pod that records a football (soccer) player's movement: GPS + Galileo with HDOP/VDOP, motion sensors, high-impact sensor, compass, and an optional Bluetooth heart-rate strap. It stores everything on a microSD card and uses one USB-C port for charging and data.

**Status: unfinished prototype design, published 30 December 2026. Do not order or build it for players as it is.**
- No pod has been built. The firmware has only been tested on a computer.
- The case has **not** passed its simulated hammer test. Local permanent stretch at 8 kN is 5.2, 5.8 and 6.8 % on three fine meshes (`simulation/X22.log`, `X18.log`, `X17.log`); the project's own limit is under 6 % on all of them. A swollen battery stays about 0.2 mm clear of the board at that load. Board flex is still too high (about 3,050 millionths at 6.5 kN, guideline about 2,000). That work is still open.
- It has **no FIFA approval or certification**, and no real drop, water or battery safety test has been done.
- It is not a medical device.

| Folder | Contents |
|---|---|
| `board` | KiCad board and schematic (Rev D; also as `football-epts-pod-schematic.pdf`), full parts list, and `manufacturing`: a build package for any assembler |
| `case` | Case model (build123d Python, v11 draft), STEP and STL |
| `firmware` | ESP32-S3 firmware (ESP-IDF), computer tests, data converter |
| `simulation` | Strength and heat simulation scripts and results |
| `documents` | What the pod records, and 72 coaching metrics it could support |

## Use and credit
Free to use, change, share and sell, **as long as you give credit** (Creative Commons Attribution 4.0, see `LICENSE`). Please use:

> Football EPTS pod by ahartoch, https://github.com/ahartoch/football-epts-pod, CC BY 4.0

Also say if you changed anything. Everything is provided as is, without any warranty. Product and company names belong to their owners, who are not connected with this project.
