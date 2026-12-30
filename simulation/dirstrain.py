# board stretch at 6.5 kN at the board surface, split by direction: x = across the pod, y = along it. use: dirstrain.py RUN out.npz
import sys,numpy as np
n=sys.argv[1]; P,T,sec={},{},None
for l in open(n+'/w/pl/m.inp'):
    if l[0]=='*':
        if sec=='T' and 'C3D10' not in l: break
        sec='N' if l.startswith('*NODE,') else 'T' if 'BOARD' in l else 'X'; continue
    q=l.split(',')
    if sec=='N': P[int(q[0])]=[float(x) for x in q[1:4]]
    elif sec=='T': T[int(q[0])]=[int(x) for x in q[1:5]]
rows=[]; k=-1; on=False
for l in open(n+'/w/pl/m.dat'):
    q=l.split()
    if not q: continue
    if q[0].isdigit():
        if on and k==0: rows.append([float(x) for x in q])
    elif 'stress' in l:
        k+=1; on=True
        if k: break
    else: on=False
s=np.array(rows); W=np.full((4,4),.1381966)+np.eye(4)*.4472136
c=np.array([W[int(i)-1]@np.array([P[a] for a in T[int(e)]]) for e,i in s[:,:2]]); E=22000.
ex=1e6*(s[:,2]-.15*(s[:,3]+s[:,4]))/E; ey=1e6*(s[:,3]-.15*(s[:,2]+s[:,4]))/E; gxy=1e6*s[:,5]*2*1.15/E
z=[p[2] for t in T.values() for p in (P[a] for a in t)]; np.savez(sys.argv[2],c=c,ex=ex,ey=ey,g=gxy,z0=min(z),z1=max(z)); print(n,len(s),round(min(z),2),round(max(z),2))
