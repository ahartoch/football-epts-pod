# Bring-up order

This is the order for the unfinished Rev D pod. Firmware changes on this branch only prepare the first engineering boards. They do not make the pod ready to order, seal, or wear.

## Done in the firmware before a first board

- Stopping a recording writes the BMI323 frames still in the FIFO and the high-g samples that had not yet filled a group of 20.
- The MAX-M10S time pulse is set to 1 Hz on GPS time, with no pulse before the receiver has GPS time. Position stays at 10 Hz. The converter uses the 1 Hz pulse to line the file up with GPS time.
- Low battery uses the MAX17048 cell voltage. The charger VSYS reading is the fallback. With neither reading for five seconds the pod keeps recording and blinks red slowly.
- The LIS2MDL is read only when it has a new sample, and that read no longer shares the 1 kHz high-g task.
- A failed first USB reading is retried, so a plugged-in board is less likely to start recording by mistake.
- `RESET_N` is left undriven; the GPS receiver pulls it up itself.
- Magnetometer calibration refuses a sweep with fewer than 1,800 samples (about 18 s), so the 20 s on-screen instruction is enough.
- During recording, a slow red blink means a motion sensor failed or the battery cannot be read. The healthy sensors are still recorded.

- The GPS receiver's motion model and smoothing are set explicitly, and signal strength, interference and receiver version are recorded.
- The green light waits for 10 s of good GPS.
- `CAL GYRO` runs the BMI323's own sensitivity calibration before measuring the zero error. Check on the first board: it finishes, repeats
  within about 0.4 %, survives a power cycle, and ten full turns against a fixed edge read 3600 degrees within about 1 %. If the turns get
  worse, the sign of the correction is being read wrongly.

These changes have not been run on a real board. Computer tests cover calibration, the GPS messages, and the file format only.

## Still required, in order

1. Close the case and the pocket. The USB-C nose no longer overlaps the top shell. The pass mark is the FIFA Basic impact test with the manufacturer pocket, not a plastic-strain percentage.
2. Freeze a 4-layer stackup with the fabricator. Then retune the GNSS and USB track widths, add an ESP32 antenna keepout, and tune the patch antenna in the housing with a VNA.
3. Select a 402560 cell that is written as 1C, confirm the USB-C gasket and the seal parts, and redraw the USB plug to the v11 case.
4. Build a few boards for engineering only. Flash this firmware. Measure the sensors, 10 Hz GPS while worn, the card, USB, charging, runtime, and the boot straps.
   Confirm that all 10 positions a second still arrive with the signal messages on, then do the accuracy tests in `../documents/DATA-QUALITY.md`, part 5.
5. After those files are clean, do the drop, dunk, charge-heat, and the FIFA Basic impact test with the pocket in `case/pocket.py`. Coaching software comes after that.

Do not treat a passed computer test, or a clean KiCad rule check, as any of the steps above.
