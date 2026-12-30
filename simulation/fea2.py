"""Linear-static CalculiX screen of the EPTS shell under a FIFA-style top load.

This is NOT the FIFA impact test (2.25 kg at 5.8 m/s onto a skin surrogate). It loads the
top face with a chosen contact force and supports the skin face on springs, to show where the
shell is stressed and how far the roof moves. Run with the CAD venv python:
    python epts_impact_static.py <enclosure.py> <workdir> [mesh_mm:foundation_k ...]
"""
import sys, os, math, runpy, subprocess, collections
import gmsh
from build123d import export_step

script, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
os.makedirs(work, exist_ok=True)
os.chdir(work)
ns = runpy.run_path(script)
shell = (ns["bottom_shell"] + ns["top_shell"]).clean()      # halves treated as bonded
from build123d import Box, Pos
H, ER = ns["POD_H"], ns["EDGE_R"]; Z0, Z1 = ns['PCB_Z0'], ns['PCB_TOP']
board = Pos(0, ns['PCB_Y_OFF'], (Z0 + Z1) / 2) * Box(ns['PCB_W'], ns['PCB_L'], Z1 - Z0) + Pos(0, -(25.5 + ns['TONGUE_END']) / 2, (Z0 + Z1) / 2) * Box(ns['TONGUE_W'], ns['TONGUE_END'] - 25.5, Z1 - Z0)   # ends at the real board edge, 0.23 mm short of the USB frame
board = board - shell                                       # real FR4 board, joined to the case only where they touch
export_step(shell, "shell.step"); export_step(board, "board.step")
pads = ns.get('rib_pads') or []; E_PAD = float(os.environ.get('EPAD', '5'))      # N/mm2: 5 = soft silicone, 30 = firm TPU
if pads:
    from build123d import Compound
    export_step(Compound(pads), "pads.step")
