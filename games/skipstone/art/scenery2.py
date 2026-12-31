"""Backgrounds of stage 2, the storm fleet: wrecks of tall ships in a high sea,
under clouds that lightning lights from behind. It has the same functions as
scenery.py. Palette 4 is the lightning: a white sky and black ships.
"""
import numpy as np, scenery as S; A=S.A
from r3 import *; from fxnoise import fbm; from colossi import face
RM=S.RM; H=S.H; W=S.W; WET=S.WET
TIMES=[
 (['#050a18','#0c1a30','#1a3448','#34566a','#5c8490','#a0bcb4','#e8f0d8'],['#16283a','#243c4e','#3c5a68','#6c8c90','#b4ccc0'],['#03060e','#0a1420','#1a2c38','#38525a','#7c989a','#dcecdc'],['#040c18','#10303c','#3c5c64'],['#05080e','#141c22','#30363a','#605e58','#b4aa94']),
 (['#04100e','#0a2420','#164438','#2e6c50','#64986a','#b0c48c','#f4f4cc'],['#10302c','#1c4840','#34685a','#6c9c80','#b8d8ac'],['#020a08','#081a18','#16342e','#345c50','#78a088','#dcf0cc'],['#030f10','#0c3830','#3c6c58'],['#040c0a','#101e1a','#283a32','#586452','#b0b48c']),
 (['#0c0618','#1c1034','#3a1e54','#643670','#a05c84','#e09c94','#ffe4c0'],['#2a1a40','#402a56','#64446e','#a07488','#e4b8a8'],['#08040e','#160e22','#30203c','#5c4058','#a4808a','#f4d8c4'],['#0c0820','#30204c','#6c4870'],['#0a0610','#1e1626','#40303c','#786058','#d0a888']),
 (['#0a0e14','#1c242c','#38444c','#5c6c70','#8c9890','#c8c8a8','#fff8d8'],['#2c363c','#404c50','#606c6a','#949c8c','#d8d8bc'],['#06080a','#141a1c','#2c3434','#545c56','#949884','#e8e8cc'],['#0a1014','#28383c','#5c6c68'],['#080a0c','#1a1e1e','#3a3c38','#706c5e','#ccc0a0'])]
FLASH=(['#5a6cb4','#90a4e0','#c0d0fa','#e0ecff','#f4faff','#ffffff','#ffffff'],['#4c5c94','#6474ac','#8496cc','#b4c8f4','#e8f4ff'],['#000006','#04061a','#0a1030','#1c2854','#4c60a0','#c4d8ff'],['#384c90','#7088c8','#c0d4ff'],['#04061a','#141c3c','#384474','#7888c0','#e8f0ff'])
PALETTES=5
def palette(t): return S.colors(FLASH if t==4 else TIMES[t])
def alone(f):
    """Runs f with random numbers of its own, so that stage 1 does not change."""
    def g(*a):
        old=A.rng; A.rng=np.random.default_rng(77)
        try: return f(*a)
        finally: A.rng=old
    return g
