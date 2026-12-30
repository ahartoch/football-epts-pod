import pcbnew as p,glob,json
G=json.load(open('bmap.json')); b=p.LoadBoard(glob.glob('../board/*.kicad_pcb')[0]); o=[]
for f in b.GetFootprints():
    r=f.GetReference()
    if r[0] in 'CUL':
        x,y=p.ToMM(f.GetPosition().x)-29.19,46.7-p.ToMM(f.GetPosition().y); v=G.get(f'{int(x//3*3)},{int(y//3*3)}',0); o.append((round(v),r,f.GetValue()[:14],round(x,1),round(y,1)))
o.sort(reverse=True); print(len([1 for q in o if q[0]>2000]),'parts above 2000 ue at 6.5 kN'); print(*o[:14],sep='\n')
