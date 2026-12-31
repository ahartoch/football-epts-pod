import os, math
from build123d import *
V = lambda k, d: float(os.environ.get(k, d))      # design-study overrides

# --- Exact target enclosure envelope (mm) ---
POD_W = V('PW', 36.0)       # 0.3 mm clearance beside the 31 mm board
POD_L = 73.6          # battery lies partly under the PCB, partly past its GNSS end
FLOOR_T, ROOF_T = V('FT', 2.2), V('RT', 2.8)
POD_H = 19.3 + (FLOOR_T - 2.2) + V('PZ', 0) + (ROOF_T - 2.8)
WALL = 2.2            # side/bottom walls
CORNER_R = 8.0        # plan-view corner radius, larger than the FIFA calibration block R2
EDGE_R = V('ER', 4.2)       # skin-face edge: rounder than v11 so the rim does not cut the surrogate
EDGE_TOP = V('ET', 3.4)     # hammer-face edge
SEAM_Z = 10.1 + (FLOOR_T - 2.2) + V('PZ', 0)
CX, CY = 0.0, -3.6    # case centre relative to the PCB centreline
YEND = POD_L / 2 - CY   # distance from the origin to the -Y (GNSS / USB-C) end face
GROOVE_W, GROOVE_D, CORD_D = 1.1, 0.6, 0.8   # 0.8 mm cord, 25 % squeeze; leaves 0.55 mm each side of the groove

# Revised PCB envelope required to fit inside 32.0 mm internal cavity (current 36x56mm PCB is too wide!)
PCB_W = 31.0          # 31.0 mm (0.5 mm clearance per side inside 32.0 mm cavity)
PCB_L = 50.0          # 50.0 mm (clears corner bosses + leaves +Y air gap for ESP32-S3 antenna)
PCB_T = 1.2           # 1.2 mm 4-layer FR4 (GCT USB4730 specifies 1.2 +/- 0.1)
PCB_Z0 = 10.9 + (FLOOR_T - 2.2) + V('PZ', 0)
PCB_Y_OFF = -0.5      # PCB Y = [-26.5..25.5]

# Waterproof Power Button (SW1) & 3 Dedicated Status Light Pipes (Power, GPS Lock, Spare)
BTN_X = 7.8
BTN_Y = PCB_Y_OFF - 2.5
LED_Y = PCB_Y_OFF - 2.5
LED_SPECS = [
    ("LED1_Power_LightPipe", -10.8, Color(0.95, 0.25, 0.15)),  # Red: Power ON/OFF
    ("LED2_GPS_LightPipe",    -6.0, Color(0.15, 0.90, 0.40)),  # Green: GPS Signal Lock
    ("LED3_Spare_LightPipe",  -1.2, Color(0.15, 0.55, 0.98)),  # Blue: Spare / User-Defined
]

# 4 corner M2 screw bosses (outside 31x52mm PCB footprint, inside 32x62mm cavity)
BX = 14.6 if POD_W < 37 else 14.9
boss_pts = [(-BX, -29.0), (BX, -29.0), (-13.0, 27.5), (13.0, 27.5)]
HEAD_D = 1.8          # counterbore for a low M2 head (1.1 mm max) plus a 0.6 mm silicone cover
# v11: ordinary 402560 cell, 600 mAh, 1C charge. Nominal 4.0 x 25 x 60 mm; space kept for 4.1 x 25.3 x 60.5
CELL = (25.3, 60.5, 4.1)
CELL_Y = -6.35                     # cell Y = [-36.6 .. 24.4]
PCM = (18.0, 3.2, 3.0)             # space kept for the protection board, past the cell's ESP32 end
PCM_Y = CELL_Y + CELL[1] / 2 + PCM[1] / 2

def rounded_block(w, l, z0, z1, rc, re, rt=None):
    with BuildPart() as bp:
        with BuildSketch(Plane.XY.offset(z0)):
            with Locations((CX, CY)):
                RectangleRounded(w, l, rc)
        extrude(amount=z1 - z0)
        fillet(bp.edges().filter_by(lambda e: abs(e.center().Z - z0) < 0.05), radius=re)
        fillet(bp.edges().filter_by(lambda e: abs(e.center().Z - z1) < 0.05), radius=rt or re)
    return bp.part

OUTER = rounded_block(POD_W, POD_L, 0, POD_H, CORNER_R, EDGE_R, EDGE_TOP)
CAV_R = 1.3           # inner edge stays at the v11 radius so the battery still clears the floor corner
CAVITY = rounded_block(POD_W - 2 * WALL, POD_L - 2 * WALL, FLOOR_T, POD_H - ROOF_T, CORNER_R - WALL, CAV_R, CAV_R)
SHELL = OUTER - CAVITY
BELOW = Pos(0, 0, SEAM_Z / 2) * Box(200, 200, SEAM_Z)
ABOVE = Pos(0, 0, SEAM_Z + 10) * Box(200, 200, 20)

