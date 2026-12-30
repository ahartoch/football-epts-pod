"""Steady-state CalculiX heat transfer (C3D10) of the closed pod, then thermal-expansion stress in the shell.
Units: W, mm, K, N, MPa.  usage: therm.py <enclosure.py> <workdir> [mesh_mm]"""
import sys,os,math,runpy,subprocess,collections,json
import gmsh
from concurrent.futures import ThreadPoolExecutor
from build123d import *
script,work=map(os.path.abspath,sys.argv[1:3]); SZ=float(sys.argv[3]) if len(sys.argv)>3 else 2.0
os.makedirs(work,exist_ok=True); os.chdir(work); ns=runpy.run_path(script)
Z0,TOP=ns['PCB_Z0'],ns['PCB_TOP']; bx=lambda x0,y0,z0,x1,y1,z1:Pos((x0+x1)/2,(y0+y1)/2,(z0+z1)/2)*Box(x1-x0,y1-y0,z1-z0)
shell=(ns['bottom_shell']+ns['top_shell']).clean()
B={'PCB':(bx(-15.5,-25.5,Z0,15.5,24.5,TOP)+bx(-12.5,-36.9,Z0,12.5,-25.5,TOP)).clean(),'U4':bx(-10.19,5.0,Z0-3.2,7.81,30.5,Z0),'U9':bx(-13.04,-22.3,Z0-2.5,-3.34,-12.2,Z0),
   'U3':bx(7.2,-2.4,Z0-1.0,9.6,-.1,Z0),'U1':bx(6.9,-14.4,Z0-.5,7.9,-12.4,Z0),'AE1':bx(-6,-21.5,TOP,6,-9.5,TOP+4),'BAT':ns['battery_sled']}
# (condition k W/mm/K)  in-plane, through-plane for the PCB: two solid 17.5 um planes only
K={'PCB':(.012,.0004),'U4':.005,'U9':.005,'U3':.03,'U1':.1,'AE1':.003,'BAT':.001,'AIR':.00006,'SHELL':.00025,'PAD':.003,'SPR':.2}
rest=ns['OUTER']-shell
for v in B.values(): rest=rest-v
export_step(shell,'t_shell.step'); export_step(rest,'t_air.step')
for n,v in B.items(): export_step(v,'t_%s.step'%n)
gmsh.initialize(); gmsh.option.setNumber('General.Verbosity',1); occ=gmsh.model.occ; own=[]; inp=[]
for n in ['SHELL','AIR']+list(B):
    for t in occ.importShapes('t_shell.step' if n=='SHELL' else 't_air.step' if n=='AIR' else 't_%s.step'%n): 
        if t[0]==3: inp.append(t); own.append(n)
_,mp=occ.fragment(inp[:1],inp[1:]); occ.synchronize(); mat={}
for n,o in zip(own,mp):
    for d,t in o:
        if d==3 and (t not in mat or mat[t]=='AIR'): mat[t]=n
gmsh.option.setNumber('Mesh.MeshSizeMax',SZ); gmsh.option.setNumber('Mesh.MeshSizeMin',.3); gmsh.option.setNumber('Mesh.MeshSizeFromCurvature',8); gmsh.option.setNumber('Mesh.SecondOrderLinear',1); gmsh.option.setNumber('Mesh.Algorithm3D',1)
for t,n in mat.items():
    if n in('U1','U3'): gmsh.model.mesh.setSize(gmsh.model.getBoundary([(3,t)],False,False,True),.4)
ok=False
for a2,a3,sz,cv in ((6,1,SZ,8),(5,1,SZ*.8,12),(6,10,SZ*.8,12),(5,10,SZ,16),(1,1,SZ*.7,16),(6,1,SZ*.6,20)):
    try:
        gmsh.model.mesh.clear(); gmsh.option.setNumber('Mesh.Algorithm',a2); gmsh.option.setNumber('Mesh.Algorithm3D',a3); gmsh.option.setNumber('Mesh.MeshSizeMax',sz); gmsh.option.setNumber('Mesh.MeshSizeFromCurvature',cv)
        gmsh.model.mesh.generate(3); ok=True; print('mesh options',a2,a3,sz,cv,flush=True); break
    except Exception as ex: print('mesh retry',(a2,a3,sz,cv),str(ex)[:90],flush=True)
