# Player metrics catalogue for sports science and strength & conditioning

Baseline: Yoomedoo Stats Hub, viewed 30 December 2026. Our pod adds motion, impact, compass and heart-rate data, so the list goes further.

**Yoomedoo** column: Yes = shown there today. Part = a simpler version. No = not seen in the pages viewed.
**Confidence**: High = direct and well established. Medium = useful, settings matter. Test = must be proven on our pod first.
Every threshold is a starting point and must be adjustable. **The pod records the data. Only distance, top speed, sprints, accelerations and the data quality verdict are calculated so far (`DATA-QUALITY.md`).**

## 1. Volume and speed (GPS)

| #  | Metric                          | Start with                                                  | How the coach uses it                               | Yoomedoo            | Confidence |
| -- | ------------------------------- | ----------------------------------------------------------- | --------------------------------------------------- | ------------------- | ---------- |
| 1  | Playing time, by period         | From session periods                                        | Fair comparison between starters and substitutes    | Yes                 | High       |
| 2  | Total distance                  | m                                                           | Session volume; weekly planning                     | Yes                 | High       |
| 3  | Distance per minute             | m/min                                                       | Session intensity; compare drills with matches      | Part (5 min blocks) | High       |
| 4  | Average speed                   | m/s or km/h                                                 | Simple overall intensity                            | Yes                 | High       |
| 5  | Top speed                       | m/s or km/h                                                 | Speed development and readiness                     | Yes                 | High       |
| 6  | Top speed as % of personal best | %                                                           | Checks the player really reached near-maximal speed | No                  | High       |
| 7  | Distance in speed bands         | 0-2, 2-4, 4-5.5, 5.5-7, over 7 m/s (Yoomedoo) or FIFA bands | Energy system targeted; position profile            | Yes                 | High       |
| 8  | Speed bands set to each player  | % of own top speed                                          | Fair load for slower and faster players             | No                  | Medium     |
| 9  | High-speed distance             | Over 5.5 m/s (19.8 km/h)                                    | Key weekly dose; return-to-play steps               | Yes                 | High       |
| 10 | Very-high-speed distance        | Over 7 m/s (25.2 km/h)                                      | Hamstring exposure                                  | Yes                 | High       |
| 11 | Walking, jogging, running time  | From speed bands                                            | Work-to-rest ratio                                  | Part                | High       |

## 2. Sprints (GPS + motion)

| #  | Metric                                           | Start with                            | How the coach uses it                                  | Yoomedoo | Confidence |
| -- | ------------------------------------------------ | ------------------------------------- | ------------------------------------------------------ | -------- | ---------- |
| 12 | Sprint count                                     | Over 7 and 8 m/s, at least 1 s        | Speed exposure per week                                | Yes      | High       |
| 13 | Each sprint: time, distance, duration, top speed | As above                              | Match sprint profile by position                       | Yes      | High       |
| 14 | Recovery between sprints                         | s                                     | Design repeated-sprint drills                          | No       | High       |
| 15 | Repeated-sprint bouts                            | 3 or more sprints, 20 s or less apart | Repeated-sprint ability                                | No       | Medium     |
| 16 | Sprint drop-off                                  | Last vs first sprints                 | Fatigue during the match                               | No       | Medium     |
| 17 | Straight or curved sprint                        | Path radius                           | Position-specific speed work                           | No       | Medium     |
| 18 | Acceleration-speed profile                       | Best efforts over several sessions    | Shows if a player needs acceleration or top-speed work | No       | Medium     |
| 19 | Days since a near-maximal sprint                 | Over 90 % of best                     | Avoids long gaps without sprinting                     | No       | High       |

## 3. Accelerations and braking (GPS + motion)

| #  | Metric                              | Start with                            | How the coach uses it                            | Yoomedoo | Confidence |
| -- | ----------------------------------- | ------------------------------------- | ------------------------------------------------ | -------- | ---------- |
| 20 | Acceleration count                  | Over 2, 3, 4, 5 m/s2                  | Explosive work, especially in small games        | Yes      | Medium     |
| 21 | Deceleration count                  | Over 2, 3, 4, 5 m/s2                  | Braking load on quadriceps and tendons; soreness | Yes      | Medium     |
| 22 | Each effort: time, duration, peak   | As above                              | Drill review                                     | Yes      | Medium     |
| 23 | Distance accelerating and braking   | m                                     | Volume of explosive work                         | No       | Medium     |
| 24 | Starting speed of each acceleration | Standing, jogging, running            | Same number, very different effort               | No       | Medium     |
| 25 | Acceleration-to-braking balance     | Ratio                                 | Spots players who avoid hard braking             | No       | Medium     |
| 26 | High-intensity bursts               | 3 or more efforts, 20 s or less apart | Conditioning for the hardest passages            | No       | Medium     |

