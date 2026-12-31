"""The crystal caves: halls behind halls, a hole in the roof through which daylight falls
on the water, and far crystals that glow by themselves. It repeats after 512 pixels.
"""
import numpy as np
from stormsky import W,H,X,Y,wrap,dither
from crystals import Canvas, cluster, prism
SHAFT=322; xs=np.arange(W)+.5; ang=xs/W*2*np.pi
def glow(cx,cy,rx,ry,p=2.): return np.clip(1-np.hypot(wrap(X-cx)/rx,(Y-cy)/ry),0,1)**p
def rough(seed,amp):
    r=np.random.default_rng(seed); return sum(amp/k**.8*np.sin(ang*k+r.uniform(0,6.28)) for k in(3,5,8,13,21,34,55))
def teeth(L,sharp=1.5):
    h=np.zeros(W)
    for x,w,l in L: d=np.abs(wrap(xs-x))/w*(1+.22*np.sin(xs*.9+x)+.16*np.sin(xs*2.3+x)); h=np.maximum(h,l*np.clip(1-d,0,1)**sharp)
    return h
def layer(v,roof,floor,tone,seed,rim,top=0.):
    """A wall of rock with an opening between roof and floor, lit from the shaft and from the water."""
    m=(Y<roof[None])|(Y>floor[None]); up=Y<roof[None]; d=np.where(up,roof[None]-Y,Y-floor[None]); side=np.sign(wrap(SHAFT-X)); sl=np.where(up,-np.gradient(roof)[None],np.gradient(floor)[None])
    near=np.clip(1-np.abs(wrap(X-SHAFT))/210,0,1); fold=np.sin(X*.55+seed+np.sin(Y*.09+seed)*1.4+np.sin(X*.13)*2)*.6+np.sin(X*.21-Y*.05+seed)*.4
    crag=np.floor((d+3*np.sin(X*.35+seed)+2*np.sin(X*.11))/7); fold=fold*.6+.7*np.sin(crag*2.7+np.floor((X+crag*9)/11)*4.3)
    t=tone*(1+.30*fold)+top*Y/124+rim*np.exp(-d/2.6)*(.35+.9*near)*(1+.9*np.clip(sl*side*-1,-1,1)); t=t+rim*.35*(d<1.1); return np.where(m,np.clip(t,.012,.9),v)
