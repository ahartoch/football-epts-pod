# Making the pod's numbers trustworthy

How commercial systems treat GPS and motion data, what our pod now does, and what still has to be proven.
**Status (31 Dec 2026):** the GPS rules are built and pass computer tests with made-up faults. Nothing has run on a real pod. Every limit is a starting point.

## 1. What others do

| Topic | What we found | Source |
|---|---|---|
| Speed | Commercial units take speed from the satellite Doppler shift, not from position change | Malone 2017 |
| Smoothing | Catapult's older software used a median filter, the newer one an exponential filter. FIFA applies a 2nd-order Butterworth low-pass at 1 Hz to every provider's speed, and calls 1 Hz the best cut-off for position, speed and acceleration | Varley study; FIFA manual 3.1, 5.1 |
| Minimum duration | Changing it by 0.1 s substantially changes the number of sprints and accelerations. STATSports' default sprint is over 19.8 km/h for 1 s | Varley study; STATSports |
| End of an effort | Ending it on one sample below the limit splits one effort into several. Ending an acceleration when it falls to 0 fixed this for minimum durations of 0.3 s and longer | Varley study |
| Signal quality | HDOP under 1 is ideal; under 6 satellites tends to mean weaker data. There is **no agreed cut-off**. Exclude poor files and say how much was removed | Malone 2017 |
| Quality shown to the user | Catapult exports signal strength ("GNSS quality"), HDOP and satellites for each sample | Catapult support |
| Warm-up | Units stood outside for 15 min (Apex and Vector tests) or 30 min (Varley study) before use | Beato 2018; Catapult; Varley study |
| Software updates | One update left distance almost unchanged but cut acceleration counts sharply. Units of the same model differed by 1 % for top speed and up to 56 % for hard braking counts | Buchheit 2014 |
| Accuracy to aim for | STATSports Apex 10 Hz: distance 1-2.3 % off, top speed 2.4 % off a radar gun | Beato 2018 |
| Contacts | In rugby league, dropping contacts that were short (under 1 s) or light raised accuracy to 92.7 % | 2017 Catapult S5 study, abstract only |

No maker we checked publishes its full filter settings. We publish ours, so a coach can see why a number changed.

## 2. Ways false data gets in, and what stops it

| Fault | What a coach would wrongly see | What stops it now |
|---|---|---|
| GPS noise while standing | Our simulation: 200-900 m an hour that never happened | Speed is set to 0 when the motion sensor says the body is at rest |
| Noise in speed | Up to hundreds of false accelerations an hour (simulated, no minimum duration) | 1 Hz filter plus 0.5 s minimum: none in the same simulation |
| One or two wild samples | False top speed or sprint | Rejected: over 12 m/s, or 1.5 m/s away from the samples around it |
| Weak signal, stands, few satellites | Wrong distance and speed | Rejected: under 6 satellites, HDOP over 2, position error over 5 m or speed error over 1 m/s |
| Speed while the body is still | False running | Rejected: over 2 m/s with the body at rest |
| Lost signal | Invented running across the gap | Gaps to 0.5 s are bridged; longer gaps stay empty and no effort is counted across them |
| Recording started too early | Poor first minutes | The green light now waits for 10 s of good GPS, not just a first fix |
| GPS and motion out of step | Wrong link between speed and impacts | GPS samples now sit at the moment measured, not when the message arrived (tens of ms later) |
| Receiver smoothing hidden inside the chip | Late or flattened sprints | Motion model fixed to "portable"; standstill hold and speed smoothing explicitly off |
| Radio interference | Unexplained bad data | Interference and signal strength recorded each second |
| Sensor at its limit | Impact shown too small | Counted and reported |
| Poor calibration | Wrong body load | At rest the sensor must read 1 g within 3 % |

Raw values are always kept, so better limits can be applied to old recordings.

## 3. Verdict for each session: `quality.json`

- **good:** at least 98 % usable GPS after the first good fix, no gap over 5 s, no interference.
- **check:** at least 90 % usable. Look at the reasons before using the numbers.
- **do not use:** less than that.

It also lists the reasons, limits used, pod and receiver firmware, median satellites, HDOP and signal strength, plus distance, top speed, sprints, accelerations and decelerations from checked data only.

## 4. What to report, and how far to trust it

| Group | Metrics | Rule |
|---|---|---|
| Report first | Distance, distance per minute, speed bands, top speed, high-speed distance, sprints (over 7 m/s for 1 s) | Checked GPS only |
| Report with care | Accelerations and decelerations (over 3 m/s2 for 0.5 s) | Always show the rule. Never compare with another brand |
| Same player only | Body load (0.5-20 Hz, as FIFA does), steps, impacts | Same pod, same tight vest, same position |
| Hold back until proven | Jumps, collisions, turns, left/right balance, dives, trunk lean, metabolic power | Needs video or a reference system first |

Rules for motion metrics still to be built:
- Never turn motion-sensor acceleration into running speed; it drifts within seconds.
- Use the +/-16 g sensor for body load. Use the 200 g sensor only for peaks beyond 16 g, and only when both sensors see the event.
- A loose vest makes false impacts. No filter fully removes that.