## 4. Energy and peak demands (GPS)

| #  | Metric                       | Start with      | How the coach uses it                 | Yoomedoo       | Confidence |
| -- | ---------------------------- | --------------- | ------------------------------------- | -------------- | ---------- |
| 27 | Metabolic power              | W/kg            | Counts accelerations as well as speed | No             | Medium     |
| 28 | High metabolic load distance | Over 25.5 W/kg  | One number for hard running           | No             | Medium     |
| 29 | Estimated energy used        | kJ/kg           | Rough nutrition guide, not exact      | No             | Medium     |
| 30 | Hardest 1, 3, 5, 10 minutes  | Rolling windows | Set drills at real match peaks        | No             | Medium     |
| 31 | Intensity by 5 or 15 minutes | Adjustable      | Fatigue and substitution timing       | Yes (distance) | High       |

## 5. Body load, jumps and contacts (motion + impact sensors)

| #  | Metric                                | Start with                | How the coach uses it                                             | Yoomedoo | Confidence |
| -- | ------------------------------------- | ------------------------- | ----------------------------------------------------------------- | -------- | ---------- |
| 32 | Body load, total and per minute       | Our own published formula | Mechanical work GPS misses; compare a player only with themselves | No       | Medium     |
| 33 | Load by direction                     | Up-down, side, forward    | Change in movement style or fatigue                               | No       | Medium     |
| 34 | Load per metre                        | Load / distance           | Rising value can show less efficient running                      | No       | Medium     |
| 35 | Impacts, count and zones              | From 5 g                  | Total physical stress                                             | No       | Medium     |
| 36 | Collisions and falls: peak, direction | Up to 200 g               | Contact exposure. Not a concussion test                           | No       | Test       |
| 37 | Time to get up after a fall           | s                         | Effort and fatigue                                                | No       | Test       |
| 38 | Jumps: count, estimated height        | Flight time               | Aerial load by position                                           | No       | Test       |
| 39 | Landing impact                        | g                         | Tendon and knee load management                                   | No       | Test       |
| 40 | Jump test on the pitch                | Countermovement jump      | Weekly freshness check                                            | No       | Test       |

## 6. Movement quality (motion + rotation + compass)

| #  | Metric                                   | Start with                 | How the coach uses it               | Yoomedoo | Confidence |
| -- | ---------------------------------------- | -------------------------- | ----------------------------------- | -------- | ---------- |
| 41 | Changes of direction: count, angle, side | Over 45 degrees            | Agility load; left/right preference | No       | Test       |
| 42 | Speed into and out of a turn             | m/s                        | Quality of cutting                  | No       | Test       |
| 43 | Steps and cadence                        | Steps/min                  | Running rhythm                      | No       | Medium     |
| 44 | Stride length                            | Speed / cadence            | Sprint technique, fatigue           | No       | Medium     |
| 45 | Ground contact time, leg stiffness       | Estimated                  | Neuromuscular fatigue               | No       | Test       |
| 46 | Left/right balance                       | Own normal                 | Return-to-play trend only           | No       | Test       |
| 47 | Trunk lean in sprint and braking         | Degrees                    | Technique                           | No       | Test       |
| 48 | Running backwards and sideways           | Facing vs travel direction | Defender-specific demands           | No       | Test       |
| 49 | Goalkeeper dives                         | Side, impact, recovery     | Low priority                        | No       | Test       |

## 7. Heart rate (Bluetooth strap)