if not ok: raise SystemExit('no mesh')
gmsh.model.mesh.setOrder(2)
tg,xyz,_=gmsh.model.mesh.getNodes(); P={int(t):xyz[3*i:3*i+3] for i,t in enumerate(tg)}; T=[]; M=[]
for vt,n in mat.items():
    ty,_,nd=gmsh.model.mesh.getElements(3,vt)
    for a,c in zip(ty,nd):
        assert a==11
        for i in range(0,len(c),10):
            e=[int(v) for v in c[i:i+10]]; e[8],e[9]=e[9],e[8]; T.append(e); M.append(n)
gmsh.finalize()
def vol(e):
    a,b,c,d=(P[e[i]] for i in range(4)); u,v,w=b-a,c-a,d-a; return abs(u[0]*(v[1]*w[2]-v[2]*w[1])-u[1]*(v[0]*w[2]-v[2]*w[0])+u[2]*(v[0]*w[1]-v[1]*w[0]))/6
V=collections.defaultdict(float)
for e,m in zip(T,M): V[m]+=vol(e)
want={n:v.volume for n,v in B.items()}; want['SHELL']=shell.volume; want['AIR']=rest.volume
for n in want: assert abs(V[n]-want[n])<.03*want[n]+.05,('volume mismatch',n,V[n],want[n])
F={}
for i,e in enumerate(T,1):
    for k,(a,b,c,d) in enumerate(((0,1,2,3),(0,3,1,2),(1,3,2,0),(2,3,0,1)),1):
        key=tuple(sorted((e[a],e[b],e[c]))); F[key]=None if key in F else (i,k,e[a],e[b],e[c],e[d])
ext=[]
for f in F.values():
    if f:
        a,b,c,d=(P[x] for x in f[2:]); u,v=b-a,c-a; n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        if sum(n[i]*(d-a)[i] for i in range(3))>0: n=[-x for x in n]
        A=math.hypot(*n); ext.append((f[0],f[1],f[2:5],A/2,n[2]/A))
print('nodes',len(P),'C3D10',len(T),'outer area mm2',round(sum(x[3] for x in ext)),'heat path bodies',{k:round(v) for k,v in V.items()},flush=True)
# name: (heat W per body, air C, h side/top, bottom sink C, h bottom, solar W/mm2 absorbed)   h in W/mm2/K
RUN={'PCB':.065,'U4':.20,'U9':.05,'U3':.035}
CASES={'match_20C':(RUN,20,12e-6,34,12e-6,0),'match_40C_full_sun':(RUN,40,12e-6,36,12e-6,1000e-6*.30),'light_40C_moving':(RUN,40,25e-6,36,12e-6,1000e-6*.30),
}
def write_mesh(o,sel=None):
    ids=[i for i,m in enumerate(M,1) if sel is None or m in sel]; nn={x for i in ids for x in T[i-1]}
    o.write('*NODE, NSET=ALL\n'); [o.write('%d,%.6f,%.6f,%.6f\n'%(n,*P[n])) for n in sorted(nn)]
    for g in sorted({M[i-1] for i in ids}):
        o.write('*ELEMENT, TYPE=C3D10, ELSET=%s\n'%g); [o.write('%d,'%i+','.join(map(str,T[i-1]))+'\n') for i in ids if M[i-1]==g]
    return nn
def ccx(j):
    subprocess.run(['ccx','-i',j],check=True,stdout=open(j+'.log','w'),env={**os.environ,'OMP_NUM_THREADS':'1','CCX_NPROC_EQUATION_SOLVER':'1'})