@alone
def base():
    t=np.linspace(0,1,H)[:,None]; val=np.repeat(.10+.80*t**2.2,W,1); xs=np.arange(W)
    # Towers of storm cloud, far ones first. The light comes from the gap at the horizon, so their bellies glow.
    rng=np.random.default_rng(9); soft=lambda q:(q*2+np.roll(q,1,0)+np.roll(q,-1,0)+np.roll(q,1,1)+np.roll(q,-1,1))/6
    for b0,hh,n,lo,hi,sc in((92,9,8,.34,.98,.42),(76,15,6,.22,.90,.70),(50,22,5,.12,.72,1.),(18,26,4,.04,.52,1.35)):
        z=np.full((H,W),-1.)
        for b in range(n):
            cx=(b+rng.uniform(.2,.8))*W/n; ww=W/n*rng.uniform(.50,.74)
            for k in range(150):
                u=rng.uniform(-1,1); lim=(1-abs(u)**1.6); v=rng.uniform(-1,.75)*lim; r=rng.uniform(4,13)*sc*(1.2-.4*abs(v))
                dx=(xs-(cx+u*ww)+W/2)%W-W/2; dy=np.arange(H)-(b0+v*hh); rr=(dx[None]**2*.62+dy[:,None]**2)/r**2; z=np.maximum(z,np.where(rr<1,np.sqrt(np.clip(1-rr,0,1))*r+lim*5*sc,-1))
        n1=A.fractal(H,W,24,40,4); m=z>0; q=soft(soft(np.where(m,z,0)))*.7+np.where(m,z,0)*.3+(n1-.5)*3.2*sc
        gx=(np.roll(q,-1,1)-np.roll(q,1,1))/2; gy=(np.roll(q,-1,0)-np.roll(q,1,0))/2; l=np.clip((gx*-.42-gy*.78+.20)/np.sqrt(gx*gx+gy*gy+.8),0,1)
        low=np.clip((np.arange(H)[:,None]-(b0-hh))/(2*hh),0,1); v=lo+(hi-lo)*l**1.1*(.40+.60*low); val=np.where(m,v,val)
    img=S.dither(val,'sky',1.0)
    # The far sea breaks in white, and rain hangs from the clouds.
    r=A.fractal(H,W,60,10,3); fall=np.clip((np.roll(r,20,0)-.60)*3,0,.22)*np.clip((np.arange(H)[:,None]-50)/40,0,1); rain=S.dither(np.clip(val-fall,0,1),'sky',1.0); img=np.where(fall>.02,rain,img)
    f=A.fractal(8,W,2,22,3)[0]; top=(H-1-(f*6)).astype(int); Y=np.arange(H)[:,None]; sea=S.dither(np.tile(.18+.5*np.clip((f-np.roll(f,2))*9+.3,0,1),(H,1))+.35*(Y==top[None]),'far'); m=Y>=top[None]; img[m]=sea[m]; return img
def stamp(img,parts,size,x,name,seed,waterfade=8,**k):
    """Draws a wooden model into a chunk, with its foot in the sea at column x."""
    gain,lift=(.70,.10) if name=='far' else (1.0,.02); of=np.random.default_rng(seed).uniform(0,9,3)
    def bump(v,p,mats,which):
        stone=np.array([m=='stone' for m in mats])[which]; crack=abs(fbm(p*1.9+of+31)-.5)<.02; brick=((p[...,1]*4.2)%1<.12)|((np.arctan2(p[...,2],p[...,0])*2.2+np.floor(p[...,1]*4.2)*.5)%1<.07)
        a=fbm(p*2.3+of); g=fbm(p*np.array([1.2,14,14])+of); sail=np.array([m=='sail' for m in mats])[which]; seam=(p[...,1]*7.0+of[0])%1<.13
        tower=np.array([m=='brick' for m in mats])[which]; v=np.where(stone|tower,v*(.70+.6*a)*np.where((stone&crack)|(tower&brick),.5,1),v); wood=~(sail|stone|tower)
        return np.where(stone|tower,v,np.where(sail,v*(.62+.5*a)+.20-.10*(g<.4),np.where(seam&wood,v*.42,v*(.60+.45*a+.35*g))))
    om,ov=render(parts,size,bump=bump,rim=.70,spec=.35,**k); w,h=size; s=om!=None
    yy=np.arange(h)[:,None]; v=ov*gain+lift+np.clip((yy-(h-waterfade))/waterfade,0,1)*(.24 if name=='far' else .10)
    c=np.zeros((h,w),np.uint8); pat=S.dither(np.pad(v,((0,(4-h%4)%4),(0,(4-w%4)%4))),name,.8)[:h,:w]; c[s]=pat[s]
    p=np.pad(s,1); edge=s&~(p[:-2,1:-1]&p[1:-1,:-2]&p[1:-1,2:])
    if name=='near': c[edge&(v<.42)]=RM[name][0]
    lamp=om=='lamp'; c[lamp]=(RM['gold'][0]+np.clip(6+ov[lamp]*4,6,9)).astype(np.uint8) if name=='near' else RM['gold'][0]+7        # light that no storm puts out
    assert 0<=x and x+w<=128,(x,w); t=img[H-h:,x:x+w]; t[c>0]=c[c>0]
WOOD,SAIL='wood','sail'
def mast(x,h,yards=(),lean=0.,z=0.,r=.075,foot=-.4):
    top=(x+lean*h,h,z); P=[(cap((x,foot,z),top,r,r*.55),WOOD)]
    for q,w in yards: P.append((cap((x+lean*q-w*.35,q,z+w*.94),(x+lean*q+w*.35,q+.05,z-w*.94),r*.55,r*.45),WOOD))
    return P
