"""Generates all artwork of Skipstone: python3 games/skipstone/art/make_art.py games/skipstone

Everything is computed. Needs numpy and Pillow.
"""
import os, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../tools'))
import numpy as np, make_dragon_lake_art as A
from PIL import Image
from fx import *; from models2 import *
OUT=sys.argv[1]
order=[('sky',40),('far',16),('near',16),('water',32),('ground',22)]+[(k,n) for k,n in dict(ivory=12,teal=10,gold=10,crimson=12,violet=12,steel=8,fire2=16,glass=6,smoke=7,blue=8,green=8,pink=8,stone=10).items()]
RM={};i=1
for k,n in order: RM[k]=(i,n); i+=n
RM['star']=(255,1); assert i<=256,i
A.RAMPS=RM; W=512; H=124; A.rng=np.random.default_rng(21); dither=A.dither
ev=A.even
SKYC=[(0,'#0b1838'),(.22,'#16405e'),(.45,'#3d8088'),(.62,'#a8b490'),(.78,'#f0b470'),(.9,'#ffd890'),(1,'#fff4c8')]
def palette():
    p=np.zeros((256,3)); put=lambda n,c:p.__setitem__(slice(RM[n][0],RM[n][0]+RM[n][1]),c)
    sk=A.ramp(SKYC,40); put('sky',sk); wet=np.array([.55,.74,.80])
    put('far',A.ramp(ev('#34566c','#5c7a80','#98a088','#e0c890','#fff0c0'),16)); put('near',A.ramp(ev('#081024','#1c3044','#44545c','#8a8068','#dcb87c','#fff0b8'),16))
    mir=sk[::-1][np.linspace(0,39,24).astype(int)]*wet; put('water',np.vstack([mir,A.ramp(ev('#06182a','#1e4450','#5c7468'),8)]))
    put('ground',A.ramp(ev('#0a0c20','#2a2a40','#5e5458','#a88a6c','#f0cc90'),22))
    for n in('ivory','teal','gold','crimson','violet','steel','fire2','glass','smoke','blue','green','pink','stone'): put(n,ramp(n,RM[n][1]))
    p[255]=(255,255,255); return (np.clip(p,0,255)/255*63+.5).astype(np.uint8)
PAL=palette(); RGB=PAL.astype(int)*255//63
def index(o,skip=128):
    h,w=o.shape[:2]; r=np.zeros((h,w),np.uint8); m=o[...,3]>0
    d=((o[m][:,None,:3].astype(int)-RGB[None,RM['ivory'][0]:])**2*np.array([3,4,2])).sum(-1); r[m]=d.argmin(1)+RM['ivory'][0]; return r
