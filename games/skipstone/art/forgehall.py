"""The hall of the forge, where the colossi were cast: a round furnace mouth that blazes
behind its grate, vaults that vanish in the heat, falls of molten bronze, and smoke that
the lava lights from below. Composed for 512 pixels, after which it repeats.
"""
import numpy as np
from stormsky import W,H,X,Y,wrap,bank,dither
MOUTH=(322,58); FALLS=((66,34,6.),(196,22,3.2),(452,26,4.2))      # column, row of the spout, half width
rnd=np.random.default_rng(31)
def glow(cx,cy,rx,ry,p=2.): return np.clip(1-np.hypot(wrap(X-cx)/rx,(Y-cy)/ry),0,1)**p
def heat():
    v=np.interp(Y,[0,40,70,96,112,124],[.13,.20,.29,.40,.50,.60]); v=v+.42*glow(*MOUTH,150,100,1.4)
    for x,y,w in FALLS: v=v+.05*w**.6*glow(x,124,60,34,1.3)+.030*w*np.clip(1-np.abs(wrap(X-x))/(w*6),0,1)**2*(Y>y)
    return v
def vaults(v):
    """Two rows of arches. The far ones drown in the haze, and the light comes out of them."""
    for n,top,spring,foot,half,dark,off in((12,56,80,124,.33,.10,8),(6,26,64,124,.38,.13,22)):
        p=W/n; u=(X-off+p/2)%p-p/2; q=np.abs(u)/(p*half); arch=(Y>spring-np.sqrt(np.clip(1-q**2,0,1))*p*half*1.0)&(q<1); wall=(Y>top)&~arch
        v=np.where(wall,v*(1-dark*2.6)-dark*.45,v)
        ring=np.abs(np.hypot(u,np.minimum(Y-spring,0))-p*half-1.6)<1.6; ring&=~arch&(Y>top); joint=(np.floor(np.arctan2(np.minimum(Y-spring,0),u)*n**-.3*9)%2==0); v=np.where(ring,v+np.where(joint,.10,.05),v)   # voussoirs
        cor=(np.abs(Y-top-1)<1)|(np.abs(Y-top-5)<.6); v=np.where(cor,v+.06,v)                         # cornice
        cap=wall&(np.abs(Y-spring)<1.2); v=np.where(cap,v+.09,v)
        fl=wall&(Y>spring+2)&(q>1.12)&(np.floor(X-off)%3==0); v=np.where(fl,v-.045,v)              # flutes of the pillars
    return v
def mouth(v):
    """The furnace: rings of stone around a grate, white behind it."""
    cx,cy=MOUTH; dx=wrap(X-cx); dy=Y-cy; d=np.hypot(dx,dy); a=np.arctan2(dy,dx)
    # below it the bronze runs down a stair between two walls of large stones
    wide=np.interp(Y,[cy,cy+34,124],[14,15,24]); wall=(np.abs(dx)<wide+np.interp(Y,[cy,124],[20,14]))&(Y>cy); row=np.floor((Y-cy)/7); col=np.floor((np.abs(dx)-wide+(row%2)*6)/12)
    t=.17+.05*np.sin(row*5.1+col*7.7+np.sign(dx))+.24*np.exp(-(np.abs(dx)-wide)/3.); t=np.where(((Y-cy)%7<1)|((np.abs(dx)-wide+(row%2)*6)%12<1),t*.45,t); v=np.where(wall,t,v)
    st=(Y-cy-31)%10; lane=np.floor(dx/2.); run=(np.abs(dx)<wide)&(Y>cy); t=.95-.30*(np.abs(dx)/wide)**2-np.where(st<6,.18+.12*np.sin(lane*2.7+np.floor((Y-cy-31)/10)*1.9),0); t=np.where((st>=6)&(st<7),1.,t); v=np.where(run,t,v)
    for r0,r1,n,t,t2 in((39,46,28,.17,.28),(31,38,20,.24,.46)):
        m=(d>=r0)&(d<r1)&((np.abs(dx)>14)|(dy<0)); f=(d-r0)/(r1-r0); k=a/(2*np.pi)*n; j=np.abs((k+.5)%1-.5)*2*np.pi*d/n<.7
        w=t2-(t2-t)*f+.05*np.sin(np.floor(k)*7.7); w=np.where(j,t*.45,w); w=np.where(d<r0+1.2,t2+.30,w); v=np.where(m,w,v)
    m=(d<31)&((dy<20)|(np.abs(dx)>14)); v=np.where(m,1.04-.012*np.maximum(np.hypot(dx,(dy-8)*.8)-8,0)-.10*np.clip(np.sin(dx*.55+np.sin(dy*.22)*2.2),0,1)*np.clip((14-dy)/30,0,1),v)
    for k in(-20,-10,0,10,20): b=m&(np.abs(dx-k)<1.6)&(dy<18); v=np.where(b,.12+.25*(dx-k<-.6),v)                # grate
    for k in(-14,2,18): b=m&(np.abs(dy-k)<1.3); v=np.where(b,.12+.25*(dy-k>.3),v)
    return v
