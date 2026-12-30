import sys,numpy as np,json
n=sys.argv[1]; P,T,sec={},{},None
for l in open(n+'/w/pl/m.inp'):
    if l[0]=='*':
        if sec=='T' and 'C3D10' not in l: break
        sec='N' if l.startswith('*NODE,') else 'T' if 'BOARD' in l else 'X'; continue
    q=l.split(',')
    if sec=='N': P[int(q[0])]=[float(x) for x in q[1:4]]
    elif sec=='T': T[int(q[0])]=[int(x) for x in q[1:5]]
rows=[];k=-1
for l in open(n+'/w/pl/m.dat'):
    q=l.split()
    if not q: continue
    if q[0].isdigit():
        if on and k==0: rows.append([float(x) for x in q])
    elif 'stress' in l: k+=1; on=True
    else: on=False
s=np.array(rows); E=22000; e=1e6*np.maximum(abs(s[:,2]-.15*(s[:,3]+s[:,4])),abs(s[:,3]-.15*(s[:,2]+s[:,4])))/E
c=np.array([np.mean([P[i] for i in T[int(a)]],axis=0) for a in s[:,0]]); G={}
for (x,y,z),v in zip(c,e): g=(int(np.floor(x/3)*3),int(np.floor(y/3)*3)); G[g]=max(G.get(g,0),v)
json.dump({f'{a},{b}':v for (a,b),v in G.items()},open('bmap.json','w'))
print('6.5 kN peak board strain, 3 mm cells (x1000 ue); columns x=',list(range(-18,16,3)))
for y in range(24,-40,-3): print('%4d'%y,' '.join('%4.1f'%(G[(x,y)]/1000) if (x,y) in G else '   .' for x in range(-18,16,3)))
