# What the pod records, and what it tells you about the player

One charge (8 hours, estimated until tested) gives about 455 MB of raw data. The pod sits on the upper back, between the shoulder blades.

**Status:** the pod and its converter deliver the measurements in part 1. Distance, top speed, sprints and accelerations are now worked out for each session (`quality.json`). The other player insights in part 2 are not built yet: they need analysis software that turns these files into results.

## 1. Every measurement

### GPS + Galileo receiver (MAX-M10S), 10 times a second: `gnss.csv`
| Data | Column | What it is for |
|---|---|---|
| UTC date and time | `utc` | Lines up players, video and match events |
| Latitude, longitude | `lat`, `lon` | Position on the pitch |
| Height above sea level | `height_m` | Pitch slope; too coarse for jump height |
| Speed over ground | `speed_mps` | Speed zones, sprints, distance |
| Direction of travel | `heading_deg` | Turns and running direction |
| Velocity north, east, down | `vel_n`, `vel_e`, `vel_d` | Acceleration and smoother paths |
| Fix type, satellites used | `fix`, `satellites` | Rejects bad data |
| Estimated position, height and speed error | `h_acc_m`, `v_acc_m`, `speed_acc_mps` | How far to trust each point |
| HDOP, VDOP, PDOP | `hdop`, `vdop`, `pdop` | Satellite geometry: lower is better |
| Checked speed and acceleration, reason for rejecting | `speed_clean_mps`, `accel_mps2`, `reject` | Use these for metrics, not the raw speed |

Kept in the raw file but not exported to CSV: time and heading accuracy, height above the ellipsoid, time/north/east/geometric DOP, and the GPS second pulse used for timing.

### Motion sensor (BMI323), 400 times a second: `imu.csv`
| Data | Column | What it is for |
|---|---|---|
| Acceleration, 3 directions, ±16 g | `ax_g`, `ay_g`, `az_g` | Body load, steps, jumps, landings, contacts |
| Rotation speed, 3 directions, ±2000 deg/s | `gx_dps`, `gy_dps`, `gz_dps` | Turns, trunk lean, twisting |
| Sensor temperature | `temp_c` | Correcting sensor drift. It is not body temperature |

### High-impact sensor (H3LIS331DL), 1000 times a second: `highg.csv`
| Data | Column | What it is for |
|---|---|---|
| Acceleration, 3 directions, ±200 g | `ax_g`, `ay_g`, `az_g` | Peak size of collisions and falls that go beyond 16 g |

### Compass (LIS2MDL), 100 times a second: `mag.csv`
| Data | Column | What it is for |
|---|---|---|
| Magnetic field, 3 directions | `mx_mG`, `my_mG`, `mz_mG` | Which way the player faces, combined with the motion sensor |

### Heart-rate strap (optional, Bluetooth), about once a second: `heart.csv`
| Data | Column | What it is for |
|---|---|---|
| Heart rate | `heart_rate_bpm` | Effort zones, recovery, internal load |
| Skin contact | `skin_contact` | Rejects bad readings (not every strap sends it) |
| Time between beats | `beat_intervals_ms` | Recovery and heart-rate variability, best measured at rest |

Built into the firmware but not yet tested with a real strap.

### Pod health, once a second: `status.csv`
Battery voltage, lost motion samples, missed high-impact samples, dropped records, sensor errors and damaged GPS messages. These show whether a session is complete.

## 2. Player insights
Confidence: **High** = direct and well established. **Medium** = useful, but settings matter and it should be checked against a reference. **Needs proof** = possible, but must be validated on our pod before showing it to a coach.