# GCT USB4730 drawing A1: body 10.0 x 4.66 above the PCB, nose 8.94 x 3.16 (0.80..3.96 above PCB), 1.47 long, nose corner R1.28.
# A sharp nose box hits the rounded panel lip; the drawing nose is rounded.
PCB_TOP = PCB_Z0 + PCB_T
TONGUE_W, TONGUE_END = 25.0, 36.9      # v8: PCB tongue passes between the end screws and carries J1
J1_Z = PCB_TOP + 2.38                  # port centre
J1_FACE = TONGUE_END + 0.13            # shell face, just beyond the board end (distances measured towards -Y)
# GCT "Recommended Panel Spec": 0.9 gasket pocket 10.90 x 5.25 R1.60, then a 0.9 lip with a 9.14 x 3.36 R1.43 opening
P_IN = J1_FACE + 0.1
P_POCKET, P_OUT = P_IN + 0.9, P_IN + 1.8

def xbox(x0, x1, w, h, r=0.0):
    b = Pos(0, -(x0 + x1) / 2, J1_Z) * Box(w, x1 - x0, h)
    return fillet(b.edges().filter_by(Axis.Y), radius=r) if r else b

def seam_ring(width, z0, z1):   # ring centred in the side wall
    outer, inner = WALL / 2 - width / 2, WALL / 2 + width / 2
    return (rounded_outline(outer, z0, z1) - rounded_outline(inner, z0, z1))

def seal_groove():               # groove for the seal cord, 0.3 mm radius in both bottom corners
    g = seam_ring(GROOVE_W, SEAM_Z - GROOVE_D, SEAM_Z)
    return fillet(g.edges().group_by(Axis.Z)[0], radius=0.3)

def rounded_outline(inset, z0, z1):
    with BuildPart() as bp:
        with BuildSketch(Plane.XY.offset(z0)):
            with Locations((CX, CY)):
                RectangleRounded(POD_W - 2 * inset, POD_L - 2 * inset, CORNER_R - inset)
        extrude(amount=z1 - z0)
    return bp.part

port_boss = xbox(P_IN, YEND - WALL + 0.1, 17.0, 8.0)     # wider backing frame around the opening
port_cuts = (xbox(P_IN - 0.01, P_POCKET, 10.90, 5.25, 1.60) + xbox(P_POCKET - 0.01, P_OUT + 0.01, 9.14, 3.36, 1.43)
             + xbox(P_OUT, YEND + 1, 12.5, 6.6, 2.8))        # outer recess for the plug overmould

# 1. BOTTOM SHELL (Z = 0 .. SEAM_Z)
with BuildPart() as bp_bot:
    add(SHELL & BELOW)

    # Internal PCB support ledges (left & right rails seating PCB at Z = PCB_Z0 = 6.0)
    for sx in (-1, 1):
        for ly in (() if V('WEB', 0) else (-18.5, -2.0, 21.0)):       # not with WEB: the square block ends overloaded the floor
            with Locations((sx * (PCB_W / 2 - 0.8), ly, FLOOR_T + (PCB_Z0 - FLOOR_T) / 2)):
                Box(1.8, 5.0, PCB_Z0 - FLOOR_T)      # v10L: shorter supports

    # 4 corner M2 screw bosses
    with Locations([(bx, by, FLOOR_T + (SEAM_Z - FLOOR_T) / 2) for bx, by in boss_pts]):
        Cylinder(radius=1.9, height=SEAM_Z - FLOOR_T)
    with Locations([(bx, by, FLOOR_T + (SEAM_Z - FLOOR_T) / 2) for bx, by in boss_pts]):
        Cylinder(radius=0.85, height=SEAM_Z - FLOOR_T, mode=Mode.SUBTRACT)   # thread-forming M2 in plastic

    # v9: low side guides, 0.2 mm clear of the cell; battery wires run over them on the way to J2
    for sx in (-1, 1):
        # replaced by the continuous foot (FOOT): finer meshes showed 24-26 % stretch at the square guide ends
        for ly in ((-18.5, -2.0, 21.0) if V('GUIDE', 0) else ()):
            with Locations((sx * (12.85 + 14.3) / 2, ly, FLOOR_T + 1.0)):
                Box(14.3 - 12.85, 3.0, 2.0)
        # end posts either side of the protection board stop the cell sliding; the end shelf is the other stop
        with Locations((sx * 10.15, 25.2, FLOOR_T + 1.5)):
            Box(1.7, 1.0, 3.0)

    # v8: end shelf carries the PCB tongue under the USB-C port against plug forces (battery slides in below the lip)
    with Locations((0, -37.5, FLOOR_T + (PCB_Z0 - FLOOR_T) / 2)):
        Box(18.0, 1.4, PCB_Z0 - FLOOR_T)
    with Locations((0, -36.85, PCB_Z0 - 1.0)):
        Box(21.0, 2.7, 2.0)

    # keep every internal feature inside the rounded outer surface
    add(OUTER, mode=Mode.INTERSECT)

# v5: relieve the PCB ledges around bottom-side parts of the Rev D board (part edge + 0.4 mm)
LEDGE_NOTCHES = [(-14.7, -13.4, -22.4, -12.1, 3.1),   # U9 GNSS module
                 (-14.7, -13.4, -12.1, -8.8, 1.4),    # C28
                 (13.6, 14.8, 15.4, 17.2, 1.4)]       # R8
