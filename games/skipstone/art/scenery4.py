"""Backgrounds of stage 4, the crystal caves: two families of crystals that glow in turn, over water
that mirrors every row as it is. It has the same functions as scenery.py. From palette 0 to 3 the
light goes from the blue family to the red one, and then to both; palette 4 is the moment when all of them ring.
The caves are in cavehall.py, what stands in them in caveworks.py.
"""
import numpy as np, scenery as S, cavehall as K, caveworks
from stormsky import B4
RM=S.RM; H=S.H; W=S.W; A=S.A; PALETTES=5
TIMES=[ # halls from the dark to the day, first family, rock and second family, shore in front
 (['#03040e','#0a1230','#122a58','#1c5480','#4494ac','#a4e0d8','#fcfff0'],['#061a2c','#0c4462','#1888a8','#5cdce0','#ecffff'],['#05060f','#1c2040','#342a5c','#5c2c78','#9c4c98','#e8a8d8'],['#04060e','#0e1a34','#1c4468','#3c98b0','#d8fcf4']),
 (['#030a10','#08222c','#0c4650','#1c7870','#50b494','#b4ecbc','#fcffe4'],['#06201e','#0a4c44','#14947c','#58e4b0','#f0ffe4'],['#04080e','#16283c','#2c305c','#683088','#c060b8','#fcc8f0'],['#030a0c','#0a2428','#14544c','#38a888','#dcffe4']),
 (['#0a0414','#200c38','#40185c','#742c80','#b45c9c','#f0b0b8','#fff8e8'],['#140c30','#2c2258','#444488','#7080b8','#c4d4ec'],['#08040e','#2a1836','#5c1c50','#ac2468','#f86c8c','#fff0dc'],['#08040e','#220e30','#541c50','#b04478','#ffd4d0']),
 (['#0a0c20','#20284c','#3c5480','#6490ac','#a0ccc4','#f0f0c8','#ffffff'],['#0c2844','#185c80','#28a8c4','#88f0ec','#ffffff'],['#0a0814','#2c2c48','#5c3c60','#b04c60','#fca068','#fff8d0'],['#080a16','#1c2844','#40607c','#8cc0c0','#ffffe8'])]
FLASH=(['#2c4c8c','#5080b8','#80b4d8','#b0dcec','#dcf8f8','#ffffff','#ffffff'],['#1c80a8','#50c0d8','#a0f0f4','#e8ffff','#ffffff'],['#04040c','#18183c','#4c3488','#b854c8','#ff9cf0','#ffffff'],['#0c1838','#285080','#60a0c8','#b0e8f4','#ffffff'])
def palette(t):
    """The lake has its own colors for each kind of thing: 12 for the halls, from the bright ones on, 12 for the first family from the dark ones on, 8 for rock and the second."""
    s,f,n,g=FLASH if t==4 else TIMES[t]; p=S.colors((s,f,n,['#000000','#000000'],g)); w=RM['water'][0]; q=lambda k,m:p[np.rint(RM[k][0]+np.linspace(0,RM[k][1]-1,m)).astype(int)]
    p[w:w+32]=np.rint(np.vstack([q('sky',12)[::-1],q('far',12),q('near',8)])*np.array([.78,.88,.94])); return p
BASE=[]
def chunk(k):
    """Chunk k: place k%4, picture k//4."""
    if not BASE: BASE.extend(K.base())
    x0=k%4*128; c,lights=caveworks.SET[k%4][k//4](); v=BASE[0][:,x0:x0+128].copy(); o=BASE[1][:,x0:x0+128]; X,Y=K.X[:,:128],K.Y[:,:128]
    for x,y,rx,ry,a in lights: v+=a*np.clip(1-np.hypot((X-x)/rx,(Y-y)/ry),0,1)**1.6                    # the air glows around crystals
    b=K.dither(np.clip(v,0,1)); b[o>0]=o[o>0]; b[c>0]=c[c>0]; return b
def ground():
    """The shore in front: wet rock with crystals, 24 rows of one length, so that it moves as one piece and things may stand upright."""
    from crystals import Canvas, FIRST, SIZES, cluster
    FIRST['ground'],SIZES['ground']=RM['ground']; c=Canvas(512,24); X,Y=c.X,c.Y; x=X[0]; a=x/512*2*np.pi; r=np.random.default_rng(4); top=9+sum(q*np.sin(a*k+r.uniform(0,6.28)) for k,q in((3,2.6),(5,2.),(9,1.4),(17,.9),(31,.6)))
    d=Y-top[None]; f=.5+.5*np.sin(np.floor((X+Y*.8+3*np.sin(Y*.5+a*9))/11)*2.3+np.floor((Y-3*np.sin(a*23))/6)*3.9); far=d<0
    c.shade(~far,'ground',1.2+3.6*f*np.exp(-d/16)+4.*np.exp(-d/1.4)); c.put((d>=0)&(d<1),'ground',np.where(np.sin(a*37)>-.3,10,7))
    w=far&True; c.shade(w,'ground',4.6-Y*.22+2.2*((np.sin(a*13+Y*2.2)+np.sin(a*29+Y*1.1))>1.35))         # still water behind it
    for px,py,rx in((70,17,17),(196,19,22),(318,17,16),(452,18,20)):                                        # pools
        e=((X-px)/rx)**2+((Y-py)/3.2)**2; c.shade(e<1.35,'ground',.6); c.shade(e<1,'ground',8-(Y-py+3)*1.1+3*(np.sin(X*.5+Y*2)>.75))
    for x0,k,l in((26,1.1,0),(112,.8,1),(150,1.25,0),(250,1.,1),(286,.7,0),(372,1.3,1),(410,.8,0),(492,1.,1)):
        y0=20; k*=.80; L=[(-.95,12*k,1.9*k,-3),(.9,13*k,2.*k,3),(-.42,16*k,2.4*k,-1),(.30,19*k,2.9*k,1)]
        for z in(-512,0,512): cluster(c,x0+z,y0,L,'ground',4,19,bool(l),1)
    return list(c.p)
def water_tables():
    """A perfect mirror: one row of the caves for each row of water, and half steps for the ripple, which only blend two colors."""
    val=np.zeros(256); s,f,n=(RM[k][0] for k in('sky','far','near')); val[s:s+40]=(11-np.arange(40)/39*11)*8+4; val[f:f+16]=(12+np.arange(16)/15*11)*8+4; val[n:n+16]=(24+np.arange(16)/15*7)*8+4
    for k,q in RM.items():
        if q[0]>=127: g=np.arange(q[1])/max(q[1]-1,1); val[q[0]:q[0]+q[1]]=np.rint(28+g*3)*8+4                # the colors of sprites
    tex=np.rint(np.tile(B4,(13,32))*7.8).astype(np.int8); return np.clip(np.rint(val),0,255).astype(np.uint8),tex,[H-1-q for q in range(52)]
