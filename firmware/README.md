# Football EPTS Pod: Rev D firmware (ESP32-S3-WROOM-1-N16R8)

For `../board/football-epts-pod.kicad_pcb` (BQ25628 charger, microSD, USB-C on the short end).

**Never run on real hardware.** It compiles for the ESP32-S3 with ESP-IDF v5.5.7, and its calibration, GPS-message and
file-format code passes tests against a simulated pod (`sh test_host/run.sh`). Sensor, card, GPS, USB and
charging behaviour all still need checking on the first boards. This branch prepares that first session; see `BRINGUP.md`.

## How the pod behaves
| Situation | What it does | Lights |
|---|---|---|
| Press SW1, no USB | Records until SW1 is held 3 s or the cell falls to 3.2 V. Keeps recording if the battery cannot be read | Red flashes every 2 s, or blinks slowly if a motion sensor failed or the battery cannot be read for 5 s. Blue flashes every 2 s with a heart-rate strap connected. Green blinks steadily while waiting, then flashes every 2 s once GPS has been good for 10 s: start the session then |
| Card missing, full or failed | Does not record; switches off after 2 min | Blue blinks fast |
| USB-C plugged in | Closes the recording, charges, card appears as a USB drive | Blue on. Red blinks slowly if a motion sensor failed |
| USB-C unplugged | Switches off | |

## Recording
Files are `EPTS/S00001.EPT`, `S00002.EPT`... Existing files are never overwritten, and the card is never formatted or
cleaned by the pod. Use a FAT32 card of 8 to 32 GB (larger cards usually come as exFAT, which is not enabled).

| Source | Rate |
|---|---|
| BMI323 accelerometer ±16 g and gyro ±2000 dps | 400 Hz |
| H3LIS331DL high-g ±200 g | 1000 Hz |
| LIS2MDL magnetometer | 100 Hz |
| MAX-M10S GPS + Galileo: position, speed, HDOP, VDOP | 10 Hz |
| MAX-M10S signal strength of each satellite, noise and interference | 1 Hz |
| MAX-M10S time pulse, used to line the recording up with GPS time | 1 Hz |

About 16 kB/s, or roughly 115 MB for 2 hours and 455 MB for 8 hours. Recording needs at least 600 MB free on the card. Data is flushed about every 2 s. Stopping also writes the motion frames and high-g samples that had not yet filled a group. Raw sensor values are stored
together with the calibration, so a bad calibration can be corrected later.

Convert to CSV on a computer (Python 3, nothing to install):

    python3 tools/ept_convert.py S00001.EPT

This also checks every GPS sample. `gnss.csv` keeps the raw values and adds `reject` (why a sample must not be used),
`speed_clean_mps` and `accel_mps2`. `quality.json` gives a verdict (good, check, do not use) with the reasons, plus distance,
top speed, sprints and accelerations from checked data only. The limits are at the top of the converter; the reasons for them are in
`../documents/DATA-QUALITY.md`.

For a FIFA performance test, this also writes the required position and speed file:

    python3 tools/ept_convert.py --fifa SYSTEMNAME PLAYERID S00001.EPT

## Calibration
Plug in USB-C and open the pod's serial port at any speed (Mac: `screen /dev/cu.usbmodem* 115200`). Finish each command
with Enter. A refused step says why and changes nothing.

Pod axes, looking at the LED face: **+X** right, **+Y** towards the LED end (away from USB-C), **+Z** out of the face.

1. `CAL GYRO`: pod still on a table, about 5 s; do not touch the table. The rotation sensor first corrects its own scale, then
   its zero error is measured. `CAL STATUS` shows the correction in percent; the pod reloads it at every start.
2. `CAL ACCEL_FACE 0` to `CAL ACCEL_FACE 5`: pod still with this axis pointing **up**: 0 = +X, 1 = -X, 2 = +Y, 3 = -Y,
   4 = +Z, 5 = -Z. Use a square block or jig.
3. `CAL ACCEL_SOLVE`: also calibrates the high-g sensor.
4. `CAL MAG_START`, turn the pod slowly through every direction for 20 to 60 s away from metal, `CAL MAG_STOP`.
   Charging pauses during the sweep.
5. `CAL STATUS`, `CAL LIVE` (level and still should read about 0, 0, 1 g), then `CAL SAVE`.

`CAL HIGHG_ZERO` repeats only the high-g offset. `CAL RESET` clears everything (then `CAL SAVE` to keep that).

## Heart-rate strap (optional)
Works with any Bluetooth LE strap that uses the standard Heart Rate Service, such as the Polar H9 or H10. Pair once per pod:

1. Wear the strap with damp electrodes. Keep it disconnected from phones and watches.
2. Plug in the pod, open its serial port as above and send `HR SCAN`. Wait 10 s for the list.
3. Send `HR PAIR 1` (or the number of your strap; Polar shows the ID printed on the strap).

`HR STATUS` shows the paired strap and `HR FORGET` removes it. While recording, a blue flash every 2 s means heart rate is
arriving. Readings are stored on the pod's microSD card and exported to `heart.csv`: heart rate, skin contact and the time
between beats. Nothing is sent live. With no strap paired, Bluetooth stays off.
A strap that changes its Bluetooth address for privacy cannot be paired permanently.
Not yet tested with a real strap: check pairing, dropouts while running, lost motion samples and battery life on the first pod.

## Charging
480 mA, roughly 90-100 minutes for the 600 mAh 402560 cell. The cell must be rated for 1C charging; do not go above 600 mA.

## Battery life
Target: 8 hours of recording. The processor runs at 80 MHz and the lights only flash to save power. Not measured yet: check
it on the first real pod by recording from a full charge until it switches off.

## Build
    . $IDF_PATH/export.sh
    idf.py set-target esp32s3
    idf.py build
    idf.py -p /dev/cu.usbmodem* flash

A blank board accepts this directly over USB-C. To update a working pod, send `BOOTLOADER` on its serial port first.

Backup if that fails: with the lid off, USB unplugged and the pod off, bridge the `IO0` and `GND` test pads (LED side, beside U12
and LED1), plug in USB-C, then remove the bridge. The pod is then ready for `idf.py flash`.
