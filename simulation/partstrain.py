# use: partstrain.py RUN...   needs parts.json (partpos.py) and RUN.npz (dirstrain.py) in the current folder
# strain at each part: local linear fit through the board, read at the surface the part sits on, 6.5 kN
import numpy as np, json, sys
parts=json.load(open('parts.json')); runs=sys.argv[1:]; R={}
for n in runs:
    d=np.load(n+'.npz'); c=d['c']; z0,z1=float(d['z0']),float(d['z1'])
    for q in parts:
        x0,x1,y0,y1=q['box']; m=.6
        k=(c[:,0]>x0-m)&(c[:,0]<x1+m)&(c[:,1]>y0-m)&(c[:,1]<y1+m)
        if k.sum()<12: R.setdefault(q['r'],{})[n]=None; continue
        if q['ax']:
            a,b=q['ax']; e=d['ex'][k]*a*a+d['ey'][k]*b*b+d['g'][k]*a*b; E=[e]
        else: E=[d['ex'][k],d['ey'][k]]
        z=c[k,2]-(z0 if q['back'] else z1); w=[]
        for e in E:
            cx,cy=c[k,0]-(x0+x1)/2,c[k,1]-(y0+y1)/2
            A=np.c_[np.ones(k.sum()),z,cx,cy]; w.append(np.linalg.lstsq(A,e,rcond=None)[0][0])
        R.setdefault(q['r'],{})[n]=max(w,key=abs)
info={q['r']:q for q in parts}
def show(t,f):
    print('\n'+t); L=[r for r in R if f(r) and R[r][runs[0]] is not None]; L.sort(key=lambda r:-max(abs(R[r][n] or 0) for n in runs))
    for r in L[:12]:
        q=info[r]; print(f"{r:6}{q['v'][:22]:24}{'battery side' if q['back'] else 'front':13}({(q['box'][0]+q['box'][1])/2:6.1f},{(q['box'][2]+q['box'][3])/2:6.1f}) "+' '.join('   n/a' if R[r][n] is None else f'{R[r][n]:6.0f}' for n in runs))
show('capacitors, along the part (+ = stretch)',lambda r:r[0]=='C'); show('other two-pad parts',lambda r:r[0]!='C' and info[r]['ax']); show('multi-pin parts, larger of x/y',lambda r:not info[r]['ax'])
print('\nno board data:',[r for r in R if R[r][runs[0]] is None])