def sail(x,y,w,h,z=0.,belly=.22,torn=0.,seed=0.,turn=0.,lean=0.):
    """A square sail that the wind fills, with a ragged foot and holes. It spans the z axis, as the yards do."""
    def d(p):
        q=p-np.array([x,y,z]); c,s=np.cos(turn),np.sin(turn); a=q[...,0]*c-q[...,2]*s-lean*q[...,1]; b=q[...,0]*s+q[...,2]*c; v=q[...,1]
        bulge=belly*(1-np.clip(b/w,-1,1)**2)*(1-np.clip(v/h,-1,1)**2); rag=torn*(.5+.5*np.sin(b*13+seed))*(.6+.4*np.sin(b*31+seed*3))
        plate=np.maximum(np.maximum(abs(a+bulge)-.03,abs(b)-w*(1-.10*v/h)),np.maximum(v-h,-h+rag-v))
        for k in range(3 if torn else 0):
            cb,cv=np.sin(seed*2.1+k*2.4)*w*.6,np.cos(seed*1.3+k*1.9)*h*.55; plate=np.maximum(plate,.05+.13*torn*(1+k%2)-np.hypot((b-cb),(v-cv)*.6))
        return plate*.6
    return (d,SAIL)
def hull(L=2.6,w=.72,h=.8,sheer=.10,broken=None,y=0.):
    """A ship's body along x, bow at the left. `broken`: where the planks end and the ribs are bare."""
    def shape(p,inset=0.):
        u=np.clip(p[...,0]/L,-1,1); keel=-h*(1-abs(u)**3*.55); half=(w-inset)*np.sqrt(np.clip(1-abs(u)**(2.6 if inset>=0 else 2),1e-3,1)); deck=.18+sheer*(u*u*3.2)+(u>.62)*.34+(u<-.70)*.18
        v=np.clip((p[...,1]-y-keel)/(deck-keel),0,1); half=half*(.35+.75*np.sqrt(v)*(1.10-.22*v)); return np.maximum(np.maximum(abs(p[...,2])-half,abs(p[...,0])-L*(.80+.22*v)),np.maximum(p[...,1]-y-deck-inset*2,y+keel+inset*.6-p[...,1]))
    outer=lambda p:shape(p)*.55; P=[]
    hollow=lambda p:np.maximum(outer(p),-shape(p,.12)*.55)
    if broken is None: P.append((hollow,WOOD))
    else:
        a,b=broken; P.append((lambda p:np.maximum(hollow(p),-(np.maximum(a+.12*np.sin(p[...,1]*9)-p[...,0],p[...,0]-b-.12*np.sin(p[...,1]*7+2)))),WOOD))
        P.append((lambda p:np.maximum(hollow(p),np.maximum(abs((p[...,0]+9)%.36-.18)-.055,np.maximum(a-p[...,0],p[...,0]-b)))*.8,WOOD))
    P.append((cap((-L*.92,y+.42,0),(-L*1.42,y+.98,0),.08,.035),WOOD)); return P
def ports(L,y,n,w): return [(box((-L*.55+k*L*1.1/(n-1),y,w),(.085,.075,.10)),'lamp' if k%3 else SAIL) for k in range(n)]
def crag(c,r,seed=0.):
    """A rock with edges, for the foot of things."""
    e=ell(c,r); of=np.array([seed,seed*1.7,3.]); return lambda p:(e(p)-(abs(fbm(p*1.7+of)-.5)*1.1-.12)*min(r))*.55
def lighthouse():
    body=lambda p:np.maximum(np.hypot(p[...,0],p[...,2])-(.56-.085*p[...,1]),abs(p[...,1]-1.0)-1.9)*.8
    P=[(body,'brick'),(cap((0,2.82,0),(0,2.90,0),.52,.52),'brick'),(torus((0,3.02,0),.56,.03),WOOD),(box((0,3.35,0),(.24,.32,.24),.05),'lamp')]
    P+=[(cap((np.cos(a)*.31,2.95,np.sin(a)*.31),(np.cos(a)*.31,3.7,np.sin(a)*.31),.035,.035),WOOD) for a in np.arange(6)*1.047+.3]
    return P+[(lambda p:np.maximum(np.hypot(p[...,0],p[...,2])-.50+(p[...,1]-3.68)*.85,3.68-p[...,1])*.6,'brick'),(cap((0,4.2,0),(0,4.5,0),.04,.02),WOOD),(box((.10,1.75,.42),(.09,.15,.12),.02),'lamp'),(box((.10,.75,.50),(.09,.15,.12),.02),'lamp'),(crag((-.5,-.55,.1),(.95,.75,.8),1.),'stone'),(crag((.8,-.75,.2),(.9,.65,.8),4.),'stone')]
