# run with KiCad's python: partpos.py BOARD.kicad_pcb parts.json
import pcbnew as p, json, math, sys
b=p.LoadBoard(sys.argv[1]); o=[]
for f in b.GetFootprints():
    pads=[q for q in f.Pads()]
    if not pads: continue
    pos=[(p.ToMM(q.GetPosition().x)-29.19,46.7-p.ToMM(q.GetPosition().y)) for q in pads]
    ax=None
    if len(pads)==2:
        dx,dy=pos[1][0]-pos[0][0],pos[1][1]-pos[0][1]; L=math.hypot(dx,dy); ax=(dx/L,dy/L)
    xs=[a for a,_ in pos]; ys=[a for _,a in pos]
    o.append(dict(r=f.GetReference(),v=f.GetValue(),back=f.IsFlipped(),ax=ax,box=(min(xs),max(xs),min(ys),max(ys))))
json.dump(o,open(sys.argv[2],'w')); print(len(o))
