"""Backgrounds: sky, clouds, cliffs, colossi, causeway and the four palettes.

The sky is cut into chunks of 128 pixels. A chunk fits any place whose index has
the same remainder when divided by 4, so a short set of chunks makes a long stage.
"""
import os, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../tools'))
import numpy as np, make_dragon_lake_art as A
from ramps import ramp, SIZES, FIRST; from r3 import *; from fxnoise import fbm; from colossi import face, hand
order=[('sky',40),('far',16),('near',16),('water',32),('ground',22)]+[(k,n) for k,n in SIZES.items()]
RM={};i=1
for k,n in order: RM[k]=(i,n); i+=n
RM['star']=(255,1); assert i<=256 and all(RM[k][0]==FIRST[k] for k in FIRST),i
A.RAMPS=RM; W=512; H=124; A.rng=np.random.default_rng(21); dither=A.dither; ev=A.even
TIMES=[ # sky from the top to the horizon, far stone, near stone, darkest water, floor
 (['#0b1838','#16405e','#3d8088','#a8b490','#f0b470','#ffd890','#fff4c8'],['#34566c','#5c7a80','#98a088','#e0c890','#fff0c0'],['#081024','#1c3044','#44545c','#8a8068','#dcb87c','#fff0b8'],['#06182a','#1e4450','#5c7468'],['#0a0c20','#2a2a40','#5e5458','#a88a6c','#f0cc90']),
 (['#140c34','#3a1c5c','#7c3468','#c85860','#f08c58','#ffc074','#ffe8b0'],['#4a3460','#744a6c','#b06c6c','#eca878','#ffe0b0'],['#0e0a24','#281c40','#543a54','#94605c','#e09c6c','#ffdca0'],['#100c2c','#3a2448','#78485c'],['#0c0a20','#2c2040','#604658','#ac7464','#f8b880']),
 (['#040a24','#08204a','#10446c','#2c7488','#6cacA4','#a8d8c0','#e8fff0'],['#183858','#2c5c78','#5c8c98','#a0ccc4','#e4fff0'],['#040a1c','#0c2038','#244458','#507c84','#94c0b4','#e0fce0'],['#04102a','#0c3450','#2c6470'],['#060a1e','#142440','#34485c','#6c8890','#c0dcd0']),
 (['#1c1c50','#38407c','#6c6ca4','#b490b0','#f0b0a8','#ffd4b4','#fff4e0'],['#4c5480','#7c7c9c','#b8a0a8','#f0ccb4','#fff0dc'],['#101230','#2c3054','#5c5870','#a08484','#e8bc9c','#fff0d0'],['#101c40','#344868','#7c7c8c'],['#0e0e28','#302e4c','#665a68','#b0908c','#f8d4b4'])]
POS=(0,.22,.45,.62,.78,.9,1)
WET=np.array([.64,.74,.80])
def palette(t): return colors(TIMES[t])
def colors(time):
    """The palette for the stops of one time of day."""
    s,f,n,w,g=time; p=np.zeros((256,3)); put=lambda n,c:p.__setitem__(slice(RM[n][0],RM[n][0]+RM[n][1]),c)
    sk=A.ramp(list(zip(POS,s)),40); put('sky',sk)
    put('far',A.ramp(ev(*f),16)); put('near',A.ramp(ev(*n),16)); mir=sk[::-1][np.linspace(0,39,24).astype(int)]*WET; put('water',np.vstack([mir,A.ramp(ev(*w),8)])); put('ground',A.ramp(ev(*g),22))
    for n in('ivory','teal','gold','crimson','violet','steel','fire2','glass','smoke','blue','green','pink','stone'): put(n,ramp(n,RM[n][1]))
    p[255]=(255,255,255); return (np.clip(p,0,255)/255*63+.5).astype(np.uint8)