## 5. What must be proven on the first pods

1. **Still:** pod on open ground for 1 hour. Distance must be about 0; the speed noise sets the real limits.
2. **Known distance:** 400 m track lap and a 20 m shuttle, 10 times each. Aim for 2.5 % or better.
3. **Top speed:** 30-40 m sprints against a radar gun or timing gates. Aim for 2.5 % or better.
4. **Counted efforts:** a drill with a known number of sprints and stops, filmed. Count misses and false alarms.
5. **Two pods on one player:** the difference is the smallest change worth showing a coach.
6. **Near stands or buildings:** check that bad data is rejected and that the verdict says so.
7. **Receiver settings on real hardware:** 10 positions a second are kept with the new signal messages on.

The pod has not been compared with a commercial unit. Wearing both at once is useful, but the other unit is not the truth.

## 6. What each motion sensor delivers

Typical datasheet values for the settings our firmware uses. They have not been measured on our board.

| | Acceleration (`BMI323`) | Rotation (`BMI323`) | High impact (`H3LIS331DL`) | Compass (`LIS2MDL`) |
|---|---|---|---|---|
| Our range | ±16 g | ±2000 °/s | ±200 g | ±49 gauss (fixed) |
| Samples per second | 400 | 400 | 1000 | 100 |
| Fastest movement captured | 198 Hz | 190 Hz | 780 Hz (see below) | 25 Hz |
| Smallest step | 0.0005 g | 0.06 °/s | 0.098 g | 1.5 mG |
| Noise | about 0.003 g* | about 0.1 °/s* | about 0.4 g* | 3 mG |
| Zero error before calibration | ±0.05 g | ±1 °/s | ±1 g* | ±60 mG |
| Scale error | ±0.5 % | ±3 %, or ±0.7 % after self-calibration | not given | up to ±7 % |

*Noise is our calculation from the datasheet noise density and our settings. For the high-impact sensor, noise and zero error are only
specified in its ±100 g range.

- **Rotation:** 3 % is about 11° in a full turn; 0.7 % is about 2.5°. `CAL GYRO` runs the chip's self-calibration, and `quality.json` lists
  the correction as `gyro_gain_percent` (chip axes, already included in the data).
- **High impact:** at 1000 samples a second, only movement up to 500 Hz can be told apart; anything faster shows up as a false slower one.
  Linearity is specified only from -70 to +70 g. Use it to find and rank impacts, not as an exact peak force.
- **Compass:** steel, goalposts and phones disturb it far more than its own noise does.

## 7. Known limits of these rules

- A wrong speed lasting over about 0.3 s while the player really is moving can still get through if the receiver reports small errors.
- The filter lowers short acceleration peaks (7.3 to 5.8 m/s2 in one simulated sprint). Counts were right; peak values read low.
- Changing any limit changes the counts. Reprocess the whole season with one set, never a mix.

## Sources
- FIFA EPTS Test Manual, May 2025 (3.1, 3.3, 5.1, 5.2)
- [Malone 2017, GPS devices in sport](https://hira.hope.ac.uk/id/eprint/1739/1/Updated%20Version%20-%20HIRA.pdf)
- [Varley study: effort detection, filters and minimum duration](https://hira.hope.ac.uk/1821/1/HIRA%20Submission.pdf) (accepted manuscript)
- [Beato 2018, STATSports Apex](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC6161633/)
- [Buchheit 2014, accelerations with GPS](https://pubmed.ncbi.nlm.nih.gov/23916989/) (abstract)
- [Catapult: positional quality](https://support.catapultsports.com/hc/en-us/articles/360001473096-How-to-Detect-Positional-Quality) (search extract; the page blocked reading) and [Catapult Vector data integrity](https://support.catapultsports.com/hc/en-us/article_attachments/360002703476) (maker's own tests)
- [STATSports sprint definition](https://elitesupport.statsports.com/hc/en-us/articles/13326663967005-Sprints-Sprint-Distance) (search extract)
- [Rugby league collision detection](https://research.usc.edu.au/esploro/outputs/journalArticle/Wearable-microtechnology-can-accurately-identify-collision/99488908602621) (search extract)
- u-blox [M10 interface description](https://cdn.sparkfun.com/assets/f/1/2/9/e/u-blox-M10-SPG-5.10_InterfaceDescription_UBX-21035062.pdf) and [SAM-M10Q manual](https://content.u-blox.com/sites/default/files/documents/SAM-M10Q_IntegrationManual_UBX-22020019.pdf) (motion models; same M10 chip family)
- Sensor datasheets: [BMI323](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmi323-ds000.pdf) (self-calibration: 5.13), [H3LIS331DL](https://www.st.com/resource/en/datasheet/h3lis331dl.pdf), [LIS2MDL](https://www.st.com/resource/en/datasheet/lis2mdl.pdf) (bandwidth and noise: Table 9)

The simulated figures are our own, with made-up random noise. Items without a source are our choices.