def sky():
    t=np.linspace(0,1,H)[:,None]; val=np.repeat(t**1.15*.93,W,1)
    streak=A.fractal(H*2,W,20,4,5)[:H]; val=val+np.clip((streak-.52)*1.6,-.05,.3)*np.sin(np.pi*t)**1.5*.55
    rng=np.random.default_rng(11); xs=np.arange(W)
    for base,sc,n,lo,hi in((112,.55,5,.60,1.0),(118,1.0,4,.40,1.04)):          # cumulus banks, far to near
        for b in range(n):
            cx=(b+.5+rng.uniform(-.25,.25))*W/n; ww=rng.uniform(38,62)*sc*1.15; hh=rng.uniform(46,72)*sc; z=np.full((H,W),-1.); 
            for k in range(170):
                u=rng.uniform(-.92,.92); lim=(1-abs(u)**1.7); v=rng.uniform(0,1)**.8*lim; r=(rng.uniform(5,13)*(1.1-.5*v))*sc**.7
                dx=(xs-(cx+u*ww)+W/2)%W-W/2; dy=np.arange(H)-(base-v*hh); rr=(dx[None]**2+dy[:,None]**2)/r**2; z=np.maximum(z,np.where(rr<1,np.sqrt(np.clip(1-rr,0,1))*r+(1-abs(u))*7,-1))
            n1=A.fractal(H,W,18,60,4); bl=lambda q:(q+np.roll(q,1,0)+np.roll(q,-1,0)+np.roll(q,1,1)+np.roll(q,-1,1))/5
            z=np.where(z>0,z,0); zz=bl(bl(bl(z)))*.8+z*.2; z2=np.where(z>0,zz*.75+(n1-.5)*7*sc,-1); gx=(np.roll(z2,-1,1)-np.roll(z2,1,1))/2; gy=(np.roll(z2,-1,0)-np.roll(z2,1,0))/2; q=np.sqrt(gx*gx+gy*gy+1)
            l=np.clip((gx*-.62+gy*.62+.62)/q,0,1); hgt=np.clip((base-np.arange(H))[:,None]/hh,0,1); v=lo+.08+(hi-lo-.08)*l*(.5+.6*hgt)
            fade=np.clip((base+2-np.arange(H))[:,None]/12,0,1); m=(z2>1.2); val=np.where(m,v*fade+val*(1-fade),val)
    img=dither(val,'sky',1.0)
    f=A.fractal(8,W,2,14,6,ridged=True)[0]; top=(H-1-(4+f**1.5*34)).astype(int)                # distant sea cliffs
    sh=np.clip(.55-(np.roll(f,-1)-np.roll(f,1))*7,0,1); Y=np.arange(H)[:,None]; tex=A.fractal(H,W,30,90,3)
    col=dither(np.tile(sh,(H,1))*.62+.12+(tex-.5)*.35+.22*(Y>H-9)*((Y-H+9)/9),'far'); m=Y>=top[None]; img[m]=col[m]
    def stamp(parts,size,x,name,gain,lift,seed,waterfade=10,**k):
        r=np.random.default_rng(seed); of=r.uniform(0,9,3)
        def bump(v,p,mats,which):
            a=fbm(p*3.1+of+8); b=fbm(p*np.array([1.3,7,1.3])+of+20); c=abs(fbm(p*1.9+of+31)-.5); v=v*(.72+.55*a)*(.86+.28*b); return np.where(c<.022,v*.45,v)
        om,ov=render(parts,size,bump=bump,rim=.55,**k); w,h=size; s=np.array([[q is not None for q in l] for l in om])
        yy=np.arange(h)[:,None]; v=ov*gain+lift; v=v+np.clip((yy-(h-waterfade))/waterfade,0,1)*(.30 if name=='far' else .12)
        c=np.zeros((h,w),np.uint8); pat=dither(np.pad(v,((0,(4-h%4)%4),(0,(4-w%4)%4))),name,.8)[:h,:w]; c[s]=pat[s]
        p=np.pad(s,1); edge=s&~(p[:-2,1:-1]&p[1:-1,:-2]&p[1:-1,2:]); lo=RM[name][0]
        if name=='near': c[edge&(v<.45)]=lo+1
        for yy_ in range(h):
            for xx in range(w):
                if c[yy_,xx]: img[H-h+yy_,(x+xx)%W]=c[yy_,xx]
    arch=lambda n:[(cut(box((0,0,0),(n*.62,1.25,.3)),lambda p:np.maximum(np.where(p[...,1]>.35,np.hypot((p[...,0]+n*.62)%1.24-.62,p[...,1]-.35)-.43,abs((p[...,0]+n*.62)%1.24-.62)-.43),-9.)*.9),'stone'),(box((0,1.28,0),(n*.62+.05,.07,.40)),'stone'),(box((0,.86,0),(n*.62,.035,.36)),'stone')]
    stamp(arch(6),(150,44),372,'far',.80,.16,1,unit=19.5,yaw=-.22,pitch=.02,center=(0,.18)); stamp(arch(4),(104,36),20,'far',.80,.16,2,unit=19.5,yaw=.25,center=(0,.38))
    stamp(face(),(64,62),130,'far',.85,.16,3,unit=22,yaw=.75,roll=-.32,center=(.05,.05))
    stamp(hand(),(66,88),44,'near',.92,.03,4,unit=25,yaw=.45,roll=.10,center=(.05,-.05))
    stamp(face(),(104,110),214,'near',.95,.03,5,unit=39,yaw=-.80,pitch=-.06,roll=.10,center=(.05,.0),waterfade=14)
    stamp(face(),(70,46),420,'near',.92,.03,6,unit=31,yaw=.6,pitch=.30,roll=1.05,center=(.0,.42))
    return img