notches = [Pos((a + b) / 2, (c + d) / 2, PCB_Z0 - h / 2) * Box(b - a, d - c, h) for a, b, c, d, h in LEDGE_NOTCHES]
bottom_shell = bp_bot.part
for n in notches:
    bottom_shell = bottom_shell - n
bottom_shell.label = "Bottom_Shell"
bottom_shell.color = Color(0.90, 0.91, 0.92)   # light finish: solar absorptance 0.3 or less

# 2. TOP SHELL (Z = SEAM_Z .. POD_H)
with BuildPart() as bp_top:
    add(SHELL & ABOVE)

    # Thin RF radome pocket on inner roof over GNSS patch AE1 (Y = PCB_Y_OFF - 15.0)
    with Locations((0, PCB_Y_OFF - 15.0, POD_H - ROOF_T + 0.35)):
        Box(15.0, 15.0, 0.7, mode=Mode.SUBTRACT)

    # 2 internal transverse crush-stiffening ribs flanking the LED/button row (Z = 10.6..12.8, clear of PCB/AE1/J1)
    for ry in (-7.6, 1.8):
        with Locations((CX, ry, (POD_H - ROOF_T - 1.8 + POD_H - ROOF_T) / 2)):
            Box(POD_W - 2 * WALL, 2.2, 1.8)
        for sy in (-1, 1):      # v8: 0.8 mm gussets take the sharp corner off the rib roots
            with BuildSketch(Plane.YZ.offset(-(POD_W / 2 - WALL))):
                with BuildLine():
                    zr = POD_H - ROOF_T
                    Polyline((ry + sy * 1.1, zr), (ry + sy * 1.9, zr), (ry + sy * 1.1, zr - 0.8), close=True)
                make_face()
            extrude(amount=POD_W - 2 * WALL)

    # 4 corner M2 bosses + counterbored holes
    with Locations([(bx, by, SEAM_Z + (POD_H - SEAM_Z - ROOF_T) / 2) for bx, by in boss_pts]):
        Cylinder(radius=1.9, height=POD_H - SEAM_Z - ROOF_T)
    # v7: thicker collar under each screw head, where the first FEA run peaked
    with Locations([(bx, by, POD_H - ROOF_T - 0.9) for bx, by in boss_pts]):
        Cylinder(radius=2.8, height=1.8)
    with Locations([(bx, by, SEAM_Z + (POD_H - SEAM_Z) / 2) for bx, by in boss_pts]):
        Cylinder(radius=1.05, height=POD_H - SEAM_Z + 0.5, mode=Mode.SUBTRACT)
    with Locations([(bx, by, POD_H - HEAD_D / 2) for bx, by in boss_pts]):
        Cylinder(radius=1.85, height=HEAD_D, mode=Mode.SUBTRACT)

    # v11: the old thin clamp ribs are gone; the load webs (W_UP) hold the board edges down
    add(OUTER, mode=Mode.INTERSECT)

    # Waterproof Power Button (SW1) through-bore + protective outer recess + inner sealing seat
    with Locations((BTN_X, BTN_Y, POD_H - ROOF_T / 2)):
        Cylinder(radius=2.9, height=ROOF_T + 0.6, mode=Mode.SUBTRACT)
    with Locations((BTN_X, BTN_Y, POD_H - 0.25)):
        Cylinder(radius=4.0, height=0.5, mode=Mode.SUBTRACT)
    with Locations((BTN_X, BTN_Y, POD_H - ROOF_T + 0.25)):
        Cylinder(radius=4.2, height=0.5, mode=Mode.SUBTRACT)

    # 3 Waterproof Status Light Pipe through-bores (Ø2.8mm) + internal sealing flange seats (Ø4.2mm)
    for _, lx, _ in LED_SPECS:
        with Locations((lx, LED_Y, POD_H - ROOF_T / 2)):
            Cylinder(radius=1.4, height=ROOF_T + 0.6, mode=Mode.SUBTRACT)
        with Locations((lx, LED_Y, POD_H - ROOF_T + 0.25)):
            Cylinder(radius=2.1, height=0.5, mode=Mode.SUBTRACT)

RH = V('RH', 2.8)      # taller relief (open below) allows a rounder corner over the USB-C connector
j1_roof_relief = Pos(0, -(J1_FACE - 3.3), PCB_TOP + 5.0 - RH / 2) * Box(10.8, 7.4, RH)
j1_roof_relief = fillet(j1_roof_relief.edges(), radius=V('RF', 1.15))      # v8: no sharp corner in the roof
if V('USBR', 1):       # larger curve along the upper corners. 1: runs into the gasket pocket, 2: stops at the frame
    ye = P_POCKET if V('USBR', 1) == 1 else P_IN
    j1_roof_relief = Pos(0, -(29.6 + ye) / 2, PCB_TOP + 5.0 - 2.1) * Box(12.6, ye - 29.6, 4.2)
    j1_roof_relief = fillet(j1_roof_relief.edges().filter_by(Axis.Y), radius=2.0)
