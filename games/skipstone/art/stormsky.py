"""The sky of the storm fleet, composed cloud by cloud: a moon that stays hidden behind
a small black cloud, beams that fall from there to the sea, banks with a silver lining
on the side of the light, and a second rift at the horizon. It repeats after 512 pixels.
"""
import numpy as np
W,H=512,124
X,Y=np.meshgrid(np.arange(W)+.5,np.arange(H)+.5)
B4=(np.array([[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]])+.5)/16-.5
def wrap(d): return (d+W/2)%W-W/2
GAP=(322,44)                    # where the moon stands behind the clouds
def glow(cx,cy,rx,ry,p=2.): q=np.hypot(wrap(X-cx)/rx,(Y-cy)/ry); return np.clip(1-q,0,1)**p
def sky():
    v=np.interp(Y,[0,30,60,84,104,114,124],[.04,.10,.18,.27,.36,.42,.46])
    v=v+.52*glow(*GAP,150,92,1.6)+.30*glow(*GAP,52,46,1.1)+.34*glow(GAP[0],124,120,34,1.3)+.16*glow(66,120,110,40,1.4); return v
def grow(P,rng,kids=(5,5),scale=.46):
    """Adds small puffs around the rim of the large ones, two times, as cauliflower clouds have them."""
    out=[(x,y,r,0) for x,y,r in P]; last=out
    for n,_ in enumerate(kids):
        new=[]
        for x,y,r,d in last:
            for k in range(kids[n]):
                a=rng.uniform(0,2*np.pi); q=r*rng.uniform(.62,.98); new.append((x+np.cos(a)*q*1.35,y+np.sin(a)*q*.8-r*.05,r*rng.uniform(scale*.7,scale*1.15),d+1))
        out+=new; last=new
    return out
def bank(v,P,seed,dark,light,reach,squash=1.45,kids=(6,5),flat=None,src=GAP):
    """Paints one bank of cloud over v. Each puff is lit from the side of the moon; far from it little light arrives."""
    rng=np.random.default_rng(seed); Q=grow(P,rng,kids); far=lambda q:np.hypot(wrap(src[0]-q[0]),(src[1]-q[1])*1.6)
    Q.sort(key=lambda q:far(q)-q[2]*.6); S=np.zeros_like(v); cover=np.zeros(v.shape,bool)
    for x,y,r,d in Q:
        dx,dy=wrap(X-x)/(r*squash),(Y-y)/r; w=np.arctan2(dy,dx); q=np.hypot(dx,dy)*(1+.07*np.sin(w*5+x)+.05*np.sin(w*9+y)); m=q<1
        if flat is not None: m&=Y<flat+np.sin(X*.09+seed)*1.6
        if not m.any(): continue
        gx,gy=wrap(src[0]-x),src[1]-y; D=np.hypot(gx,gy*1.3); L=np.array([gx,gy-16-10*(D>90)]); L=L/max(np.hypot(*L),1); e=dx*L[0]+dy*L[1]; u=dx*L[1]-dy*L[0]
        deep=(np.sqrt(np.clip(1-u*u,0,1))-e)*r                                       # pixels to the lit edge of the puff
        near=np.exp(-(D/reach)**2); t=dark+(light-dark)*((.25+.75*near)*np.exp(-deep/(1.6+2.6*near+r*.10))+.20*near+.10*np.clip(-dy,0,1)); S[m]=t[m]; cover|=m
    return np.where(cover,S,v)
LOW=(60,128)                    # a rift at the horizon, that lights the storm from below
def rays(v):
    """Beams that fall from the gap onto the sea."""
    a=np.degrees(np.arctan2(wrap(X-GAP[0]),Y-GAP[1]+14)); d=np.hypot(wrap(X-GAP[0]),Y-GAP[1]+14); f=np.zeros_like(v)
    for c,w,k in((-52,5,.10),(-38,3,.13),(-27,5,.17),(-12,3,.12),(-3,4,.15),(9,3,.18),(21,5,.15),(33,3,.12),(47,6,.11)): f=np.maximum(f,k*np.clip((1-np.abs(a-c)/w)*2.5,0,1))
    return v+f*np.clip((d-16)/20,0,1)*np.clip(1.25-d/135,0,1)*(Y>GAP[1]-10)
def streaks(v,L):
    for x,y,w,h,t in L:
        q=(wrap(X-x)/w)**2+((Y-y-np.sin(X*.05+x)*1.4)/h)**2; m=q<1; v=np.where(m,t+.16*np.clip((Y-y)/h,-.4,1),v)
    return v
def clouds():
    v=rays(sky())
    v=streaks(v,((250,17,60,2.2,.36),(385,24,70,2.6,.40),(60,86,100,2.4,.24),(130,99,110,2,.32),(470,99,90,2,.34),(400,90,70,1.8,.36),(20,108,90,1.6,.44)))
    v=bank(v,[(8,98,6),(24,96,8),(40,92,9),(58,90,11),(80,93,9),(98,97,6),(150,96,7),(168,93,10),(188,96,8),(204,99,5)],3,.13,.74,120,1.7,(6,5),103,LOW)
    v=bank(v,[(420,94,8),(440,90,11),(462,94,9),(484,96,7)],4,.12,.72,190,1.7,(6,5),102)
    v=streaks(v,((330,104,120,1.8,.52),(210,107,70,1.4,.42),(70,112,100,1.6,.52)))
    v=bank(v,[(120,62,14),(146,56,18),(176,60,15),(204,66,11),(100,70,10),(226,71,8),(240,74,5),(249,76,3.4),(256,77.5,2.2)],5,.08,.95,140,1.5,(7,6),81)
    v=bank(v,[(400,60,13),(424,54,18),(452,58,17),(480,64,13),(506,70,10),(382,66,9)],8,.08,1.0,130,1.5,(7,6),80)
    v=bank(v,[(300,53,7),(314,50,9),(331,48,11),(348,52,8),(362,56,5),(286,57,4)],21,.06,.86,24,1.6,(7,6),60)
    v=bank(v,[(20,40,18),(52,36,22),(88,31,22),(-14,37,20),(0,46,12),(36,50,12),(70,48,13)],11,.05,.62,130,1.6,(7,6),None,LOW)
    v=bank(v,[(118,26,18),(150,22,18),(182,17,18),(212,12,16),(238,6,13)],12,.04,.95,130,1.6,(7,6))
    v=bank(v,[(490,28,20),(460,20,20),(430,14,18),(402,8,15),(374,1,13),(342,-5,12),(300,-6,13),(268,-3,14)],14,.03,1.0,105,1.6,(7,6))
    v=bank(v,[(20,8,20),(60,6,20),(100,0,20),(150,-4,18),(480,0,20),(440,-6,16)],17,.02,.36,170,1.8,(6,6),None,LOW)
    return v
def dither(v,first=1,n=40,lev=20,soft=.8):
    """Few tones with a pattern between them: lev tones out of the n of the ramp."""
    h,w=v.shape; q=np.clip(v,0,.999)*(lev-1); k=np.floor(q+.5+np.tile(B4,(h//4+1,w//4+1))[:h,:w]*soft); return (first+np.rint(k/(lev-1)*(n-1))).astype(np.uint8)