def frd(j,key):
    D={};m=None
    for l in open(j+'.frd'):
        if l.startswith(' -4'): m=l.split()[1]
        elif l.startswith(' -1') and m==key: D[int(l[3:13])]=[float(l[13+12*i:25+12*i]) for i in range((len(l.rstrip())-13)//12)]
        elif l.startswith(' -3'): m=None
    return D
def solve(nm):
    q,ta,h,tb,hb,sun=CASES[nm]; j='th_'+nm
    with open(j+'.inp','w') as o:
        write_mesh(o)
        for g in V:
            o.write('*MATERIAL, NAME=M%s\n'%g+('*CONDUCTIVITY, TYPE=ORTHO\n%g,%g,%g\n'%(K[g][0],K[g][0],K[g][1]) if g=='PCB' else '*CONDUCTIVITY\n%g\n'%K[g])+'*SOLID SECTION, ELSET=%s, MATERIAL=M%s\n'%(g,g))
        o.write('*INITIAL CONDITIONS, TYPE=TEMPERATURE\nALL,%g\n*STEP\n*HEAT TRANSFER, STEADY STATE\n*DFLUX\n'%ta)
        for g,w in q.items(): o.write('%s,BF,%.6e\n'%(g,w/V[g]))
        if sun: [o.write('%d,S%d,%.6e\n'%(e,k,sun*nz)) for e,k,_,A,nz in ext if nz>.01]
        o.write('*FILM\n'); [o.write('%d,F%d,%g,%g\n'%((e,k,tb,hb) if nz<-.9 else (e,k,ta,h))) for e,k,_,A,nz in ext]
        o.write('*NODE FILE\nNT\n*END STEP\n')
    ccx(j); t={n:v[0] for n,v in frd(j,'NDTEMP').items()}
    mid=lambda f:None
    byel={}; 
    qin=sum(q.values())+(sum(sun*nz*A for _,_,_,A,nz in ext if nz>.01) if sun else 0); out=0
    for e,k,c,A,nz in ext:
        m=T[e-1]; pr={(0,1):4,(1,2):5,(0,2):6,(0,3):7,(1,3):8,(2,3):9}; loc=sorted(m.index(x) for x in c)
        tm=sum(t[m[pr[p]]] for p in((loc[0],loc[1]),(loc[1],loc[2]),(loc[0],loc[2])))/3; s,hh=(tb,hb) if nz<-.9 else (ta,h); out+=hh*A*(tm-s)
    r={'heat_in_W':round(qin,3),'heat_out_W':round(out,3)}
    for g in V:
        z=[t[x] for x in {x for e,m in zip(T,M) if m==g for x in e}]; r[g]=(round(min(z),1),round(sum(z)/len(z),1),round(max(z),1))
    sk=[t[x] for e,k,c,A,nz in ext if nz<-.9 for x in c]; r['skin_face']=(round(min(sk),1),round(sum(sk)/len(sk),1),round(max(sk),1)); return nm,r,t
with ThreadPoolExecutor(4) as ex: R=list(ex.map(solve,CASES))
for nm,r,_ in R: print(nm,json.dumps(r),flush=True)
# expansion stress in the shell, hottest field, 23 C stress-free, statically determinate support
t=[x for x in R if x[0]=='match_40C_full_sun'][0][2]
def expand(a):
    nm,E,nu,al=a; j='ex_'+nm
    with open(j+'.inp','w') as o:
        nn=write_mesh(o,{'SHELL'}); lo=[n for n in nn if P[n][2]<.01]; a1=min(lo,key=lambda n:P[n][0]+P[n][1]); a2=max(lo,key=lambda n:P[n][0]-P[n][1]); a3=max(lo,key=lambda n:P[n][1])
        # 3-2-1 support: a1 xyz, a2 yz, a3 z
        o.write('*MATERIAL, NAME=S\n*ELASTIC\n%g,%g\n*EXPANSION, ZERO=23\n%g\n*SOLID SECTION, ELSET=SHELL, MATERIAL=S\n*INITIAL CONDITIONS, TYPE=TEMPERATURE\nALL,23\n*BOUNDARY\n%d,1,3\n%d,2,3\n%d,3,3\n*STEP\n*STATIC\n*TEMPERATURE\n'%(E,nu,al,a1,a2,a3))
        [o.write('%d,%.4f\n'%(n,t[n])) for n in nn]; o.write('*NODE FILE\nU\n*EL FILE\nS\n*END STEP\n')
    ccx(j); vm=sorted(math.sqrt(.5*((s[0]-s[1])**2+(s[1]-s[2])**2+(s[2]-s[0])**2)+3*(s[3]**2+s[4]**2+s[5]**2)) for s in frd(j,'STRESS').values()); U=frd(j,'DISP')
    span=lambda i:max(P[n][i]+U[n][i] for n in U)-min(P[n][i]+U[n][i] for n in U)-(max(P[n][i] for n in U)-min(P[n][i] for n in U))
    return nm,'vM99.9 %.2f MPa, max %.2f MPa, growth L %.3f W %.3f H %.3f mm'%(vm[int(.999*len(vm))],vm[-1],span(1),span(0),span(2))
with ThreadPoolExecutor(2) as ex:
    for x in ex.map(expand,(('GFPC',8000,.35,3e-5),('PC',2300,.38,6.8e-5))): print('expansion',*x,flush=True)
