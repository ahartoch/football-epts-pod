# use: hotvol.py RUN...   shell volume above each plastic-strain level, and the separate spots above 5 % at 8 kN
import sys,numpy as np
for n in sys.argv[1:]:
    P,T,sec={},{},None
    for l in open(n+'/w/pl/m.inp'):
        if l[0]=='*':
            if sec=='T' and 'C3D10' not in l: break
            sec='N' if l.startswith('*NODE,') else 'T' if 'SHELL' in l else 'X'; continue
        q=l.split(',')
        if sec=='N': P[int(q[0])]=[float(x) for x in q[1:4]]
        elif sec=='T': T[int(q[0])]=[int(x) for x in q[1:5]]
    B=[];cur=None
    for l in open(n+'/w/pl/m.dat'):
        q=l.split()
        if not q: continue
        if q[0].isdigit():
            if cur is not None: cur.append((int(q[0]),float(q[2])))
        elif 'stress' in l: cur=None
        elif 'S T E P' in l or 'INCREMENT' in l: pass
        else: cur=[];B.append(cur)
    vol=lambda e:abs(np.linalg.det(np.array([np.subtract(P[T[e][i]],P[T[e][0]]) for i in(1,2,3)])))/6
    for F,b in zip((6.5,8),[x for x in B if x]):
        h=[(v,e) for e,v in b if v>.04]; s=lambda t:sum(vol(e)/4 for v,e in h if v>t)
        spots={}
        for v,e in sorted(h,reverse=True):
            if v<.05: break
            c=np.mean([P[i] for i in T[e]],0)
            for k in spots:
                if np.linalg.norm(np.array(k)-c)<3: spots[k][1]+=vol(e)/4; break
            else: spots[tuple(round(float(x),1) for x in c)]=[round(v*100,1),vol(e)/4]
        print(n,F,'kN mm3 >4%%: %.2f >6%%: %.3f >10%%: %.4f'%(s(.04),s(.06),s(.1)),'| >5%% spots:',{k:(v[0],round(v[1],3)) for k,v in list(spots.items())[:8]})