| #  | Metric                           | Start with                                     | How the coach uses it                       | Yoomedoo      | Confidence |
| -- | -------------------------------- | ---------------------------------------------- | ------------------------------------------- | ------------- | ---------- |
| 50 | Average and maximum heart rate   | bpm                                            | Internal effort                             | Yes           | High       |
| 51 | Time in heart-rate zones         | 0-60, 60-70, 70-80, 80-90, 90-100 % of maximum | Aerobic conditioning dose                   | Settings seen | High       |
| 52 | Time over 85-90 %                | min                                            | Quality of interval work                    | Part          | High       |
| 53 | Heart-rate training load (TRIMP) | Edwards zones                                  | Weekly internal load                        | No            | Medium     |
| 54 | Recovery after an effort         | Drop in 60 s                                   | Fitness and fatigue                         | No            | Medium     |
| 55 | Running output per heartbeat     | Distance or load / heart rate                  | Fitness change: same work, lower heart rate | No            | Medium     |
| 56 | Heart-rate drift                 | First vs second half                           | Heat, dehydration or fatigue                | No            | Medium     |
| 57 | Resting heart-rate variability   | From beat intervals, 2-5 min still             | Morning readiness                           | No            | Test       |

## 8. Position and tactics (GPS, several players)

| #  | Metric                             | Start with                  | How the coach uses it    | Yoomedoo | Confidence |
| -- | ---------------------------------- | --------------------------- | ------------------------ | -------- | ---------- |
| 58 | Heat map                           | High and low resolution     | Role and positioning     | Yes      | High       |
| 59 | Distance by pitch zone             | 5 x 4 grid                  | Where the work happens   | Yes      | High       |
| 60 | Replay, 2D, satellite, 3D, trails  | Speed, distance, heart rate | Review with players      | Yes      | High       |
| 61 | Sprint and effort maps             | Start, end, direction       | Links fitness to tactics | No       | High       |
| 62 | Average position and team shape    | By period                   | Compactness and width    | No       | Medium     |
| 63 | Distance between players and lines | m                           | Defensive organisation   | No       | Medium     |
| 64 | Synchronised movement              | Pairs or units              | Pressing together        | No       | Medium     |

## 9. Planning and medical (all data, over time)

| #  | Metric                       | Start with                     | How the coach uses it                         | Yoomedoo                | Confidence |
| -- | ---------------------------- | ------------------------------ | --------------------------------------------- | ----------------------- | ---------- |
| 65 | Session as % of own match    | Own match average              | Plans MD-4 to MD-1                            | No                      | High       |
| 66 | Match-day (MD) comparison    | MD-4 ... MD+2                  | Correct build-up and taper                    | Part (in session names) | High       |
| 67 | Weekly load and change       | 7 and 28 days                  | Flags sudden jumps. Does not predict injuries | No                      | Medium     |
| 68 | Monotony and strain          | Weekly mean / spread           | Avoids every day being the same               | No                      | Medium     |
| 69 | Substitute top-up need       | Missing high-speed metres      | Post-match top-up session                     | No                      | High       |
| 70 | Return-to-play progress      | % of healthy baseline          | Clear steps with medical staff                | No                      | Medium     |
| 71 | Position and team comparison | Same position                  | Recruitment and goals                         | Part (team average)     | Medium     |
| 72 | Data quality score           | Satellites, HDOP, lost samples | Tells the coach when not to trust a number    | No                      | High       |

## What to improve on Yoomedoo

- Its chart called "distance per minute" really shows metres per 5-minute block. Label ours clearly.
- It lists many accelerations over 5 m/s2 lasting under a second. That can be GPS noise (our inference). Combine GPS with the motion sensor, and require a minimum duration.
- It has thresholds the user can edit, session periods, CSV downloads and replay: keep all four.

## Build order

1. Match Yoomedoo: 1-5, 7, 9-13, 20-22, 31, 50-51, 58-60, plus 72.
2. Coach value from the same data: 3, 6, 14-16, 19, 27-30, 52-56, 65-69.
3. Motion sensors: 32-35, 43-44, then the "Test" items after checking them against a reference.

Sources: Yoomedoo Stats Hub pages; FIFA EPTS Test Manual May 2025; [STATSports event definitions](https://statsports.com/article/sonra-metric-event-exports-applications-and-visualisations); [high metabolic load distance](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC9504445/); [heart-rate load and adaptation review](https://repository.essex.ac.uk/42361/1/s40798-025-00952-4.pdf); [acceleration-speed profile](https://pmc.ncbi.nlm.nih.gov/articles/PMC9649751); [workload ratio criticism](https://pubmed.ncbi.nlm.nih.gov/33472501/); [accelerometer load review](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC12833393/). Items without a source are our own proposals.