def base():
    v=np.interp(Y,[0,50,90,112,124],[.12,.20,.30,.38,.44]); v=v+.42*glow(SHAFT,70,170,110,1.5)+.10*glow(60,110,120,50,1.5)
    # halls, from the farthest to the nearest
    roof=34+rough(1,5)+teeth([(20,10,20),(60,8,30),(96,12,16),(150,9,26),(188,8,36),(232,14,20),(262,7,30),(380,8,28),(410,12,18),(452,8,34),(494,10,22)]); floor=106-rough(2,3)-teeth([(40,14,16),(118,18,22),(196,12,18),(250,16,14),(396,16,20),(470,14,26)])
    roof=roof-30*np.clip(1-np.abs(wrap(xs-SHAFT))/64,0,1)**.6; v=layer(v,roof,floor,.215,1.,.16,.05)
    roof=20+rough(3,5)+teeth([(6,9,34),(44,7,22),(84,14,46),(128,9,20),(170,8,40),(214,10,24),(246,8,34),(398,9,40),(436,14,28),(476,8,48)]); floor=117-rough(4,2.4)-teeth([(8,14,20),(84,20,34),(142,10,12),(220,18,24),(414,20,28),(476,12,40)])
    roof=roof-26*np.clip(1-np.abs(wrap(xs-SHAFT))/60,0,1)**.6
    for x,w in((84,9),(476,7)): roof=np.where(np.abs(wrap(xs-x))<w,130,roof)                              # columns that have grown together
    v=layer(v,roof,floor,.115,2.,.22,.05); F2=floor; R2=roof
    for x,w in((84,9),(476,7)): u=wrap(X-x)/(w*(1+.8*np.abs((Y-62)/62)**2.4)); m=np.abs(u)<1; s=np.sign(wrap(SHAFT-x)); t=.13+.10*(u*s)+.045*np.sin(u*8+np.sin(Y*.10)*1.5)+.05*(np.sin(Y*.33+u*1.5+np.sin(Y*.09)*3)>.7)+.12*(u*s>.8); v=np.where(m,t,v)
    # the shaft of light, with folds of dust, and its hole in the roof
    c=wrap(X-SHAFT)+(Y-6)*.10; half=17+(Y-6)*.20; q=c/half; fold=.5+.5*np.sin(q*7.3+1)*np.sin(q*3.1+.4); beam=np.clip((1-np.abs(q))*3.4,0,1)*(.24+.20*fold)*np.interp(Y,[0,20,90,124],[1.25,1.,.80,1.1]); v=v+beam
    roof=8+rough(5,3.4)+teeth([(30,8,16),(62,10,24),(108,7,14),(140,9,28),(200,11,20),(236,7,12),(268,9,24),(380,9,22),(428,8,14),(456,11,26),(500,8,18)]); roof=roof+8*np.exp(-((np.abs(wrap(xs-SHAFT))-32)/9)**2); v=layer(v,roof,np.full(W,200.),.045,3.,.40)
    a=np.arctan2(Y-5,wrap(X-SHAFT)*.36); q=np.hypot(wrap(X-SHAFT)/30,(Y-4.6)/8.6)*(1+.10*np.sin(a*5+1)+.07*np.sin(a*11)); v=np.where(q<1.28,.10+.34*(Y>5)*np.clip(1.28-q,0,.28)/.28,v); v=np.where(q<1,1.0-.10*q-.05*(np.sin(X*.31)*np.sin(Y*.8+X*.1)>.4),v)     # daylight, and the lit lip below it
    beam=np.clip((1-np.abs(c/half))*3.4,0,1)*(Y>10)*(q>=1)*np.interp(Y,[10,24],[.42,0]); v=np.minimum(v+beam,1)
    pool=np.clip(1-np.abs(c)/52,0,1)*np.clip((Y-117)/3,0,1); v=v+.34*pool*(np.sin(X*.9)*np.sin(Y*1.7+X*.12)>-.2)
    r=np.random.default_rng(8)
    for _ in range(46):                                                                                  # motes in the light
        y=int(r.uniform(12,122)); x=int(SHAFT-(y-6)*.10+r.normal()*(9+y*.10))%W; v[y,x]=min(v[y,x]+.34,.98)
    c=Canvas(W,H)                                                                                         # crystals that glow in the far halls: place, 1 on the floor or -1 below the roof, size
    for x,s,k in((22,-1,1.),(48,1,.7),(118,1,1.),(150,1,1.5),(128,-1,.9),(196,-1,1.2),(212,1,.8),(238,1,1.1),(262,-1,.7),(384,1,.8),(402,1,1.5),(430,-1,1.),(452,1,.9),(500,1,1.2),(498,-1,.8)):
        y=(F2 if s>0 else R2)[x]+s*2; g=np.sin(x*1.7)*.25; L=[(-.85+g,13*k,1.7*k,-3*k),(.8+g,15*k,1.9*k,3*k),(-.35+g,20*k,2.4*k,-1.5*k),(.32+g,24*k,2.7*k,1.2*k)]; L=L if x%3 else [L[1],L[0],L[3],L[2]]
        L=[(a if s>0 else np.pi-a,l,w,q) for a,l,w,q in L]
        for z in(-W,0,W): cluster(c,x+z,y,L,'far',2,14,x<SHAFT and x>80)
        v=v+.17*glow(x,y-s*10*k,40*k,34*k,1.5)
    return np.clip(v,0,1),c.p