def base():
    t=np.linspace(0,1,H)[:,None]; val=np.repeat(t**1.15*.93,W,1)
    streak=A.fractal(H*2,W,20,4,5)[:H]; val=val+np.clip((streak-.52)*1.6,-.05,.3)*np.sin(np.pi*t)**1.5*.55
    rng=np.random.default_rng(11); xs=np.arange(W)
    for b0,sc,n,lo,hi in((112,.55,5,.60,1.0),(118,1.0,4,.40,1.04)):          # cumulus banks, far to near
        for b in range(n):
            cx=(b+.5+rng.uniform(-.25,.25))*W/n; ww=rng.uniform(38,62)*sc*1.15; hh=rng.uniform(46,72)*sc; z=np.full((H,W),-1.)
            for k in range(170):
                u=rng.uniform(-.92,.92); lim=(1-abs(u)**1.7); v=rng.uniform(0,1)**.8*lim; r=(rng.uniform(5,13)*(1.1-.5*v))*sc**.7
                dx=(xs-(cx+u*ww)+W/2)%W-W/2; dy=np.arange(H)-(b0-v*hh); rr=(dx[None]**2+dy[:,None]**2)/r**2; z=np.maximum(z,np.where(rr<1,np.sqrt(np.clip(1-rr,0,1))*r+(1-abs(u))*7,-1))
            n1=A.fractal(H,W,18,60,4); bl=lambda q:(q+np.roll(q,1,0)+np.roll(q,-1,0)+np.roll(q,1,1)+np.roll(q,-1,1))/5
            z=np.where(z>0,z,0); zz=bl(bl(bl(z)))*.8+z*.2; z2=np.where(z>0,zz*.75+(n1-.5)*7*sc,-1); gx=(np.roll(z2,-1,1)-np.roll(z2,1,1))/2; gy=(np.roll(z2,-1,0)-np.roll(z2,1,0))/2; q=np.sqrt(gx*gx+gy*gy+1)
            l=np.clip((gx*-.62+gy*.62+.62)/q,0,1); hgt=np.clip((b0-np.arange(H))[:,None]/hh,0,1); v=lo+.08+(hi-lo-.08)*l*(.5+.6*hgt)
            fade=np.clip((b0+2-np.arange(H))[:,None]/12,0,1); m=(z2>1.2); val=np.where(m,v*fade+val*(1-fade),val)
    img=dither(val,'sky',1.0)
    f=A.fractal(8,W,2,14,6,ridged=True)[0]; top=(H-1-(4+f**1.5*34)).astype(int)                # distant sea cliffs
    sh=np.clip(.55-(np.roll(f,-1)-np.roll(f,1))*7,0,1); Y=np.arange(H)[:,None]; tex=A.fractal(H,W,30,90,3)
    col=dither(np.tile(sh,(H,1))*.62+.12+(tex-.5)*.35+.22*(Y>H-9)*((Y-H+9)/9),'far'); m=Y>=top[None]; img[m]=col[m]; return img
def stamp(img,parts,size,x,name,seed,waterfade=10,**k):
    """Draws a stone model into a chunk, standing in the lake at column x."""
    gain,lift=(.80,.16) if name=='far' else (.94,.03); of=np.random.default_rng(seed).uniform(0,9,3)
    def bump(v,p,mats,which):
        a=fbm(p*3.1+of+8); b=fbm(p*np.array([1.3,7,1.3])+of+20); c=abs(fbm(p*1.9+of+31)-.5); v=v*(.72+.55*a)*(.86+.28*b); return np.where(c<.022,v*.45,v)
    om,ov=render(parts,size,bump=bump,rim=.55,**k); w,h=size; s=om!=None
    yy=np.arange(h)[:,None]; v=ov*gain+lift+np.clip((yy-(h-waterfade))/waterfade,0,1)*(.30 if name=='far' else .12)
    c=np.zeros((h,w),np.uint8); pat=dither(np.pad(v,((0,(4-h%4)%4),(0,(4-w%4)%4))),name,.8)[:h,:w]; c[s]=pat[s]
    p=np.pad(s,1); edge=s&~(p[:-2,1:-1]&p[1:-1,:-2]&p[1:-1,2:])
    if name=='near': c[edge&(v<.45)]=RM[name][0]+1
    assert 0<=x and x+w<=128,(x,w); t=img[H-h:,x:x+w]; t[c>0]=c[c>0]