def beams(v):
    cx,cy=MOUTH; dx=wrap(X-cx); dy=Y-cy; d=np.hypot(dx,dy); a=np.degrees(np.arctan2(dx,dy)); f=np.zeros_like(v)
    for c,w,k in((-66,5,.12),(-50,4,.15),(-33,5,.17),(-17,3,.13),(-3,4,.15),(12,4,.17),(28,4,.13),(45,6,.16),(62,4,.11)): f=np.maximum(f,k*np.clip((1-np.abs(a-c)/w)*2.5,0,1))
    return v+f*np.clip((d-46)/8,0,1)*np.clip(1.35-d/125,0,1)
def falls(v):
    """Molten bronze that pours out of stone spouts."""
    for x,y,w in FALLS:
        d=wrap(X-x); s=np.sin(Y*.05+x)*.8; h=(Y-y)/(124-y); half=w*(1-.25*np.clip(h*4,0,1)+.45*np.clip(h-.75,0,1)*4)
        m=(np.abs(d-s*h)<half)&(Y>y); q=(d-s*h)/half; stream=.97-.34*np.abs(q)**1.6-.26*(np.sin(np.floor(d-s*h)*2.3+x)*np.sin(Y*.10+np.floor(d)*1.9)>.35)
        v=np.where(m,stream,v); e=(np.abs(np.abs(d-s*h)-half-1)<1)&(Y>y); v=np.where(e,np.maximum(v,.40),v)
        # the spout: a slab with a lip, on two brackets
        g=(np.abs(d)<w+7)&(Y>y-9)&(Y<=y+1); t=.13+.16*(Y>y-1)+.12*(np.abs(Y-y+8)<1)+.07*(np.floor(np.abs(d)/3)%2); g&=~((np.abs(d)<w)&(Y>y-3)); v=np.where(g,t,v); lip=(np.abs(d)<w+1)&(np.abs(Y-y+3)<1.2); v=np.where(lip,.88,v)
        for z in(-1,1): b=(np.abs(d-z*(w+4))<2.2)&(Y>y)&(Y<y+9-np.abs(d-z*(w+5))*2); v=np.where(b,.17,v)
    return v
def roof(v):
    """Rock overhead, with teeth that the glow catches from below."""
    x=np.arange(W)+.5; a=x/W*2*np.pi; h=9+4*np.sin(a*3+1)+3*np.sin(a*7+2)+1.6*np.sin(a*17)+1.*np.sin(a*41+1)
    T=((14,7,15),(34,5,9),(92,8,20),(112,5,11),(140,9,13),(168,5,18),(226,8,16),(248,5,10),(272,7,13),(384,7,14),(402,5,22),(424,8,12),(486,8,21),(502,5,12))
    for c,w,l in T: d=np.abs(wrap(x-c))/w; h=np.maximum(h,9+l*np.clip(1-d,0,1)**1.4)
    h=h-9*np.clip(1-np.abs(wrap(x-MOUTH[0]))/70,0,1); m=Y<h[None]; dep=h[None]-Y; side=np.gradient(h)[None]; toward=np.sign(wrap(MOUTH[0]-x))[None]
    t=.03+.30*np.exp(-dep/2.2)*(1+.9*np.clip(-side*toward,-1,1))+.03*(np.sin(X*.7+Y*.5+np.sin(Y*.4+X*.13)*2)>.6); return np.where(m,np.clip(t,.01,.6),v)
def chains(v,L=((206,60),(238,38),(414,54),(16,46),(120,64))):
    for x,y in L:
        d=wrap(X-x); k=(Y%6); link=np.where(k<4,(np.abs(np.abs(d)-1.6)<.8)|((k<1)&(np.abs(d)<1.8)),np.abs(d)<.8); m=link&(Y<y); v=np.where(m,.03+.12*(d*np.sign(wrap(MOUTH[0]-x))>.5),v)
        hook=(np.abs(np.hypot(d,Y-y-3)-3.4)<1)&~((d<0)&(Y<y+3)); v=np.where(hook,.05+.2*(Y>y+5),v)
    return v
def sparks(v,n=70):
    r=np.random.default_rng(5)
    for _ in range(n):
        c=[(66,40),(196,22),(452,28),(322,60)][r.integers(4)]; x=int(c[0]+r.normal()*c[1])%W; y=int(123-r.exponential(28)); 
        if y>14: v[y,x]=.92; 
        if y>14 and r.random()<.3: v[y-1,(x+1)%W]=.55
    return v
def hall():
    v=beams(vaults(heat())); up=lambda x:(x,190)
    v=mouth(v); v=falls(v)
    for x,_,w in FALLS: v=bank(v,[(x-w*3.4,122,w*.8),(x-w*2,120,w),(x+w*2.1,120,w*.9),(x+w*3.6,122.5,w*.7)],int(x),.30,.95,60,1.7,(6,4),None,(x,112))       # steam at the foot
    v=bank(v,[(2,44,13),(28,36,17),(104,34,16),(130,40,14),(156,34,15)],11,.06,.72,170,1.6,(7,6),None,up(66))
    v=bank(v,[(234,30,14),(258,22,15),(284,12,13),(312,6,11),(346,6,12),(372,14,13),(396,24,15)],14,.06,.92,120,1.6,(7,6),None,(322,80))
    v=bank(v,[(478,40,15),(500,30,16),(424,34,11)],19,.06,.72,170,1.6,(7,6),None,up(452))
    v=chains(roof(v)); return sparks(v)