shelf_relief = Pos(0, -36.8, (SEAM_Z + PCB_Z0 + 0.15) / 2) * Box(21.4, 2.8, PCB_Z0 + 0.15 - SEAM_Z)
# v11: curved haunches along both long sides spread the bending where wall meets floor and roof
def haunch(w, h, z, up, y0=V('HY0', -35.0), y1=V('HY1', 31.0)):
    """concave quarter-ellipse gusset, w wide on the floor/roof and h high on the wall"""
    xw, sg = POD_W / 2 - WALL + 0.3, 1 if up else -1
    arc = [(xw - 0.3 - w + w * math.sin(a), z + sg * h * (1 - math.cos(a))) for a in [math.pi / 2 * k / 7 for k in range(8)]]
    pts = [(xw - 0.3 - w, z - sg * 0.3)] + arc + [(xw, z + sg * h), (xw, z - sg * 0.3)]
    with BuildPart() as bp:
        with BuildSketch(Plane.XZ.offset(-y1)):
            with BuildLine():
                Polyline(*pts, close=True)
            make_face()
        extrude(amount=y1 - y0)
    return [bp.part, bp.part.mirror(Plane.YZ)]
SIDE_T, HB, HT = V('ST', 0.0), (V('HBW', 4.3), V('HBH', 4.5)), (V('HTW', 3.6), V('HTH', 3.2))
def side_slabs(z0, z1):
    return [Pos(sx * (POD_W / 2 - WALL - SIDE_T / 2 + 0.1), -2.0, (z0 + z1) / 2) * Box(SIDE_T + 0.2, 58.0, z1 - z0) for sx in (-1, 1)] if SIDE_T else []
for g in haunch(*HB, FLOOR_T, True) + side_slabs(FLOOR_T, SEAM_Z):
    bottom_shell = bottom_shell + ((g & OUTER) & BELOW)
# load webs: roof -> board edge -> floor. |x| from, to, y from, y to; gaps leave room for parts at the board edge (0.4 mm)
WEB = V('WEB', 0)
def boxes(lst, z0, z1):
    return [Pos(sx * (a + b) / 2, (c + d) / 2, (z0 + z1) / 2) * Box(b - a, d - c, z1 - z0) for sx, a, b, c, d in lst]
W_LOW = [(-1, 14.2, 16.6, -26.0, -12.1), (-1, 14.2, 16.6, -8.9, 25.0), (1, 14.2, 16.6, -26.0, 15.4), (1, 14.2, 16.6, 17.2, 25.0)]
# narrow bridges beside C28 and R8 keep the lower support continuous (0.4 mm clear of both parts)
W_BRIDGE = [(-1, 14.7, 16.6, -12.3, -8.7), (1, 14.7, 16.6, 15.2, 17.4)]
W_UP = [(-1, 14.0, 17.0, -26.0, -4.6), (1, 14.0, 17.0, -26.0, 6.8)]
W_REAR = [(-1, 14.0, 17.0, 20.2, 27.5), (1, 14.0, 17.0, 22.1, 27.5)]   # stiffen the wall; REAR=1 lets them also press on the board
if V('REAR', 0): W_REAR = [(-1, 14.0, 17.0, 23.5, 27.5), (1, 14.0, 17.0, 24.5, 27.5)]
def tapers(lst, z0, z1, run=2.8, ends=None):
    """45 degree lead-outs, so a web fades into the side wall instead of stopping dead"""
    out = []
    for sx, a, b, c, d in lst:
        for y, sg in ((c, -1), (d, 1)):
            if ends and (sx, y) not in ends: continue
            out.append(extrude(make_face(Polyline((sx * a, y, z0), (sx * b, y, z0), (sx * b, y + sg * run, z0), close=True)), z1 - z0, dir=(0, 0, 1)))
    return out
if WEB:
    for g in boxes(W_LOW + W_BRIDGE, FLOOR_T - 0.2, PCB_Z0) + tapers(W_LOW, FLOOR_T - 0.2, SEAM_Z, 2.4, {(-1, -26.0), (1, -26.0), (-1, 25.0), (1, 25.0)}):
        bottom_shell = bottom_shell + (g & OUTER)
    if V('SLOT', 0):                              # open-topped slots behind the board supports save about 1 g
        for g in boxes([(sx, 15.6, 16.8, c + 1.0, d - 1.0) for sx, a, b, c, d in W_LOW], FLOOR_T + 4.0, PCB_Z0 + 0.1):
            bottom_shell = bottom_shell - g
    # above the seam the board support stays 0.4 mm inside the top shell wall; the slot has a round bottom
    xi = POD_W / 2 - WALL
    for g in boxes([(sx, xi - 0.4, 17.5, -30.0, 30.0) for sx in (-1, 1)], SEAM_Z, PCB_Z0 + 0.1):
        bottom_shell = bottom_shell - g
    for sx in (-1, 1):
        bottom_shell = bottom_shell - Pos(sx * (xi - 0.2), -0.75, SEAM_Z) * Rot(90, 0, 0) * Cylinder(0.2, 52.5)