S='stone'
def arches(n): return [(cut(box((0,0,0),(n*.62,1.25,.3)),lambda p:np.maximum(np.where(p[...,1]>.35,np.hypot((p[...,0]+n*.62)%1.24-.62,p[...,1]-.35)-.43,abs((p[...,0]+n*.62)%1.24-.62)-.43),-9.)*.9),S),(box((0,1.28,0),(n*.62+.05,.07,.40)),S),(box((0,.86,0),(n*.62,.035,.36)),S)]
def column(x,h,z=0,broken=False,r=.2):
    flute=lambda p:np.hypot(p[...,0]-x,p[...,2]-z)-(r*(1.05-.12*p[...,1]/h)+.018*np.cos(np.arctan2(p[...,2]-z,p[...,0]-x)*12))
    top=(lambda p:p[...,1]-h-.12*np.sin(p[...,0]*9+x)-.1*p[...,2]) if broken else (lambda p:p[...,1]-h)
    P=[(lambda p:np.maximum(np.maximum(flute(p),top(p)),-p[...,1]-1)*.8,S),(torus((x,.10,z),r*1.1,.07),S)]
    if not broken: P+=[(torus((x,h-.04,z),r*1.02,.08),S),(box((x,h+.10,z),(r*1.6,.07,r*1.6),.02),S)]
    return P
def temple():
    P=[(box((0,-.1-k*.13,0),(1.95+k*.14,.08,.9+k*.14),.01),S) for k in range(3)]
    for x in(-1.6,-.96,-.32,.32,.96,1.6): P+=column(x,1.75,.6,r=.19)
    roof=lambda p:np.maximum(np.maximum(abs(p[...,0])*.36+p[...,1]-2.98,2.2-p[...,1]),abs(p[...,2])-.86)*.9; inner=lambda p:np.maximum(np.maximum(abs(p[...,0])*.36+p[...,1]-2.86,2.32-p[...,1]),.70-p[...,2])*.9
    return P+[(box((0,2.02,0),(1.92,.16,.82),.01),S),(cut(roof,inner),S),(box((0,.8,-.2),(1.5,1.1,.3)),S),(ell((0,2.5,.72),(.24,.22,.14)),S),(tube([(-.9,2.36,.72),(-.3,2.44,.74),(.3,2.44,.74),(.9,2.36,.72)],[.05,.11,.11,.05]),S),(ell((0,3.05,.5),(.13,.22,.13)),S)]
def obelisk(x,h,lean=0.): return [(lambda p:np.maximum(np.maximum(abs(p[...,0]-x-lean*p[...,1]),abs(p[...,2]))-.34+.075*p[...,1],np.maximum(abs(p[...,0]-x-lean*p[...,1])*.9+p[...,1]-h-.05,-1.5-p[...,1]))*.75,S),(box((x,.02,0),(.5,.16,.5),.02),S)]
def sword():
    blade=lambda p:np.maximum(abs(p[...,0])*.35+abs(p[...,2])*1.0-.13,np.maximum(p[...,1]-2.5,-3-p[...,1]))*.85
    return [(blade,S),(box((0,0,0),(.045,2.5,.16)),S),(join(.05,box((0,2.6,0),(.95,.12,.16),.05),ell((-.98,2.68,0),(.17,.2,.17)),ell((.98,2.68,0),(.17,.2,.17)),ell((0,2.6,0),(.26,.24,.24))),S),(cap((0,2.6,0),(0,3.45,0),.11,.10),S)]+[(torus((0,2.92+k*.14,0),.10,.035),S) for k in range(4)]+[(ell((0,3.62,0),(.23,.23,.2)),S)]
