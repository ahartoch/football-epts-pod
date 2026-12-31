# FIFA Basic impact: what the enclosure has to meet

Source: `Fifa/Test Manual - EPTS Impact Assessment v3.0 20230911.pdf`.

A wearable tracking device used in a match needs the FIFA Basic mark. That mark comes only from an accredited test institute. A CAD model or a computer screen is not that test, and it is not approval.

The project's earlier 6% plastic-strain screen is not a pass mark. It is removed. The pass marks are the ones in the manual.

## What is tested

Five identical samples, each the device plus the vest, pocket, or other attachment used to wear it. Samples are unused and conditioned for 12 hours at 23 ± 2 °C.

1. Geometric test on all five samples. Dimensions and mass must be within ±5% of the declared values. Sharp edges and protrusions are recorded.
2. Impact test. A 2.25 ± 0.1 kg flat hammer, at least 100 mm across, falls at 5.8 ± 0.4 m/s onto the device on a skin surrogate. Pressure film records mean pressure.
   - Sample 1 is tested in the baseline pocket with 12 mm foam. Those results are reported and are not a pass or fail.
   - Samples 2 to 5 are tested in the manufacturer's own vest, pocket, or attachment, three impacts each.

## Pass requirements for the manufacturer's equipment

- Mean pressure below 3 MPa for the total sample.
- No rupture or laceration of the skin surrogate.
- No cavitation, and no onset of cavitation, in the gel layer. The manual's examples show this damage starting at corners and short edges.
- No structural compromise of the device: no full-thickness crack, break, or similar damage.

The calibration block is 63.00 × 31.50 × 16.00 mm with 2 mm edge radii. Its mean pressure must be 1.25 ± 0.1 MPa before the device tests start. That block is laboratory equipment. It is not the product shape.

## What this design supplies for that test

The sample to be tested is the pod plus its pocket, not the bare shell.

- `v13.py` with settings `cfg13`: enclosure draft, 36.0 × 73.6 × 20.6 mm. Skin-face edge 4.2 mm, hammer-face edge 3.4 mm, plan corner 8 mm. Button, lights, screw covers and USB plug are modelled flush with the outer faces. The board and battery clear both shells.
- `pocket.py`: manufacturer pocket. Body pad 52.0 × 89.6 × 6.0 mm, with 2.5 mm edges on the skin face. The pad is larger than the pod so the rim does not print a hard edge into the surrogate.

Mass has to be measured on built samples. Declared mass is not available until then.

## What is still open

`simulation/fea2.py` is a static load screen. On three meshes v13 reads 5.9 to 6.0 % peak plastic strain at 8 kN and keeps 0.27 to 0.29 mm free above a swollen battery. It is not the FIFA impact. The screen does not measure mean pressure, skin damage, or gel cavitation.

The seal groove is not final: a thick cord could stop the case closing. The pocket was not part of the simulation.

The case model has no mould draft, and it has not been checked as an injection-moulding tool. A first sample can be machined or printed. A moulded sample has to match the tested dimensions within ±5%.

Five production samples, with this pocket, still have to pass at an accredited institute. Until that report exists, the enclosure does not meet the manual.