if V('FOOT', 1):      # one smooth curve from floor to board support, full length, 0.25 mm clear of the battery
    fx0, fx1, fh, xw = 12.9, 14.2, 1.6, POD_W / 2 - WALL + 0.3
    pts = ([(fx0, FLOOR_T - 0.3)] + [(fx0 + (fx1 - fx0) * math.sin(a), FLOOR_T + fh * (1 - math.cos(a))) for a in [math.pi / 2 * k / 7 for k in range(8)]]
           + [(xw, FLOOR_T + 4.2), (xw, FLOOR_T - 0.3)])
    foot = extrude(make_face(Plane.XZ.offset(-31.0) * Polyline(*pts, close=True)), 66.0, dir=(0, -1, 0))
    for g in (foot, foot.mirror(Plane.YZ)):
        bottom_shell = bottom_shell + ((g & OUTER) & BELOW)
# v12: side belts on the bottom shell, clear of the battery, to take load off the seam wall
if V('BELT', 1):
    for sx in (-1, 1):
        belt = Pos(sx * 15.05, CY, (FLOOR_T + 1.2 + SEAM_Z) / 2) * Box(1.5, 52.0, SEAM_Z - FLOOR_T - 1.2)
        for bx, by in boss_pts:
            belt = belt - Pos(bx, by, SEAM_Z / 2) * Cylinder(2.3, SEAM_Z + 1)
        bottom_shell = bottom_shell + ((belt & OUTER) & BELOW)
bottom_shell = bottom_shell - seal_groove()
screw_holes = [Pos(bx, by, (FLOOR_T + SEAM_Z) / 2) * Cylinder(0.85, SEAM_Z - FLOOR_T) for bx, by in boss_pts]
for g in screw_holes:
    bottom_shell = bottom_shell - g
top_shell = bp_top.part + port_boss - port_cuts - j1_roof_relief - shelf_relief
for g in haunch(*HT, POD_H - ROOF_T, False) + side_slabs(SEAM_Z, POD_H - ROOF_T):
    top_shell = top_shell + ((g & OUTER) & ABOVE)
if WEB:
    for g in boxes(W_UP, PCB_TOP, POD_H - ROOF_T + 0.3) + tapers(W_UP, PCB_TOP, POD_H - ROOF_T + 0.3, 5.2, {(-1, -4.6), (1, 6.8)}) + tapers(W_UP, PCB_TOP, POD_H - ROOF_T + 0.3, 2.8, {(-1, -26.0), (1, -26.0)}) + boxes(W_REAR, PCB_TOP + (0 if V('REAR', 0) else 0.4), POD_H - ROOF_T + 0.3) + (tapers(W_REAR, PCB_TOP, POD_H - ROOF_T + 0.3, 2.8, {(-1, 23.5), (1, 24.5)}) if V('REAR', 0) else tapers(W_REAR, PCB_TOP + 1.7, POD_H - ROOF_T + 0.3, 2.6, {(-1, 20.2), (1, 22.1)})):
        top_shell = top_shell + (g & OUTER)
    if V('LIFT', 1):      # the tapered web ends curve up off the board, so they do not press on its very edge
        for sx, y, sg, run, h in ((-1, -4.6, 1, 5.2, 1.2), (1, 6.8, 1, 5.2, 1.2), (-1, -26.0, -1, 2.8, 1.5), (1, -26.0, -1, 2.8, 1.5), (-1, 23.5, -1, 2.8, V('RLH', 1.5))):    # RLH: a lower lift gives the rear rib a gentler curve
            prof = [(y, PCB_TOP - 0.1)] + [(y + sg * run * t / 8, PCB_TOP + h * (t / 8) ** 2) for t in range(9)] + [(y + sg * (run + 0.5), PCB_TOP + h), (y + sg * (run + 0.5), PCB_TOP - 0.1)]
            x0, x1 = sorted((sx * 13.0, sx * (POD_W / 2 - WALL)))
            cut = extrude(make_face(Plane.YZ.offset(x0) * Polyline(*prof, close=True)), x1 - x0, dir=(1, 0, 0))
            for bx, by in boss_pts:                      # never cut into a screw boss
                cut = cut - Pos(bx, by, PCB_TOP + 1) * Cylinder(1.95, 6)
            top_shell = top_shell - cut
        # the right rear web would only touch the last edge of the board: keep it 0.5 mm clear
        top_shell = top_shell - Pos(14.4, 23.2, PCB_TOP + 0.2) * Box(2.8, 3.6, 0.6)   # ends before the screw boss
if WEB and V('LREAR', 1):      # v13: left rear web 0.7 mm clear of the board in one flat cut, so its end no longer bears on the board edge
    cut = Pos(-14.4, 22.4, PCB_TOP + 0.3) * Box(2.8, 5.2, 0.8)      # y 19.8 to 25.0: covers the whole lifted end, ends past the board (24.5)
    cut = fillet(cut.edges().filter_by(Axis.X).group_by(Axis.Z)[-1].group_by(Axis.Y)[-1], radius=0.5)
    top_shell = top_shell - cut
