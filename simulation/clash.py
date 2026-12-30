import sys
from build123d import import_step
r=import_step(sys.argv[1]); L=[]
def walk(n):
    ch=list(getattr(n,'children',[]) or [])
    if ch: [walk(c) for c in ch]
    else: L.append((n.label or '?',n))
walk(r)
b=r.bounding_box(); print('ALL',b.min,b.max,b.size)
for n,s in L:
    q=s.bounding_box(); print('%-34s vol %8.1f  x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f solids %d'%(n[:34],s.volume,q.min.X,q.max.X,q.min.Y,q.max.Y,q.min.Z,q.max.Z,len(s.solids())))
for i in range(len(L)):
    for j in range(i+1,len(L)):
        a,c=L[i][1].bounding_box(),L[j][1].bounding_box()
        if any(min(getattr(a.max,k),getattr(c.max,k))<=max(getattr(a.min,k),getattr(c.min,k)) for k in 'XYZ'): continue
        v=0; bb=[]
        for s1 in L[i][1].solids():
            for s2 in L[j][1].solids():
                x=s1.intersect(s2)
                if x is None: continue
                for o in (x if isinstance(x,(list,tuple)) or hasattr(x,'__iter__') and not hasattr(x,'volume') else [x]):
                    if o.volume>1e-3: v+=o.volume; bb+=[(round(t.volume,2),[round(z,2) for z in (*t.bounding_box().min,*t.bounding_box().max)]) for t in o.solids()]
        if v>.005: print('CLASH %s <-> %s %.2f mm3'%(L[i][0],L[j][0],v), sorted(bb,reverse=True)[:8])