def torch():
    bowl=cut(ell((0,2.35,0),(.78,.52,.78)),box((0,2.85,0),(2,.45,2)))
    return [(join(.08,tube([(-.25,-1.5,0),(-.06,.4,0),(0,1.35,0)],[.52,.40,.24],.1),ell((0,1.52,.05),(.33,.34,.33))),S),(torus((-.03,.95,0),.33,.09),S),(torus((-.05,.72,0),.36,.06),S),(cap((0,1.3,0),(0,1.95,0),.13,.16),S),(bowl,S),(torus((0,2.38,0),.76,.08),S)]+[(cap((-.30+k*.17,1.42+.03*(k%2),.28),(-.24+k*.16,1.66,.24),.10,.09),S) for k in range(4)]+[(tube([(a*.35,2.5,0),(a*.5+.08,2.95,.05),(a*.22,3.35+.25*(a==0),0)],[.24,.18,.02],.05),S) for a in(-1,0,1)]
def gate():
    def ring(p): r=np.hypot(p[...,0],p[...,1]-.6); a=np.arctan2(p[...,1]-.6,p[...,0]); return np.maximum(np.maximum(abs(r-1.35)-.27-.02*np.cos(a*14),abs(p[...,2])-.34),.75-a-.0)*.8
    return [(box((-1.35,-.6,0),(.30,1.25,.38),.02),S),(ring,S),(box((1.35,-1.05,0),(.30,.75,.38),.02),S),(box((-1.35,.62,0),(.40,.08,.46),.02),S),(box((1.05,-.42,.3),(.32,.2,.3),.03,rz(.5)),S)]
CHUNKS=[ # two or three pictures per place: (model, size, column, plane, seed, camera)
 [[(arches(3),(78,38),2,'far',2,dict(unit=19.5,yaw=.25,center=(0,.38))),(hand(),(66,88),40,'near',4,dict(unit=25,yaw=.45,roll=.10,center=(.05,-.05)))],
  [(temple(),(124,92),2,'near',11,dict(unit=27,yaw=.30,pitch=.03,center=(0,1.35),waterfade=8))],
  [(face(),(54,56),70,'far',12,dict(unit=20,yaw=-.7,roll=.25,center=(.05,.05))),(gate(),(82,72),6,'near',13,dict(unit=24,yaw=-.35,center=(0,.88)))]],
 [[(face(),(64,62),2,'far',3,dict(unit=22,yaw=.75,roll=-.32,center=(.05,.05))),(arches(2),(56,38),70,'far',21,dict(unit=19.5,yaw=-.2,center=(0,.38)))],
  [(temple(),(66,48),60,'far',22,dict(unit=14,yaw=-.4,pitch=.03,center=(0,1.3))),(obelisk(0,3.6),(26,98),14,'near',23,dict(unit=25,yaw=.5,center=(0,1.75))),(obelisk(0,2.6,.10),(36,84),66,'near',24,dict(unit=25,yaw=.4,center=(.1,1.42)))],
  [(arches(3),(74,36),44,'far',25,dict(unit=18.5,yaw=.3,center=(0,.4))),(sword(),(60,106),20,'near',26,dict(unit=27,yaw=.45,roll=-.13,center=(0,1.95)))]],
 [[(face(),(108,110),10,'near',5,dict(unit=39,yaw=-.80,pitch=-.06,roll=.10,center=(.05,.0),waterfade=14))],
  [(arches(4),(100,38),2,'far',31,dict(unit=19.5,yaw=-.22,center=(0,.38))),(column(-1.5,2.6,0)+column(-.5,1.6,.2,True)+column(.55,2.1,-.2,True)+column(1.5,.9,0,True),(108,78),16,'near',32,dict(unit=25,yaw=.2,pitch=.04,center=(0,1.35)))],
  [(torch(),(48,60),6,'far',33,dict(unit=15,center=(0,1.75),yaw=.3)),(face(),(64,50),62,'near',34,dict(unit=27,yaw=-.5,pitch=.30,roll=-1.0,center=(0,.60)))]],
 [[(arches(5),(122,42),2,'far',1,dict(unit=18.5,yaw=-.22,pitch=.02,center=(0,.2))),(face(),(70,46),38,'near',6,dict(unit=31,yaw=.6,pitch=.30,roll=1.05,center=(.0,.42)))],
  [(face(),(58,58),4,'far',41,dict(unit=20,yaw=.6,roll=-.2,center=(.05,.05))),(torch(),(56,104),64,'near',42,dict(unit=25,yaw=.5,center=(0,1.75)))],
  [(sum([column(-2.1+k*1.05,2.3,0) for k in range(5)],[])+[(box((0,2.52,0),(2.45,.13,.38),.02),S),(box((0,2.74,0),(2.55,.08,.46),.02),S)],(126,84),1,'near',43,dict(unit=23,yaw=.28,pitch=.03,center=(0,1.39)))]]]
