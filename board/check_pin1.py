import pcbnew as p,glob,math
b=p.LoadBoard(glob.glob(__file__.rsplit('/',1)[0]+'/*.kicad_pcb' if '/' in __file__ else '*.kicad_pcb')[0]);T=p.ToMM
# pin order from the data sheets (1..n), names as used on the footprint
O={'U3':'EN MODE AGND FB PG VOUT L2 GND L1 VIN','U10':'VIN GND ON CT QOD VOUT','D2':'VIN GND ~CE N/C ST VOUT','D1':'I/O1 GND I/O2 I/O2 VBUS I/O1',
'U2':'CTG CELL VDD GND ~{ALRT} QSTRT SCL SDA','U8':'SDO NC NC INT1 VDDIO GNDIO GND VDD INT2 NC NC CSB SCX SDX',
'U9':'GND TXD RXD TIMEPULSE EXTINT V_BCKP V_IO VCC ~RESET~ GND RF_IN GND LNA_EN VCC_RF VIO_SEL SDA SCL ~SAFEBOOT~'}
for n in('U1','U11','U12'): O[n]=' '.join(map(str,range(1,{'U1':18,'U11':12,'U12':16}[n]+1)))
for r,o in O.items():
    f=b.FindFootprintByReference(r); c=f.GetPosition(); m=-1 if f.IsFlipped() else 1   # view from the side the chip sits on
    P=[]
    for q in f.Pads():
        if q.GetNumber()=='EP': continue
        P.append((q.GetNumber(),m*T(q.GetPosition().x-c.x),-T(q.GetPosition().y-c.y)))
    seq={}
    for n,x,y in P: seq.setdefault(n,[]).append((x,y))
    if r in('U1',): P=[(n,sum(a for a,_ in v)/len(v),sum(a for _,a in v)/len(v)) for n,v in seq.items()]
    P.sort(key=lambda t:math.atan2(t[2],t[1]))              # counter-clockwise seen from above the chip
    names=[t[0] for t in P]; want=o.split(); k=len(want)
    ok=[i for i in range(len(names)) if names[i:]+names[:i]==want]; cw=[i for i in range(k) if (names[::-1][i:]+names[::-1][:i])==want]
    p1=P[ok[0]] if ok else None
    print(r,f.GetValue()[:16],'BOTTOM' if f.IsFlipped() else 'TOP','order OK' if ok else 'MIRRORED' if cw else 'MISMATCH '+' '.join(names),'pin 1 seen from chip side at (%.2f right, %.2f up)'%p1[1:] if p1 else '')