RROOT = V('RROOT', 0)     # round the inside corner where the upper webs meet the side wall, just above the board edge
if WEB and RROOT:
    for sx in (-1, 1):
        g = Pos(sx * (xi - RROOT), -1.0, PCB_TOP) * Rot(90, 0, 0) * Cylinder(RROOT, 58.0)
        for bx, by in boss_pts:
            g = g - Pos(bx, by, PCB_TOP) * Cylinder(1.95, 6)
        top_shell = top_shell - g
PAD_T = V('PADT', 0)      # optional soft strips between the upper webs and the board
rib_pads = []
if PAD_T:
    gap = boxes([(sx, 13.5, xi, -27.0, 25.0) for sx in (-1, 1)], PCB_TOP - 0.05, PCB_TOP + PAD_T)
    for g in gap:
        for bx, by in boss_pts:
            g = g - Pos(bx, by, PCB_TOP) * Cylinder(1.95, 6)
        top_shell = top_shell - g
    rib_pads = boxes([(-1, 14.05, 15.45, -25.4, -4.7), (1, 14.05, 15.45, -25.4, 6.7), (-1, 14.25, 15.45, 23.55, 24.45)], PCB_TOP, PCB_TOP + PAD_T)
    for i, q in enumerate(rib_pads, 1): q.label = f'Soft_Pad_{i}'; q.color = Color(0.2, 0.2, 0.2)
# cross ribs under the roof over empty board strips: both sides of the antenna, behind the high-g sensor, ESP32 end
RIBS = [(-9.1, -7.4, 1.0), (-23.8, -22.1, 1.0), (1.4, 3.2, 2.1), (24.2, 25.9, 1.0)]     # y from, y to, clearance to the board
if V('RIB', 0):
    for y0, y1, gap in RIBS:
        z0, z1 = PCB_TOP + gap, POD_H - ROOF_T + 0.3
        top_shell = top_shell + Pos(0, (y0 + y1) / 2, (z0 + z1) / 2) * Box(POD_W - 2 * WALL + 0.4, y1 - y0, z1 - z0)
for bx, by in boss_pts:
    top_shell = top_shell - Pos(bx, by, SEAM_Z + (POD_H - SEAM_Z) / 2) * Cylinder(1.05, POD_H - SEAM_Z + 0.5) - Pos(bx, by, POD_H - HEAD_D / 2) * Cylinder(1.85, HEAD_D)
for _, lx, _ in LED_SPECS:      # re-cut the light pipe flange seats after the roof haunches
    top_shell = top_shell - Pos(lx, LED_Y, POD_H - ROOF_T + 0.15) * Cylinder(2.15, 0.7)
# shallow hollows in the middle of roof and base: hammer and skin bear on the walls first
def lens(d, z, a=13.5, b=31.0, c=10.0):
    k = math.sqrt(1 - ((c - d) / c) ** 2)
    return Pos(0, CY, z) * scale(Sphere(1.0), by=(a / k, b / k, c))
DT, DB = V('DT', 0), V('DB', 0)
if DT: DISH_T = lens(DT, POD_H + 10.0 - DT); top_shell = top_shell - DISH_T
if DB: DISH_B = lens(DB, DB - 10.0); bottom_shell = bottom_shell - DISH_B
# v12: rear corner braces above the board, where the v11 screen peaked beside the rear screw posts
if V('BRACE', 1):
    z0, z1 = PCB_TOP + 0.55, POD_H - ROOF_T + 0.25
    for sx, bx in ((-1, -13.0), (1, 13.0)):
        brace = Pos(sx * 12.4, 27.0, (z0 + z1) / 2) * Box(5.6, 4.6, z1 - z0)
        if V('BRS', 1.5):      # v13: sloped lower ends, so the brace fades into the wall
            s = V('BRS', 1.5)
            prof = [(24.7, z1), (24.7, z0 + s), (24.7 + s, z0), (29.3 - s, z0), (29.3, z0 + s), (29.3, z1)]
            brace = brace & extrude(make_face(Plane.YZ.offset(-20) * Polyline(*prof, close=True)), 40, dir=(1, 0, 0))
        brace = brace - Pos(bx, 27.5, (z0 + z1) / 2) * Cylinder(1.2, z1 - z0 + 1)
        top_shell = top_shell + ((brace & OUTER) & ABOVE)
bottom_shell.label, top_shell.label = 'Bottom_Shell', 'Top_Shell'
bottom_shell.color = top_shell.color = Color(0.90, 0.91, 0.92)
seam_gasket = seam_ring(CORD_D, SEAM_Z - GROOVE_D, SEAM_Z - GROOVE_D + CORD_D)
seam_gasket.label = "Seam_ORing_Cord_1mm"
seam_gasket.color = Color(0.10, 0.78, 0.82)
top_shell.label = "Top_Shell"
top_shell.color = Color(0.95, 0.96, 0.97)