_B=[]
def chunk(k):
    """Chunk k: place k%4, picture k//4."""
    b=_B[0][:,(k%4)*128:(k%4)*128+128].copy()
    for m,size,x,n,s,c in CHUNKS[k%4][k//4]: stamp(b,m,size,x,n,s,**c)
    return b
def ground():
    n=512; ys,xs=np.mgrid[0:n,0:n]; r1=A.fractal(n,n,20,20,5); cr=A.fractal(n,n,10,10,5,ridged=True); sl=64
    row=ys//sl; off=(row%2)*32; ex=(xs+off)%sl; ey=ys%sl; rnd=A.rng.random((8,9))[row,((xs+off)//sl)%8]
    v=.40+.22*(rnd-.5)+(r1-.5)*.34-np.clip(cr-.8,0,1)*1.6; v[(ex<3)|(ey<3)]=.06; v[((ex==3)|(ey==3)|(ex==4))&(ex>2)&(ey>2)]+=.24
    rows=[]
    for r in range(24):
        if r<5:
            s=.40; w=int(round(n*s/4))*4; u=(np.arange(w)/w*n).astype(int); m=(u//16)%4; key=np.where((r==2)&(m<2)|(r==3)&(m!=3)|(r==1)&(m==2),.80,.34)
            l=[1.,None,None,None,.10][r]; q=(key if l is None else np.full(w,l))+(r1[(r*9)%n][u]-.5)*.3
        else:
            t=(r-5)/22; s=.40+.60*t; w=int(round(n*s/4))*4; u=(np.arange(w)/w*n).astype(int); d=330/s; q=np.mean([v[int(d+k*3)%n] for k in(0,.3,.6)],0)[u]*(.60+.48*t)
        rows.append(dither(np.tile(q,(4,1)),'ground',.9)[r%4])
    return rows
def water_tables(palette=palette):
    """The lake mirrors a sky row: value of each colour and a ripple texture, both in eighths."""
    val=np.zeros(256); s,f,n=(RM[k][0] for k in('sky','far','near'))
    # Far ruins are pale: they take the mirrored sky colour a little darker, at all times of day.
    lum=np.array([.30,.59,.11]); pals=[palette(t)@lum for t in range(4)]; w=RM['water'][0]
    cost=sum((p[f:f+16][:,None]*(WET@lum)*.72-p[w:w+24])**2 for p in pals); far=cost.argmin(1).astype(float)
    for c in range(1,256):
        if c<f: val[c]=(40-(c-s+1))/39*23
        elif c<n: val[c]=far[c-f]
        elif c<n+16: val[c]=24+(c-n)/15*6.8
    r=np.arange(52)[:,None]; waves=A.fractal(52,128,22,20,3); pat=np.tile(A.BAYER,(13,32)); tex=np.clip(((waves-.5)*(3+r*.18)+pat)*8,-127,127).round().astype(np.int8)
    rows=[H-1-min(int(q*1.1+q*q*.024),H-1) for q in range(52)]; return (val*8).round().astype(np.uint8),tex,rows