def ground():
    n=512; ys,xs=np.mgrid[0:n,0:n]; r1=A.fractal(n,n,20,20,5); cr=A.fractal(n,n,10,10,5,ridged=True); sl=64
    row=ys//sl; off=(row%2)*32; ex=(xs+off)%sl; ey=ys%sl; rnd=A.rng.random((8,9))[row,((xs+off)//sl)%8]
    v=.40+.22*(rnd-.5)+(r1-.5)*.34-np.clip(cr-.8,0,1)*1.6; v[(ex<3)|(ey<3)]=.06; v[((ex==3)|(ey==3)|(ex==4))&(ex>2)&(ey>2)]+=.24
    rows=[];sc=[]
    for r in range(28):
        if r<5:
            s=.40; w=int(round(n*s/4))*4; u=(np.arange(w)/w*n).astype(int); m=(u//16)%4; key=np.where((r==2)&(m<2)|(r==3)&(m!=3)|(r==1)&(m==2),.80,.34)
            l=[1.,None,None,None,.10][r]; q=(key if l is None else np.full(w,l))+(r1[(r*9)%n][u]-.5)*.3
        else:
            t=(r-5)/22; s=.40+.60*t; w=int(round(n*s/4))*4; u=(np.arange(w)/w*n).astype(int); d=330/s; q=np.mean([v[int(d+k*3)%n] for k in(0,.3,.6)],0)[u]*(.60+.48*t)
        rows.append(dither(np.tile(q,(4,1)),'ground',.9)[r%4]); sc.append(s)
    return rows,sc
SP=[]
def add(name,o,ox=None,oy=None):
    p=index(o) if o.ndim==3 else o; h,w=p.shape; ox=w//2 if ox is None else ox; oy=h//2 if oy is None else oy
    y=np.nonzero(p.any(1))[0]; x=np.nonzero(p.any(0))[0]; p=p[y[0]:y[-1]+1,x[0]:x[-1]+1]; ox-=x[0]; oy-=y[0]; p=np.pad(p,((0,0),(0,-p.shape[1]%4))); SP.append((name,p,int(ox),int(oy)))
def many(n,L,**k):
    for i,o in enumerate(L): add(n if i==0 else None,o,**k)
def rot(ram,a,w=20,h=6):
    c,s=np.cos(a),np.sin(a); return glow(20,20,lambda x,y:np.clip(1.25-abs(-x*s+y*c)/(h*.5)*1.1-np.clip(-(x*c+y*s)/(w*.5),0,1)**1.5*.9-np.clip((x*c+y*s)/(w*.5)-.55,0,1)*2.2,0,1),ram)
def reflect(o):
    s=Image.fromarray(o).transpose(Image.FLIP_TOP_BOTTOM); s=np.array(s.resize((s.width,s.height*2//5),Image.NEAREST)); p=np.zeros(s.shape[:2],np.uint8)
    q=s.copy(); q[...,:3]=(s[...,:3]*np.array([.42,.62,.70])+np.array([4,18,34])).astype(np.uint8); p=index(q); p[1::3]=np.roll(p[1::3],1,1); return p
FONT={'0':'01110100011001110101110011000101110','1':'00100011000010000100001000010001110','2':'01110100010000100010001000100011111','3':'11110000010000101110000010000111110','4':'00010001100101010010111110001000010','5':'11111100001111000001000011000101110','6':'00110010001000011110100011000101110','7':'11111000010001000100010000100001000','8':'01110100011000101110100011000101110','9':'01110100011000101111000010001001100'}
def digit(s):
    o=np.zeros((9,7,4),np.uint8); c=ramp('gold',10); b=np.array([int(q) for q in s]).reshape(7,5); g=np.pad(b,1)
    for y in range(9):
        for x in range(7):
            if g[y,x]: o[y,x,:3]=c[9-y//2]; o[y,x,3]=255
            elif g[max(0,y-1):y+2,max(0,x-1):x+2].any(): o[y,x,:3]=(10,10,30); o[y,x,3]=255
    return o
def sprites():
    C=[color(*render(craft(f),(56,28),unit=13.2,yaw=-.42,pitch=.30,center=(.05,.1),amb=.13)) for f in(-.35,0,.4)]; many('CRAFT',C); add('CRAFT_MIRROR',reflect(C[1]))
    many('FLAME',[glow(14,8,lambda x,y,q=q:np.clip(1.35-abs(y)/3.*(1.2-x*.06)-np.clip(-x/q,0,2)**1.3,0,1)*(x<6),'fire2') for q in(3.5,6.5)],ox=14)
    many('BEETLE',[color(*render(beetle(t),(34,28),unit=11,yaw=.35,pitch=.22)) for t in(0,1.2,2.4)]); many('JELLY',[color(*render(jelly(t),(24,34),unit=11,pitch=.2,center=(0,-.35))) for t in(0,2.1,4.2)])
    add('JELLY_MIRROR',reflect(color(*render(jelly(0),(24,34),unit=11,pitch=.2,center=(0,-.35)))))
    many('MISSILE',[color(*render(missile(),(22,22),unit=8.5,roll=i*np.pi/6,yaw=-.2,pitch=.2)) for i in range(12)])
    add('BOLT',bolt('fire2')); add('BOLT_DOWN',rot('blue',.5)); add('BOLT_UP',rot('blue',-.5)); many('BEAM',[beam(32,9,'green',p) for p in(0,3.1)],ox=0); add('ORB',orb('pink'))
    many('CAPSULE',[capsule(r,c) for r,c in(('blue','S'),('fire2','W'),('green','L'),('pink','M'),('blue','O'),('green','B'))]); many('SPLASH',[splash(i) for i in range(4)],oy=21)
    many('BOOM',boom(44)); many('POP',boom(26,7,4)); many('DIGIT',[digit(FONT[c]) for c in '0123456789'],ox=0,oy=0)
def bosses():
    add('CRAB',color(*render(crab(0),(118,98),unit=21,yaw=.42,pitch=.2,center=(-.25,.35)))); add('ANGLER',color(*render(angler(.4),(116,92),unit=22,yaw=.5,pitch=.16,center=(.2,.28))))
import multiprocessing as mp
def job(k):
    if k==0: return sky()
    SP.clear(); (sprites if k==1 else bosses)(); return list(SP)
with mp.get_context('fork').Pool(3) as pool: S,s1,s2=pool.map(job,range(3),1)
SP=s1+s2; Wt=A.make_water(S); G,sc=ground(); EX=85
D=OUT+'/data/'; open(D+'palette.bin','wb').write(PAL.tobytes())
planar=lambda row,ex:b''.join(np.concatenate([row,np.tile(row,3)])[p::4][:len(row)//4+ex].tobytes() for p in range(4))
open(D+'sky0.bin','wb').write(b''.join(planar(r,0) for r in S[:62])); open(D+'sky1.bin','wb').write(b''.join(planar(r,0) for r in S[62:]))
open(D+'water.bin','wb').write(b''.join(planar(r,EX) for r in Wt)); open(D+'ground.bin','wb').write(b''.join(planar(r,EX) for r in G))
seg=[b'',b''];tab=[];names=[]
for k,(n,p,ox,oy) in enumerate(SP):
    b=b''.join(r[q::4].tobytes() for r in p for q in range(4)); s=0 if len(seg[0])+len(b)<65000 else 1; tab.append((s,len(seg[s]),p.shape[1],p.shape[0],ox,oy)); seg[s]+=b
    if n: names.append((n,k))
for i in(0,1): open(D+f'sprite{i}.bin','wb').write(seg[i] or b'\0')
h='/* Generated by make_art.py */\n#ifndef ART_H\n#define ART_H\n#include <stdint.h>\n#define ART_SKY_ROWS 124\n#define ART_WATER_ROWS 48\n#define ART_GROUND_ROWS 28\n#define ART_WORLD_WIDTH 512\n#define ART_LINE_EXTRA 85\n#define ART_SPRITE_COUNT %d\n'%len(SP)
h+=''.join(f'#define SPR_{n} {k}\n' for n,k in names)+'typedef struct { uint8_t segment; uint16_t offset; uint8_t width, height; int8_t origin_x, origin_y; } art_sprite_t;\nstatic const art_sprite_t art_sprites[ART_SPRITE_COUNT] = {\n'+''.join('  {%d,%d,%d,%d,%d,%d},\n'%t for t in tab)+'};\nstatic const uint16_t art_ground_rows[ART_GROUND_ROWS] = {'+','.join(str(len(r)) for r in G)+'};\nstatic const int8_t art_sine[256] = {'+','.join(str(int(round(127*np.sin(i*np.pi/128)))) for i in range(256))+'};\n#endif\n'
open(OUT+'/src/art.h','w').write(h); print(len(SP),[len(s) for s in seg],i)
gr=np.stack([np.tile(r,4)[:W] for r in G])
