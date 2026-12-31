# Football EPTS pod

An open design for a small wearable pod that records a football (soccer) player's movement: GPS + Galileo with HDOP/VDOP, motion sensors, high-impact sensor, compass, and an optional Bluetooth heart-rate strap. It stores everything on a microSD card and uses one USB-C port for charging and data.

**Status: unfinished prototype design, published 30 December 2026. Do not order or build it for players as it is.**
- No pod has been built. The firmware has only been tested on a computer. The first-board firmware fixes are in `firmware/BRINGUP.md`; the case, stackup, cell and seal work is still open.
- The case pass mark is the FIFA Basic impact manual, in `case/FIFA-impact.md`. The earlier 6 % plastic-strain screen is not a pass mark.
- The sample for that test is the pod plus its pocket: `case/v13.py` and `case/pocket.py`. The pocket pad is 52.0 × 89.6 × 6.0 mm. That assembly has **not** been through the accredited impact test, and it is not FIFA approved.
- It has **no FIFA approval or certification**, and no real drop, water or battery safety test has been done.
- It is not a medical device.

| Folder | Contents |
|---|---|
| `board` | KiCad board and schematic (Rev D; also as `football-epts-pod-schematic.pdf`), full parts list, `manufacturing`: a build package for any assembler, and `optional-jlcpcb`: parts and placement files for JLCPCB only |
| `case` | Case drafts, manufacturer pocket, and FIFA impact notes |
| `firmware` | ESP32-S3 firmware (ESP-IDF), computer tests, data converter |
| `simulation` | Strength and heat simulation scripts and results |
| `documents` | What the pod records, and 72 coaching metrics it could support |

## Use and credit
Free to use, change, share and sell, **as long as you give credit** (Creative Commons Attribution 4.0, see `LICENSE`). Please use:

> Football EPTS pod by ahartoch, https://github.com/ahartoch/football-epts-pod, CC BY 4.0

Also say if you changed anything. Everything is provided as is, without any warranty. Product and company names belong to their owners, who are not connected with this project.