E_MOD, NU, E_FR4 = 6000.0, 0.35, 22000.0
STRENGTH = 105.0
def run(size, k_found):
    gmsh.initialize(); gmsh.option.setNumber("General.Verbosity", 1)
    a = gmsh.model.occ.importShapes("shell.step"); b = gmsh.model.occ.importShapes("board.step")
    c = gmsh.model.occ.importShapes("pads.step") if pads else []
    out, mp = gmsh.model.occ.fragment([x for x in a if x[0] == 3], [x for x in b if x[0] == 3] + [x for x in c if x[0] == 3]); gmsh.model.occ.synchronize()
    na = len([x for x in a if x[0] == 3]); nb = na + len([x for x in b if x[0] == 3]); SV = {t for m in mp[:na] for d, t in m}; BV = {t for m in mp[na:nb] for d, t in m} - SV; PV = {t for m in mp[nb:] for d, t in m} - SV - BV
    gmsh.option.setNumber("Mesh.MaxNumThreads3D", 1)
    gmsh.option.setNumber("Mesh.MeshSizeMax", size); gmsh.option.setNumber("Mesh.MeshSizeMin", size / 3)
    gmsh.option.setNumber("Mesh.MeshSizeFromCurvature", int(os.environ.get("CURV", 16))); gmsh.option.setNumber("Mesh.SecondOrderLinear", 1)
    gmsh.model.mesh.generate(3); gmsh.model.mesh.setOrder(2)
    tags, xyz, _ = gmsh.model.mesh.getNodes()
    P = {int(t): xyz[3*i:3*i+3] for i, t in enumerate(tags)}
    tets, mat = [], []
    for d, v in gmsh.model.getEntities(3):
        types, etags, enodes = gmsh.model.mesh.getElements(3, v)
        for ty, tg, nd in zip(types, etags, enodes):
            if ty != 11: continue
            for i in range(len(tg)):
                n = [int(q) for q in nd[10*i:10*i+10]]; n[8], n[9] = n[9], n[8]; tets.append(n); mat.append(1 if v in BV else 2 if v in PV else 0)
    assert 0 in mat and 1 in mat and (2 in mat) == bool(pads)
    # boundary faces = tet faces used once, with outward normals
    faces = {}
    for t in tets:
        for (a, b, c, d, m1, m2, m3) in ((0,1,2,3,4,5,6), (0,1,3,2,4,8,7), (1,2,3,0,5,9,8), (0,2,3,1,6,9,7)):
            key = tuple(sorted((t[a], t[b], t[c])))
            if key in faces: faces[key] = None
            else: faces[key] = (t[a], t[b], t[c], t[d], t[m1], t[m2], t[m3])
    top, bot = collections.defaultdict(float), collections.defaultdict(float)
    for f in faces.values():
        if f is None: continue
        a, b, c, d = (P[f[i]] for i in range(4))
        u = [b[i]-a[i] for i in range(3)]; v = [c[i]-a[i] for i in range(3)]
        n = [u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]]
        if sum(n[i]*(d[i]-a[i]) for i in range(3)) > 0: n = [-x for x in n]
        area2 = math.hypot(*n); zc = (a[2]+b[2]+c[2]) / 3
        nz = n[2] / area2
        # flat faces plus the start of the radius, where a flat hammer / the skin would bear
        for cond, store in ((nz > 0.9 and zc > H - 0.6, top), (nz < -0.9 and zc < 0.6, bot)):
            if cond:
                for m in f[4:]: store[m] += area2 / 6     # consistent load for 6-node triangle
    A_top, A_bot = sum(top.values()), sum(bot.values())
    with open("m.inp", "w") as o:
        o.write("*NODE, NSET=ALL\n")
        for t, p in P.items(): o.write(f"{t},{p[0]:.6f},{p[1]:.6f},{p[2]:.6f}\n")
        for flag, nm in ((0, 'SHELL'), (1, 'BOARD')) + (((2, 'PAD'),) if pads else ()):
            o.write(f"*ELEMENT, TYPE=C3D10, ELSET={nm}\n")
            for i, t in enumerate(tets, 1):
                if mat[i-1] == flag: o.write(f"{i}," + ",".join(map(str, t)) + "\n")
        eid = len(tets)
        groups = collections.defaultdict(list)
        for node, a in bot.items():
            groups[max(1, round(a * 20))].append(node)
        KT = float(os.environ.get('KT', '1.1'))      # N/mm3, hammer silicone at peak load (0 = uniform pressure)
        both = [('S', g, n, k_found) for g, n in groups.items()]
        tg = collections.defaultdict(list)
        for node, a in top.items(): tg[max(1, round(a * 20))].append(node)
        if KT: both += [('T', g, n, KT) for g, n in tg.items()]
        for pre, g, nodes, kk in both:
            area = g / 20
            for dof, k in ((3, kk * area), (1, 0.1 * kk * area), (2, 0.1 * kk * area)):
                name = f"{pre}{g}_{dof}"
                o.write(f"*ELEMENT, TYPE=SPRING1, ELSET={name}\n")
                for node in nodes:
                    eid += 1; o.write(f"{eid},{node}\n")
                o.write(f"*SPRING, ELSET={name}\n{dof}\n{k:.6e}\n")
        o.write(f"*MATERIAL, NAME=PCGF\n*ELASTIC\n{E_MOD},{NU}\n*SOLID SECTION, ELSET=SHELL, MATERIAL=PCGF\n*MATERIAL, NAME=FR4\n*ELASTIC\n{E_FR4},0.15\n*SOLID SECTION, ELSET=BOARD, MATERIAL=FR4\n")
        if pads: o.write(f"*MATERIAL, NAME=RUB\n*ELASTIC\n{E_PAD},0.47\n*SOLID SECTION, ELSET=PAD, MATERIAL=RUB\n")
        ar = lambda a: max(1, round(a * 20)) / 20
        # case 1: hammer approaches 1 mm on perfectly flat faces; case 2: correction for the real gap to the flat hammer / skin
        o.write("*STEP\n*STATIC\n*CLOAD\n")
        for n, a in top.items(): o.write(f"{n},3,{-KT * ar(a):.7g}\n")
        o.write("*NODE FILE\nU\n*EL FILE\nS\n*END STEP\n*STEP\n*STATIC\n*CLOAD, OP=NEW\n")
        for n, a in top.items(): o.write(f"{n},3,{KT * ar(a) * max(H - P[n][2], 0):.7g}\n")
        for n, a in bot.items(): o.write(f"{n},3,{-k_found * ar(a) * max(P[n][2], 0):.7g}\n")
        o.write("*NODE FILE\nU\n*EL FILE\nS\n*END STEP\n")
    gmsh.finalize()
    if not os.environ.get("REUSE"): subprocess.run(["ccx", "-i", "m"], check=True, stdout=open("ccx.log", "w"), env={**os.environ, "OMP_NUM_THREADS": "1",   # multithreaded SPOOLES gave different, wrong results run to run
                        "CCX_NPROC_EQUATION_SOLVER": "1"})
    import numpy as np
    ids = sorted(P); ix = {n: i for i, n in enumerate(ids)}; UU, SS = [], []; cur = None
    for line in open("m.frd"):
        if line.startswith(" -4"):
            k = line.split()[1]; cur = None
            if k == "DISP": cur = np.zeros((len(ids), 3)); UU.append(cur)
            if k == "STRESS": cur = np.zeros((len(ids), 6)); SS.append(cur)
        elif line.startswith(" -1") and cur is not None:
            cur[ix[int(line[3:13])]] = [float(line[13+12*i:25+12*i]) for i in range(cur.shape[1])]
        elif line.startswith(" -3"): cur = None
    ta = {n: ar(a) for n, a in top.items()}; ba = {n: ar(a) for n, a in bot.items()}
    R1 = -sum(k_found * a * UU[0][ix[n], 2] for n, a in ba.items()); R2 = -sum(k_found * a * (UU[1][ix[n], 2] + max(P[n][2], 0)) for n, a in ba.items())
    print(f"mesh {size}, KT {KT}, KB {k_found}: {len(ids)} nodes, shell {ns['bottom_shell'].volume + ns['top_shell'].volume:.0f} mm3", flush=True)
    # yielding run: 6.5 kN, then on to 8 kN
    t = open("m.inp").read(); y0, y1, b = 55.0, STRENGTH, 45.0; pts = [0, .002, .005, .01, .02, .03, .045, .0625, .5]
    cur = "".join(f"{y0 + (y1 - y0) * (1 - math.exp(-b * p)) / (1 - math.exp(-b * .0625)) if p < .06 else y1 + (p - .0625):.2f},{p}\n" for p in pts)
    h = t.split("*STEP\n")[0].replace("*SOLID SECTION, ELSET=SHELL", "*PLASTIC\n" + cur + "*SOLID SECTION, ELSET=SHELL"); os.makedirs("pl", exist_ok=True)
    with open("pl/m.inp", "w") as o:
        o.write(h)
        for F in (6500, 8000):
            al = (F - R2) / R1
            o.write("*STEP, NLGEOM, INC=80\n*STATIC\n0.34,1.,0.001,0.34\n*CLOAD, OP=NEW\n")
            for n, a in ta.items(): o.write(f"{n},3,{-KT * a * (al - max(H - P[n][2], 0)):.7g}\n")
            for n, a in ba.items(): o.write(f"{n},3,{-k_found * a * max(P[n][2], 0):.7g}\n")
            o.write("*NODE FILE, FREQUENCY=99\nU\n*EL PRINT, ELSET=SHELL, FREQUENCY=99\nPEEQ\n*EL PRINT, ELSET=BOARD, FREQUENCY=99\nS\n*END STEP\n")
    if not os.environ.get("REUSE"): subprocess.run(["ccx", "-i", "m"], cwd="pl", stdout=open("pl/ccx.log", "w"), env={**os.environ, "OMP_NUM_THREADS": "1", "CCX_NPROC_EQUATION_SOLVER": "1"})
    us, pe, bs, cur = [], [], [], None
    for l in open("pl/m.frd"):
        if l.startswith(" -4") and "DISP" in l: cur = np.zeros((len(ids), 3)); us.append(cur)
        elif l.startswith(" -3"): cur = None
        elif l.startswith(" -1") and cur is not None: cur[ix[int(l[3:13])]] = [float(l[13+12*i:25+12*i]) for i in range(3)]
    for l in open("pl/m.dat"):
        q = l.split()
        if not q: continue
        if q[0].isdigit(): cur.append([float(x) for x in q]); continue
        if l.strip().startswith(("S T E P", "INCREMENT")): continue
        cur = []; (bs if "stress" in l else pe).append(cur)      # heading line
    X = np.array([P[n] for n in ids]); cen = lambda e: np.mean([P[n] for n in tets[int(e) - 1][:4]], axis=0); vol = np.zeros(len(tets) + 1)
    for i, t in enumerate(tets, 1):
        p = [np.array(P[n]) for n in t[:4]]; vol[i] = abs(np.dot(np.cross(p[1] - p[0], p[2] - p[0]), p[3] - p[0])) / 6
    for F, U, p, s in zip((6500, 8000), us, pe, bs):
        p, s, w = np.array(p), np.array(s), U[:, 2]; o = np.argsort(-p[:, 2]); vv = vol[p[:, 0].astype(int)] / 4; ax, ay = abs(X[:, 0]), X[:, 1]
        react = -(sum(k_found * a * (U[ix[n], 2] + max(P[n][2], 0)) for n, a in ba.items()))
        hot = {}
        for q in o[:400]: hot.setdefault(tuple(int(round(c / 3) * 3) for c in cen(p[q, 0])), (round(p[q, 2] * 100, 1), tuple(round(float(c), 1) for c in cen(p[q, 0]))))
        fl = w[(abs(X[:, 2] - ns['FLOOR_T']) < .02) & (ax < 11) & (ay > 5) & (ay < 24)].max(); bb = w[(abs(X[:, 2] - Z0) < .02) & (ax < 10.2) & (ay > 5) & (ay < 24)].min()
        zr = H - ns['ROOF_T'] + .7; an = w[(abs(X[:, 2] - zr) < .02) & (ax < 6.2) & (ay > -21.7) & (ay < -9.3)].min(); bt = w[(abs(X[:, 2] - Z1) < .02) & (ax < 6.2) & (ay > -21.7) & (ay < -9.3)].max()
        nu = .15; ex, ey = (s[:, 2] - nu * (s[:, 3] + s[:, 4])) / E_FR4, (s[:, 3] - nu * (s[:, 2] + s[:, 4])) / E_FR4; ee = np.maximum(abs(ex), abs(ey)) * 1e6; inn = np.array([abs(cen(e)[0]) < 13.5 for e in s[:, 0]])
        print(f"RESULT {F/1e3} kN (balance {react:.0f} N): plastic strain max {p[o[0], 2]:.1%}, volume >4%: {vv[p[:, 2] > .04].sum():.2f} mm3, >6%: {vv[p[:, 2] > .06].sum():.2f} mm3 | battery gap loss {fl - bb:.2f} antenna gap loss {bt - an:.2f} | board strain 99% {np.percentile(ee[inn], 99):.0f} max {ee[inn].max():.0f} ue, clamp stress max {abs(s[:, 4]).max():.0f} MPa")
        print("   hot", list(hot.values())[:7], flush=True)
    if len(us) < 2: print("DID NOT FINISH", open("pl/m.sta").read().split("\n")[-2])

if __name__ == "__main__":
    for size, k in [tuple(map(float, a.split(":"))) for a in sys.argv[3:]]: run(size, k)