def rock(h=1.): return [(crag((0,-.2,0),(.9,.75*h,.7),2.),'stone'),(crag((-.7,-.45,.2),(.6,.6*h,.6),5.),'stone'),(crag((.75,-.45,.1),(.7,.5*h,.6),7.),'stone')]
def bow():
    """The bow of a great ship that goes down, with a lion's worth of planks, an anchor and a torn sail."""
    P=hull(2.3,.78,.85,broken=(.45,1.7))+mast(-.15,1.9,((1.25,.9),),-.05,r=.10)+[sail(-.28,1.62,.85,.42,torn=.8,seed=2.,lean=-.05,turn=.5)]
    P+=[(torus((-1.55,-.22,.72),.13,.04,2),SAIL),(cap((-1.55,-.35,.74),(-1.55,-.95,.76),.05,.05),SAIL),(tube([(-1.85,-.72,.76),(-1.72,-.98,.76),(-1.38,-.98,.76),(-1.25,-.72,.76)],[.03,.06,.06,.03],.03),SAIL)]
    return P+[(box((-1.0+k*.45,.03,.72),(.085,.08,.10)),'lamp') for k in range(3)]
def galleon(torn=.4):
    P=hull(2.4,.70,.75,broken=(-.2,.75))+ports(2.4,-.02,6,.66)+mast(-1.25,2.5,((1.0,.95),(2.05,.65)),.03)+mast(.15,3.1,((1.0,1.10),(2.2,.85)),.02)+mast(1.5,2.1,((1.15,.7),),.05)
    return P+[sail(-1.35,1.52,.86,.48,torn=torn,seed=1.,lean=.03,turn=.35),sail(.05,1.62,1.0,.52,torn=torn,seed=2.6,lean=.02,turn=.35),sail(.05,2.62,.72,.34,torn=torn*.8,seed=4.4,lean=.02,turn=.35),sail(1.45,1.52,.6,.32,torn=torn,seed=5.,lean=.05,turn=.35)]
def ribs():
    """A keel with bare ribs, like the bones of a whale."""
    P=[(tube([(-2.2,.35,0),(-1.7,-.55,0),(0,-.75,0),(1.7,-.55,0),(2.2,.6,0)],[.11,.13,.14,.13,.10],.05),WOOD)]
    for k in range(9):
        x=-1.75+k*.44; h=(.95+.55*np.sin(k*1.9))*(1-.16*abs(k-4)/4)+.2
        for s in(-1,1): P.append((tube([(x,-.65,0),(x+.03,-.45,s*.62),(x+.02,.15,s*.80),(x,h if s<0 else h*.8,s*.62)],[.075,.075,.065,.04],.03),WOOD))
    return P
def stern():
    """The high stern of a ship that sinks, with windows and a lantern."""
    w=lambda p:np.maximum(np.maximum(abs(p[...,0]+p[...,1]*.12)-.9,abs(p[...,2])-.74-.06*p[...,1]),abs(p[...,1]-.55)-1.5)*.8
    P=[(w,WOOD)]+[(box((-.62+k*.42-.10*q,q,.80),(.13,.17,.12),.02),'lamp' if (k+int(q))%3 else WOOD) for q in(.55,1.25) for k in range(4)]
    P+=[(box((-.10,1.62,0),(1.06,.07,.90)),WOOD),(box((-.05,.90,0),(1.0,.05,.88)),WOOD),(box((-.15,2.06,0),(.98,.05,.86)),WOOD)]
    return P+[(cap((.55,2.0,.5),(.62,2.55,.5),.05,.04),WOOD),(ell((.62,2.70,.5),(.17,.21,.17)),'lamp')]