# 3. 31 x 50 x 1.2 mm PCB ASSEMBLY
with BuildPart() as bp_pcb:
    with Locations((0, PCB_Y_OFF, PCB_Z0 + PCB_T / 2)):
        Box(PCB_W, PCB_L, PCB_T)
    with Locations((0, -(26.0 + TONGUE_END) / 2, PCB_Z0 + PCB_T / 2)):
        Box(TONGUE_W, TONGUE_END - 26.0, PCB_T)
    # Outward-facing compact 12x12x4mm GNSS ceramic patch AE1 on Top (+Z: 7.0..11.0)
    with Locations((0, PCB_Y_OFF - 15.0, PCB_Z0 + PCB_T + 2.0)):
        Box(12.0, 12.0, 4.0)
    # GCT USB4730 receptacle J1 (+X edge): body, then the nose that carries the gasket
    with Locations((0, -(J1_FACE - 3.325), PCB_TOP + 2.33)):
        Box(10.0, 6.65, 4.66)
    nose = Box(8.94, 1.47, 3.16, mode=Mode.PRIVATE)   # do not also leave a sharp nose at the origin
    with Locations((0, -(J1_FACE + 0.735), J1_Z)):
        add(nose.fillet(1.28, nose.edges().filter_by(Axis.Y)))
    # microSD socket J3 on Top and the inserted card (loads from the -X board edge with the pod open)
    with Locations((-5.57, 11.15, PCB_TOP + 0.725)):
        Box(12.06, 12.7, 1.45)
    with Locations((-13.2, 11.25, PCB_TOP + 0.7)):
        Box(4.2, 11.0, 0.8)
    # GNSS module U9 on Bottom, above the battery sled
    with Locations((-8.19, -17.25, PCB_Z0 - 1.35)):
        Box(9.7, 10.1, 2.7)
    # ESP32-S3-WROOM-1 module U4 on Bottom (-Z: 2.7..6.0) forward of the battery (Y > 0)
    with Locations((-1.19, 17.75, PCB_Z0 - 1.65)):
        Box(18.0, 25.5, 3.3)
    # Panasonic EVQP2 switch (unsealed): 1.65 body, 2.5 overall
    with Locations((BTN_X, BTN_Y, PCB_TOP + 0.825)):
        Box(4.7, 3.5, 1.65)
    with Locations((BTN_X, BTN_Y, PCB_TOP + 2.075)):
        Cylinder(radius=0.9, height=0.85)
    # 3 Dedicated 0603 Status LEDs (LED1 Power, LED2 GPS Lock, LED3 Spare) on Top (+Z: 7.0..7.8)
    for _, lx, _ in LED_SPECS:
        with Locations((lx, LED_Y, PCB_Z0 + PCB_T + 0.4)):
            Box(0.8, 1.6, 0.8)

pcb_assy = bp_pcb.part
pcb_assy.label = "EPTS_PCB_31x61"
pcb_assy.color = Color(0.10, 0.42, 0.24)

# 4. BATTERY PACK (on the floor, under the whole PCB)
battery_sled = Pos(CX, CELL_Y, FLOOR_T + CELL[2] / 2) * Box(*CELL) + Pos(CX, PCM_Y, FLOOR_T + PCM[2] / 2) * Box(*PCM)
battery_sled.label = "Battery_402560_600mAh"
battery_sled.color = Color(0.85, 0.48, 0.12)

# v10: heat path from the charger (U1, L2 on the board top) to the roof. Soft 3.2 mm gap pad plus a 0.3 mm aluminium
# sheet stuck to the roof. The sheet ends 14 mm from the GNSS patch AE1.
SPREADER = Pos(0, 14.5, POD_H - ROOF_T - 0.15) * Box(24.0, 19.0, 0.3)
SPREADER.label = "Heat_Spreader_Al"
SPREADER.color = Color(0.75, 0.75, 0.78)
PAD_T = POD_H - ROOF_T - 0.3 - (PCB_TOP + 1.0)
THERMAL_PAD = Pos(12.0, 17.3, PCB_TOP + 1.0 + PAD_T / 2) * Box(4.0, 7.0, PAD_T)
THERMAL_PAD.label = "Thermal_Pad"
THERMAL_PAD.color = Color(0.55, 0.60, 0.85)

# 5. WATER-RESISTANT SILICONE POWER BUTTON CAP (Flush within 15.0 mm outer height!)
with BuildPart() as bp_btn:
    with Locations((BTN_X, BTN_Y, POD_H - ROOF_T + 0.25)):
        Cylinder(radius=4.15, height=0.5)
    with Locations((BTN_X, BTN_Y, (POD_H - ROOF_T + 0.5 + POD_H) / 2)):
        Cylinder(radius=2.85, height=POD_H - (POD_H - ROOF_T + 0.5))
    with Locations((BTN_X, BTN_Y, (PCB_TOP + 2.5 + POD_H - ROOF_T) / 2)):
        Cylinder(radius=1.2, height=(POD_H - ROOF_T) - (PCB_TOP + 2.5))

btn_cap = bp_btn.part
btn_cap.label = "Waterproof_Button_Cap"
btn_cap.color = Color(0.88, 0.22, 0.22)

