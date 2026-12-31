"""Explosions, shots, power-ups and lettering."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from ramps import *; from actors import *; from fxnoise import fbm
def boom(size,frames=9,seed=0,over=3):
    """Billowing fireball: turbulent spheres that cool from white to smoke."""
    r=np.random.default_rng(seed); out=[]; n=over; R=size/2
    K=[(r.uniform(0,6.28),r.uniform(.15,.62),r.uniform(.24,.42),r.uniform(0,.22)) for _ in range(15)]
    ys,xs=np.mgrid[0:size*n,0:size*n]; px=((xs+.5)/n-R)/R; py=-((ys+.5)/n-R)/R
    for f in range(frames):
        t=f/(frames-1); best=np.full(px.shape,-9.); temp=np.zeros(px.shape); L=np.zeros(px.shape)
        for a,d,s,dl in K+[(0,0,.45,0)]:
            tt=np.clip((t-dl*.6)/(1-dl*.6),0,1)
            if t<dl*.5: continue
            e=1-(1-tt)**3; cx,cy=np.cos(a)*d*(.25+.75*e),np.sin(a)*d*(.25+.75*e)+.12*t; rad=s*(.35+.75*e)*(1-.72*max(0,tt-.55)/.45)
            q=np.stack([(px-cx)/rad,(py-cy)/rad],-1); rr=(q**2).sum(-1); z=np.sqrt(np.clip(1-rr,0,None))
            P=np.stack([px*3.4+a,py*3.4-t*1.2,z*rad*3+d*9],-1); nz=fbm(P); h=np.where(rr<1,z*rad+(nz-.5)*.55*rad,-9); h=np.where(rr>(.55+nz*.85),-9,h)
            m=h>best; best=np.where(m,h,best)
            lam=np.clip(q[...,0]*-.35+q[...,1]*.7+z*.6,0,1)
            T=(1.25-1.25*t**.8)+.35*(z-.5)+(nz-.5)*1.5-.30*np.hypot(px,py)*t*2
            temp=np.where(m,T,temp); L=np.where(m,lam,L)
        s=best>-5; o=np.zeros((size,size,4),np.uint8)
        fr=ramp('fire2',16); sm=ramp('smoke',10)
        for y in range(size):
            for x in range(size):
                b=(slice(y*n,y*n+n),slice(x*n,x*n+n))
                if s[b].mean()<.5: continue
                T=temp[b][s[b]].mean(); l=L[b][s[b]].mean()
                if T>.18: c=fr[int(np.clip((T-.05)*15,0,15))]
                else: c=sm[int(np.clip((.15+.75*l+T*.4)*10,0,9))]
                o[y,x,:3]=c; o[y,x,3]=255
        out.append(o)
    return out
def glow(w,h,fn,ram,k=12):
    o=np.zeros((h,w,4),np.uint8); c=ramp(ram,k)
    for y in range(h):
        for x in range(w):
            v=np.mean([fn((x+a)-w/2,(y+b)-h/2) for a in(.25,.75) for b in(.25,.75)])
            if v>.08: o[y,x,:3]=c[int(np.clip(v*k,0,k-1))]; o[y,x,3]=255
    return o
bolt=lambda ram,w=18,h=6:glow(w,h,lambda x,y:np.clip(1.25-abs(y)/(h*.5)*(1.1)-(np.clip(-x/(w*.5),0,1)**1.5)*.9-np.clip(x/(w*.5)-.55,0,1)*2.2,0,1),ram)
orb=lambda ram,s=9:glow(s,s,lambda x,y:np.clip(1.35-np.hypot(x,y)/(s*.5)*1.25,0,1),ram)
def beam(w,h,ram,ph=0): return glow(w,h,lambda x,y:np.clip(1.2-abs(y)/(h*.5)*(1.05+.25*np.sin(x*.5+ph)),0,1),ram)
def splash(k):
    r=np.random.default_rng(3); o=np.zeros((22,20,4),np.uint8); c=ramp('blue',8)
    for i in range(70):
        vx=r.uniform(-1,1); vy=r.uniform(1.6,5)*(1-abs(vx)*.6); t=k*.75+.5; x=10+vx*t*2.2; y=21-(vy*t-.62*t*t)
        for dx in(0,1):
            if 0<=int(x+dx)<20 and 0<=int(y)<22: o[int(y),int(x+dx),:3]=c[int(r.integers(4,8))]; o[int(y),int(x+dx),3]=255
    return o

ICON={'SKIP':["..#..",".###.","#.#.#","..#..","..#.."],'FAN':["#....",".#..#","..##.",".#..#","#...."],'LANCE':["....#","...#.","#####","...#.","....#"],'HOMING':["..#..",".###.",".###.","#####","#.#.#"],'SHIELD':["#####","#...#","#...#",".#.#.","..#.."],'POD':[".###.","#...#","#.#.#","#...#",".###."]}
def gem(ram,icon):
    o=np.zeros((14,14,4),np.uint8); c=ramp(ram,10)
    for y in range(14):
        for x in range(14):
            r=np.hypot(x-6.5,y-6.5); q=np.hypot(x-4.6,y-4.2)
            if r<6.9: o[y,x,:3]=c[0 if r>6.0 else int(np.clip(7.6-q*.95+(2.2 if r>4.6 and x+y>15 else 0),1,9))]; o[y,x,3]=255
    for d,col in((1,c[0]),(0,(255,255,255))):
        for y,l in enumerate(ICON[icon]):
            for x,ch in enumerate(l):
                if ch=='#': o[5+y+d-(1-d)*0,5+x+d-(1-d)*0,:3]=col
    return o
def gyro(i):
    a=i*np.pi/6; om,ov=tone(*render([(lambda p:torus((0,0,0),1.0,.13,2)(p@ry(a)@rx(.35)),'gold'),(ell((0,0,0),(.66,)*3),'dark')],(26,26),unit=10.4,spec=1.)); om[om=='dark']=None; return color(om,ov)
def glint(i):
    o=np.zeros((15,15,4),np.uint8); L=[2,5,7,4][i]
    for y in range(15):
        for x in range(15):
            a,b=abs(x-7),abs(y-7)
            if (min(a,b)==0 and max(a,b)<=L) or (a==b and a<=L//3): o[y,x]=(255,255,255,255) if max(a,b)<=L//2 else (128,224,255,255)
    return o
def burst(i,s=48):
    o=np.zeros((s,s,4),np.uint8); c=ramp('blue',8); g=ramp('gold',10); R=[7,12,16,19,21,23][i]; T=[4,3.2,2.4,1.7,1.2,.8][i]; r=np.random.default_rng(4)
    for y in range(s):
        for x in range(s):
            d=np.hypot(x+.5-s/2,y+.5-s/2); a=np.arctan2(y+.5-s/2,x+.5-s/2)
            if abs(d-R)<T/2*(1+.5*np.sin(a*8)): o[y,x,:3]=c[int(np.clip(8-abs(d-R)*3-i*.7,2,7))]; o[y,x,3]=255
    for k in range(14):
        a=k*2*np.pi/14+.2; q=R*(.55 if k%2 else .85); x,y=int(s/2+np.cos(a)*q),int(s/2+np.sin(a)*q)
        for dx,dy in((0,0),(1,0),(0,1),(-1,0),(0,-1)) if i<4 else((0,0),): 
            if 0<=x+dx<s and 0<=y+dy<s: o[y+dy,x+dx,:3]=g[9 if dx==dy==0 else 7]; o[y+dy,x+dx,3]=255
    return o
def bubble(i,w=80,h=52):
    o=np.zeros((h,w,4),np.uint8); c=ramp('blue',10)
    for y in range(h):
        for x in range(w):
            u,v=(x+.5-w/2)/(w/2),(y+.5-h/2)/(h/2); d=np.hypot(u,v); a=np.arctan2(v,u); q=(np.cos(a-(-2.2+i*np.pi/2))+1)/2
            if .92+.05*(1-q)<d<1: o[y,x,:3]=c[int(np.clip(2+q*7.5,2,9))]; o[y,x,3]=255
            elif .80<d<=.92 and (x+y)%3==0 and (x-y)%3==0 and q>.45: o[y,x,:3]=c[int(3+q*4)]; o[y,x,3]=255
    return o
def pod(i): return draw([(ell((0,0,0),(.62,)*3),'glass'),(ell((.45,0,0),(.28,.25,.25)),'fire'),(lambda p:torus((0,0,0),.88,.14,0)(p@rx(i*np.pi/8)@rz(.5)),'gold'),(cap((-.6,0,0),(-1.05,0,0),.2,.08),'steel')],(20,20),unit=8.2,yaw=-.5,pitch=.3)
def words(text,size,ram='gold',serif=True):
    f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVu%s-Bold.ttf'%('Serif' if serif else 'Sans'),size); l,t,r,b=f.getbbox(text); m=Image.new('1',(r-l+4,b-t+4)); ImageDraw.Draw(m).text((2-l,2-t),text,1,font=f); g=np.array(m); h,w=g.shape; o=np.zeros((h,w,4),np.uint8); c=ramp(ram,12)
    for y in range(h):
        for x in range(w):
            if g[y,x]:
                q=1-(y-2)/max(1,h-4); v=4+7*q if q>.5 else 5.5-1.5*q*0+4.5*(.5-q)*1.2; v=11 if not g[y-1,x] else v; o[y,x,:3]=c[int(np.clip(v,2,11))]; o[y,x,3]=255
            elif g[max(0,y-1):y+2,max(0,x-1):x+2].any() or g[max(0,y-2):y,max(0,x-2):x].any() and size>10: o[y,x]=(10,10,30,255)
    return o
def flash(i): return glow(18,14,lambda x,y:np.clip(1.35-np.hypot((x+6)*(.09+.03*i),y*.22)-abs(np.sin(np.arctan2(y,x+7)*4))*.35,0,1),'fire2')
def segment(full):
    o=np.zeros((7,8,4),np.uint8); c=ramp('fire2' if full else 'steel',12); o[...,3]=255; o[...,:3]=(10,10,30)
    for y in range(1,6): o[y,1:8,:3]=c[(10-y if full else 3-y//2)]
    return o
def front(i,w=16,h=44):
    """The shield as it runs over the bow: a bright crescent with a light that moves down."""
    o=np.zeros((h,w,4),np.uint8); c=ramp('blue',10)
    for y in range(h):
        for x in range(w):
            u,v=(x+22.5)/38,(y+.5-h/2)/23; d=np.hypot(u,v); q=1-abs(((y/h-i/4+.5)%1)-.5)*2
            if .93<d<1: o[y,x,:3]=c[int(np.clip(3+q*6.5,2,9))]; o[y,x,3]=255
            elif .84<d<=.93 and (x+y)%2==0 and q>.35: o[y,x,:3]=c[int(2+q*4)]; o[y,x,3]=255
    return o