G=dict(unit=22.5,yaw=.42,pitch=.04)
CHUNKS=[
 [[(galleon(),(76,64),2,'far',2,dict(unit=13.5,yaw=.5,center=(-.35,1.0))),(rock(1.3),(46,22),80,'near',4,dict(unit=17,yaw=.3,center=(.0,.05)))],
  [(galleon(.6),(126,96),1,'near',11,dict(unit=24,yaw=.36,roll=.10,pitch=.04,center=(-.38,1.50)))],
  [(lighthouse(),(36,72),88,'far',12,dict(unit=15,yaw=.4,center=(0,2.1))),(ribs(),(90,50),2,'near',13,dict(unit=20,yaw=.55,pitch=.16,center=(0,.15)))]],
 [[(galleon(.3),(72,56),44,'far',3,dict(unit=12,yaw=-.5,roll=-.10,center=(.2,1.1)))],
  [(lighthouse(),(76,118),46,'near',22,dict(unit=24,yaw=.5,center=(.05,2.15))),(galleon(.5),(40,34),2,'far',23,dict(unit=7,yaw=.5,center=(-.35,1.0)))],
  [(stern(),(74,86),6,'near',24,dict(unit=26,yaw=-.45,roll=-.22,pitch=.05,center=(-.1,1.0))),(rock(1.4),(40,24),84,'far',25,dict(unit=14,yaw=.3,center=(.0,.05)))]],
 [[(face(),(112,112),8,'near',5,dict(unit=39,yaw=.72,pitch=-.05,roll=-.16,center=(.05,.0),waterfade=12))],
  [(galleon(.4),(60,48),4,'far',31,dict(unit=10.5,yaw=.4,center=(-.35,1.05))),(mast(0,3.7,((1.5,1.2),(2.8,.85)),.12,r=.10)+[sail(.2,2.2,1.0,.55,torn=.9,seed=3.,lean=.12,turn=.4)]+rock(.7),(76,98),48,'near',32,dict(unit=23.5,yaw=.5,center=(.15,1.72)))],
  [(bow(),(120,100),4,'near',33,dict(unit=25,yaw=.42,roll=-.52,pitch=.04,center=(-.55,.95)))]],
 [[(ribs(),(112,62),8,'near',6,dict(unit=24,yaw=-.45,pitch=.12,center=(0,.25))),(lighthouse(),(24,48),2,'far',7,dict(unit=9.5,center=(0,2.1)))],
  [(galleon(.7),(122,84),3,'near',41,dict(unit=21.5,yaw=-.40,roll=-.16,pitch=.03,center=(.25,1.35)))],
  [(face(),(50,48),70,'far',42,dict(unit=18,yaw=-.6,roll=.3,center=(.05,.05))),(mast(-.6,3.0,((1.3,1.0),),-.16,r=.10)+mast(.9,2.1,((1.1,.7),),.14,r=.09)+rock(.8),(74,82),6,'near',43,dict(unit=23.5,yaw=.4,center=(.1,1.35)))]]]
_B=[]
def chunk(k):
    b=_B[0][:,(k%4)*128:(k%4)*128+128].copy()
    for m,size,x,n,s,c in CHUNKS[k%4][k//4]: stamp(b,m,size,x,n,s,**c)
    return b
@alone
def ground():
    """A pier of long wet planks, with a rail of rope and iron on its edge."""
    n=512; ys,xs=np.mgrid[0:n,0:n]; g=A.fractal(n,n,6,90,5); r1=A.fractal(n,n,24,24,4); wd=48; row=xs//wd
    rnd=A.rng.random(n//wd+2)[row]; v=.34+.26*(rnd-.5)+(g.T-.5)*.55+(r1-.5)*.25; ex=xs%wd; v[ex<4]=.03; v[(ex>=4)&(ex<7)]+=.22
    cut_=(ys+(row*173)%n)%256; v[cut_<5]=.06; nail=(np.hypot(ex-14,cut_-14)<4)|(np.hypot(ex-36,cut_-14)<4); v[nail]=.75
    puddle=np.clip((r1-.60)*5,0,1); v=v*(1-puddle)+puddle*.86; rows=[]
    for r in range(24):
        if r<5:
            s=.40; w=int(round(n*s/4))*4; u=(np.arange(w)/w*n).astype(int); m=(u//8)%8; q=[np.where(m==0,.75,.92),np.where(m==0,.5,.62),np.where((u//4)%4<2,.45,.22),np.full(w,.12),np.full(w,.02)][r]+(r1[(r*9)%n][u]-.5)*.25
        else:
            t=(r-5)/22; s=.40+.60*t; w=int(round(n*s/4))*4; u=(np.arange(w)/w*n).astype(int); d=330/s; q=np.mean([v[int(d+k*3)%n] for k in(0,.3,.6)],0)[u]*(.62+.48*t)
        rows.append(S.dither(np.tile(q,(4,1)),'ground',.9)[r%4])
    return rows
@alone
def water_tables():
    val,tex,rows=S.water_tables(palette); g=RM['gold'][0]; val[g:g+10]=30*8; return val,tex,rows      # lamps shine in the sea
