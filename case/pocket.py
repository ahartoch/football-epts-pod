"""Manufacturer pocket for the FIFA Basic impact sample.

The pass test is the device in the manufacturer's vest, pocket, or other
attachment. This pocket is that attachment for the v13 pod: a pouch that holds
the pod, and a body-side pad that sits between the pod and the skin surrogate.
The pad thickness is a design value. It is not a measured FIFA pressure result.
"""
from build123d import *

POD_W, POD_L, POD_H = 36.0, 73.6, 20.6
CX, CY = 0.0, -3.6
PAD_T = 6.0
PAD_MARGIN = 8.0
FABRIC = 0.6
CLEAR = 1.0
EDGE = 2.5

pad = Pos(CX, CY, -PAD_T / 2) * Box(POD_W + 2 * PAD_MARGIN, POD_L + 2 * PAD_MARGIN, PAD_T)
pad = fillet(pad.edges().filter_by(Axis.Z), radius=10.0)
pad = fillet(pad.edges().group_by(Axis.Z)[0], radius=EDGE)
pad = fillet(pad.edges().group_by(Axis.Z)[-1], radius=EDGE)
pad.label = "Body_Pad"
pad.color = Color(0.75, 0.78, 0.72)

outer = Pos(CX, CY, (POD_H + FABRIC) / 2) * Box(POD_W + 2 * CLEAR + 2 * FABRIC, POD_L + 2 * CLEAR + 2 * FABRIC, POD_H + FABRIC)
outer = fillet(outer.edges().filter_by(Axis.Z), radius=9.0)
inner = Pos(CX, CY, (POD_H + CLEAR) / 2 + FABRIC) * Box(POD_W + 2 * CLEAR, POD_L + 2 * CLEAR, POD_H + CLEAR)
pouch = outer - inner
# The location rig holds the device in a fabric pouch. Leave the hammer face open
# so the hammer's own silicone face bears on the pod, as the manual describes.
pouch = pouch - Pos(CX, CY, POD_H + FABRIC) * Box(POD_W + 2 * CLEAR - 4.0, POD_L + 2 * CLEAR - 4.0, 2 * FABRIC + 0.4)
# the pod sits on the fabric base (pod base is Z = 0), and the pad is under the fabric
pouch, pad = Pos(0, 0, -FABRIC) * pouch, Pos(0, 0, -FABRIC) * pad
pad.label, pad.color = "Body_Pad", Color(0.75, 0.78, 0.72)
pouch.label = "Pocket_Pouch"
pouch.color = Color(0.20, 0.22, 0.28)

result = Compound(label="EPTS_Manufacturer_Pocket_v13", children=[pad, pouch])
export_step(result, "football-epts-pod-pocket-v13-DRAFT.step")
print("pocket bbox", result.bounding_box().size)
print("pad", POD_W + 2 * PAD_MARGIN, "x", POD_L + 2 * PAD_MARGIN, "x", PAD_T, "mm, skin edge", EDGE, "mm")
print("pad volume", round(pad.volume), "pouch volume", round(pouch.volume), "pouch solids", len(pouch.solids()), "valid", pouch.is_valid)