| Insight | Sensors | How it helps | Confidence |
|---|---|---|---|
| Total distance, distance per minute | GPS | Training volume and match intensity | High |
| Distance and time in speed zones (FIFA bands: 0-5, 5-10, 10-15, 15-20, 20-25, over 25 km/h) | GPS | Shows how hard the running was | High |
| Top speed, number and length of sprints, recovery between them | GPS | Speed development; sudden drops can flag fatigue | High |
| Heat map, average position, territory covered | GPS | Tactical role and discipline (needs the pitch corners recorded) | High |
| Accelerations and decelerations | GPS + motion | Braking and pushing effort that distance alone misses | Medium |
| Hardest 1, 3, 5 and 10 minute periods | GPS + motion | Designing drills that match real match demands | Medium |
| Body load index | Motion | Total mechanical work, including jumps and contacts. Compare a player with themselves, not with others | Medium |
| Metabolic power, energy estimate | GPS | Rough energy cost of stop-start running | Medium |
| Changes of direction, turn angle and side | GPS + rotation + compass | Agility; left/right turning preference | Medium |
| Jumps, count and estimated height | Motion | Aerial work and leg freshness | Medium |
| Collisions and falls: count, peak g, direction | High-impact + motion | Physical contact exposure. **Not** a concussion test | Medium |
| Steps, cadence, estimated stride length | Motion + GPS | Running style; changes when tired | Medium |
| Fatigue in a match: speed, load and efforts by 5 or 15 minutes | All | Substitution and conditioning decisions | Medium |
| Weekly load, compared with the player's own normal | All | Planning recovery. It does not predict injuries by itself | Medium |
| Return-to-play comparison with the player's own healthy baseline | All | Objective progress after injury, alongside medical staff | Medium |
| Team shape, spacing, distance between players | GPS of several pods | Tactical review after the match | Medium |
| Time standing, walking, jogging, running | GPS + motion | Work and rest pattern | High |
| Trunk lean and posture in sprints and braking | Rotation + motion | Technique and fatigue signs | Needs proof |
| Left/right step imbalance | Motion | Possible sign of a problem; the upper back is far from the feet | Needs proof |
| Goalkeeper dives: count, side, recovery time | Motion + rotation | Low priority. One published check of a commercial detector found 91% false positives | Needs proof |
| Heart-rate zones, time above 85% of maximum, recovery after efforts | Strap | How hard the body worked, beside how much the player ran | High, if the strap signal holds |
| Passes, shots, headers | Motion + high-impact | Not reliable from the back. A foot sensor or video is the right tool | Needs proof |

## 2b. Minimum set: what commercial systems already report
We should match these first. The pod records the data for all of them; only distance, top speed, sprints and accelerations are calculated so far.

| Metric | Default to start from (adjustable) | Reported by |
|---|---|---|
| Total distance, distance per minute | - | PlayerData, STATSports, Catapult, WIMU |
| Top speed | m/s and km/h | PlayerData, STATSports |
| High-speed running distance | Over 19.8 km/h | STATSports, Catapult, WIMU |
| Sprints: count, distance, length | STATSports event default: over 19.8 km/h for at least 1 s. Many clubs use about 25 km/h | All |
| Accelerations and decelerations | Over 3 m/s2 | All |
| High metabolic load distance and efforts | Over 25.5 W/kg | STATSports, Catapult studies, WIMU |
| Body load (PlayerLoad, Dynamic Stress Load) | Our own formula: brand formulas are not interchangeable | Catapult, STATSports, WIMU |
| Impacts | Over 5 g | Catapult PLAYERTEK, STATSports |
| High-intensity bursts | 3 or more efforts, 20 s or less apart | STATSports |
| Heat map | - | PlayerData |
| Session compared with a match (%) | Player's own match average | Catapult PLAYERTEK |
| Jumps | Validate first | Catapult, WIMU |
| Heart rate | Strap | WIMU and others with an external strap |

FIFA's May 2025 manual rates position and speed in the bands 0-5, 5-10, 10-15, 15-20, 20-25 and over 25 km/h. It also evaluates acceleration, load index, and ball and kick metrics. A back-worn pod is not suited to ball and kick metrics.

Sources: [STATSports event metrics](https://statsports.com/article/sonra-metric-event-exports-applications-and-visualisations), [Catapult PLAYERTEK metrics](https://www.catapult.com/blog/understanding-playertek-team-metrics), [PlayerData](https://playerdata.com/en-gb/soccer), [WIMU FAQ](https://www.hudl.com/products/wimu/faq), [HMLD in professional football](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC9504445/).

## 3. What the pod cannot measure
Heart rate without a paired strap, breathing, sleep, hydration, body temperature, ball position, or anything live during the match.

## 4. Check data quality first
- The converter now rejects poor GPS samples and gives each session a verdict. The rules, limits and sources are in `DATA-QUALITY.md`.
- The raw speed comes straight from the receiver; use the checked speed instead of dividing distance by time.
- FIFA's body-load check uses motion between 0.5 and 20 Hz, so 400 samples a second is ample.
- Calibrate each pod, and always give a player the same pod.

Sources: FIFA EPTS Test Manual, May 2025 (speed bands, load index); [PlayerLoad reliability in football](https://researchonline.ljmu.ac.uk/id/eprint/4246/); [review of accelerometer load metrics](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC12833393/); [validity of tracking systems for team sport](https://www.frontiersin.org/articles/10.3389/fspor.2023.1266522/full).
