import numpy as np
from ramps import *
rng=np.random.default_rng(5)
def noise3(n):
    g=rng.random((n,n,n))
    def f(p):
        i=np.floor(p).astype(int); u=p-i; u=u*u*(3-2*u); r=0
        for a in(0,1):
            for b in(0,1):
                for c in(0,1):
                    r=r+g[(i[...,0]+a)%n,(i[...,1]+b)%n,(i[...,2]+c)%n]*np.where(a,u[...,0],1-u[...,0])*np.where(b,u[...,1],1-u[...,1])*np.where(c,u[...,2],1-u[...,2])
        return r
    return f
N3=noise3(16)
def fbm(p): return (N3(p)+.5*N3(p*2.1+3)+.25*N3(p*4.3+7)+.12*N3(p*8.7+1))/1.87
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
R['fire2']=['#3a0818','#8c1420','#d83a18','#ff8420','#ffcc40','#fff4a0','#ffffff']; R['smoke']=['#0c0a1a','#241c34','#443450','#745c70','#a88c90']
def glow(w,h,fn,ram,k=12):
    o=np.zeros((h,w,4),np.uint8); c=ramp(ram,k)
    for y in range(h):
        for x in range(w):
            v=np.mean([fn((x+a)-w/2,(y+b)-h/2) for a in(.25,.75) for b in(.25,.75)])
            if v>.08: o[y,x,:3]=c[int(np.clip(v*k,0,k-1))]; o[y,x,3]=255
    return o
R['blue']=['#0a1050','#1440b0','#2090f0','#80e0ff','#ffffff']; R['green']=['#043028','#0a8050','#30e078','#c0ffb0','#ffffff']; R['pink']=['#30084a','#a01890','#ff50b0','#ffc0e0','#ffffff']
bolt=lambda ram,w=18,h=6:glow(w,h,lambda x,y:np.clip(1.25-abs(y)/(h*.5)*(1.1)-(np.clip(-x/(w*.5),0,1)**1.5)*.9-np.clip(x/(w*.5)-.55,0,1)*2.2,0,1),ram)
orb=lambda ram,s=9:glow(s,s,lambda x,y:np.clip(1.35-np.hypot(x,y)/(s*.5)*1.25,0,1),ram)
def beam(w,h,ram,ph=0): return glow(w,h,lambda x,y:np.clip(1.2-abs(y)/(h*.5)*(1.05+.25*np.sin(x*.5+ph)),0,1),ram)
def capsule(ram,icon,t=0):
    o=np.array(Image.fromarray(color(*render([(torus((0,0,0),.80,.17,2),'gold'),(ell((0,0,0),(.66,.66,.5)),'glass')],(18,18),unit=8.8,yaw=.35*np.sin(t),pitch=.15),k=12)))
    c=ramp(ram,8); G={'S':["..#..",".###.","#.#.#","..#..","..#.."],'M':["..#..",".###.",".###.",".###.","#.#.#"],'L':["#....",".#...","#####",".#...","#...."],'W':["#...#",".#.#.","..#..",".#.#.","#...#"],'O':[".###.","#...#","#.#.#","#...#",".###."],'B':["....#",".##.#","####.","####.",".##.."]}[icon]
    for y in range(18):
        for x in range(18):
            r=np.hypot(x-8.5,y-8.5)
            if r<5.4: o[y,x,:3]=c[int(np.clip(5-r*.6-(y-8)*.25,0,7))]; o[y,x,3]=255
    for y,l in enumerate(G):
        for x,ch in enumerate(l):
            if ch=='#': o[6+y+1,6+x+1,:3]=c[0]; 
    for y,l in enumerate(G):
        for x,ch in enumerate(l):
            if ch=='#': o[6+y,6+x,:3]=(255,255,255)
    return o
def splash(k):
    r=np.random.default_rng(3); o=np.zeros((22,20,4),np.uint8); c=ramp('blue',8)
    for i in range(70):
        vx=r.uniform(-1,1); vy=r.uniform(1.6,5)*(1-abs(vx)*.6); t=k*.75+.5; x=10+vx*t*2.2; y=21-(vy*t-.62*t*t)
        for dx in(0,1):
            if 0<=int(x+dx)<20 and 0<=int(y)<22: o[int(y),int(x+dx),:3]=c[int(r.integers(4,8))]; o[int(y),int(x+dx),3]=255
    return o