# 7. IP67 FLUSH SILICONE USB-C PORT PLUG (Flush within exact 35.0 mm width!)
usbc_plug = xbox(P_OUT, YEND, 12.3, 6.4, 2.7) & OUTER
usbc_plug.label = "USBC_IP67_Plug"
usbc_plug.color = Color(0.10, 0.78, 0.82)

# 8-10. THREE FLUSH WATER-RESISTANT STATUS LIGHT PIPES (Power, GPS Lock, Spare)
light_pipes = []
for lp_label, lx, lp_color in LED_SPECS:
    with BuildPart() as bp_lp:
        with Locations((lx, LED_Y, POD_H - ROOF_T + 0.25)):
            Cylinder(radius=2.05, height=0.5)
        with Locations((lx, LED_Y, (POD_H - ROOF_T + 0.5 + POD_H) / 2)):
            Cylinder(radius=1.35, height=POD_H - (POD_H - ROOF_T + 0.5))
        with Locations((lx, LED_Y, (PCB_TOP + 0.8 + POD_H - ROOF_T) / 2)):
            Cylinder(radius=1.2, height=(POD_H - ROOF_T) - (PCB_TOP + 0.8))
    lp = bp_lp.part
    lp.label = lp_label
    lp.color = lp_color
    light_pipes.append(lp)

# 11. FOUR FLUSH SILICONE FASTENER COVERS (FIFA Basic: zero exposed metal screw heads + IP67 seal)
fastener_plugs = []
for idx, (bx, by) in enumerate(boss_pts, start=1):
    with BuildPart() as bp_fp:
        with Locations((bx, by, POD_H - 0.3)):
            Cylinder(radius=1.85, height=0.6)
    fp = bp_fp.part & OUTER
    fp.label = f"Fastener_Silicone_Plug_{idx}"
    fp.color = Color(0.28, 0.32, 0.38)
    fastener_plugs.append(fp)

result = Compound(
    label="Football_EPTS_Pod_v13",
    children=[bottom_shell, top_shell, pcb_assy, battery_sled] + ([SPREADER, THERMAL_PAD] if V('HEATPATH', 0) else []) + [ btn_cap, usbc_plug, seam_gasket] + light_pipes + fastener_plugs + rib_pads,
)

# --- exports and fit checks ---
export_step(result, "football-epts-pod-enclosure-v13-DRAFT.step")
export_stl(Compound([bottom_shell, top_shell]), "football-epts-pod-enclosure-v13-DRAFT.stl")
for a_name, a in (("bottom_shell", bottom_shell), ("top_shell", top_shell)):
    for b_name, b_part in (("pcb_assembly", pcb_assy), ("battery_sled", battery_sled)):
        hit = a & b_part
        print("interference", a_name, b_name, round(hit.volume if hit else 0.0, 1), "mm3")
    print(a_name, "solids", len(a.solids()), "valid", a.is_valid)
# J2 Molex Pico-EZmate 78171-0004 on the bottom side, 1.55 mm mated (distributor figure)
j2 = Pos(8.3, -20.4, PCB_Z0 - 0.775) * Box(6.0, 4.0, 1.55)
for b_name, b_part in (("battery_sled", battery_sled), ("bottom_shell", bottom_shell)):
    hit = j2 & b_part
    print("interference J2", b_name, round(hit.volume if hit else 0.0, 1), "mm3")
print("bbox", result.bounding_box().size)
swollen = Pos(CX, CELL_Y, FLOOR_T + 1.11 * CELL[2] / 2) * Box(CELL[0], CELL[1], 1.11 * CELL[2])
for name, b in (("new", battery_sled), ("11 % swollen", swollen)):
    print("battery", name, "gap to board parts", round(b.distance_to(pcb_assy), 2), "J2", round(b.distance_to(j2), 2), "mm")
hit = swollen & bottom_shell
print("swollen cell vs bottom shell", round(hit.volume if hit else 0.0, 2), "mm3; shell volume", round(bottom_shell.volume + top_shell.volume), "mm3")
for n, p in (("spreader", SPREADER), ("pad", THERMAL_PAD)):
    print(n, "clash with", {m: round((p & q).volume if (p & q) else 0.0, 2) for m, q in (("top shell", top_shell), ("board", pcb_assy), ("button", btn_cap))}, "to GNSS patch", round(p.distance_to(Pos(0, -15.5, PCB_TOP + 2) * Box(12, 12, 4)), 1), "mm")
print("volumes mm3", {n: round(p.volume) for n, p in (("bottom", bottom_shell), ("top", top_shell), ("spreader", SPREADER), ("pad", THERMAL_PAD), ("button", btn_cap), ("plug", usbc_plug))})
def overlap(a, b):
    x = a.intersect(b)
    return 0.0 if x is None else sum(o.volume for o in (x if isinstance(x, (list, tuple)) else [x]))
print('interference bottom_shell top_shell', round(overlap(bottom_shell, top_shell), 2), 'mm3')
for q in light_pipes:
    print('interference top_shell', q.label, round(overlap(top_shell, q), 2), 'mm3')
