"""The enemies of the furnace: cold iron, soot and bone, with fire inside, so that they stand out against the glow. They face left.

SPRITES lists them as storm.py does. The golem stands on SLAB.
"""
from pixels import *
from foes import turn
from storm import limb, shift1
IRON=[(.14,7),(.32,6),(.52,4),(.76,2),(1,1)]; HOT=[(.3,15),(.55,13),(.8,10),(1,7)]; BONE=[(.2,11),(.45,9),(.7,7),(1,4)]; BRASS=[(.22,9),(.45,7),(.72,5),(1,3)]
def eye(c,x,y,r=1.6): c.put(c.ellm(x,y,r+1,r+.9),'steel',0); c.put(c.ellm(x,y,r,r*.9),'fire2',15); c.dot(int(x-.5),int(y+.4),'fire2',11)
def firebat(i):
    """A bat of soot. Its wings are embers behind black bones: up, level and down."""
    c=Canvas(44,32); b=(1,0,-1)[i]; y=16+b
    tip=[(33,1),(43,11),(34,30)][i]; near=[[(17,14),(21,4),(33,1),(39,6),(33,8),(34,13),(28,12),(27,17),(21,18)],[(17,14),(27,8),(43,11),(40,17),(35,15),(32,20),(27,17),(24,21),(20,19)],[(17,15),(29,14),(38,20),(34,30),(31,24),(27,28),(25,22),(20,25),(18,20)]][i]
    far=[[(15,13),(11,5),(16,0),(21,1),(19,5),(21,9),(18,13)],[(15,13),(17,5),(26,1),(30,3),(25,6),(24,10),(18,14)],[(15,14),(24,9),(32,9),(33,13),(28,13),(25,16),(18,17)]][i]
    for p,k in((far,3),(near,0)):
        p=[(x,q+b) for x,q in p]; m=c.polym(p); d=np.hypot(c.X-p[0][0],c.Y-p[0][1]); c.shade(m,'fire2',(5.5+k*-.8 if k else 5.5)+d/26*(5 if k else 8.5)); 
        for q in p[2:-1:2]: c.line(*p[0],*q,'violet',1,m); c.line(p[0][0],p[0][1]+1,q[0],q[1]+1,'violet',3,m) if not k else 0
        c.path(p[:3],'violet',2 if k else 6); c.path([(x,q+1) for x,q in p[:3]],'violet',1)
    limb(c,[(9,y-2),(16,y),(22,y+3)],[4.4,4.6,2],'violet',[(.25,6),(.5,4),(.75,2),(1,1)]); limb(c,[(22,y+3),(28,y+5)],[1.4,.5],'violet',[(.5,4),(1,1)])
    ball(c,8,y-2,5,4.6,'violet',[(.22,7),(.45,5),(.72,3),(1,1)]); c.poly([(5,y-5),(4,y-12),(9,y-6)],'violet',6); c.poly([(9,y-6),(12,y-11),(13,y-5)],'violet',3); c.line(5,y-6,5,y-10,'fire2',9)
    eye(c,5.6,y-3,1.3); c.poly([(2,y-.4),(8,y),(6,y+2.6),(3,y+2)],'crimson',2); c.dot(3,y+1,'ivory',11); c.dot(6,y+1,'ivory',11); c.line(13,y+4,12,y+7,'violet',5); c.line(16,y+4,16,y+7,'violet',3)
    c.outline(lit=4.6,dark=.8,skip=('fire2','ivory')); return c.p
def skull(i):
    """A skull that burns. The flame behind it flickers, and the jaw snaps."""
    c=Canvas(37,28); y=15; X,Y=c.X+.5,c.Y+.5
    F=[[(12,3),(20,0),(19,4),(29,2),(27,7),(38,6),(32,11),(41,14),(33,16),(37,21),(27,20),(26,25),(18,23)],[(12,3),(17,1),(20,4),(27,0),(28,6),(36,3),(33,9),(40,10),(34,14),(41,19),(31,18),(31,24),(22,21),(18,23)],[(12,3),(22,1),(22,5),(32,5),(29,9),(41,8),(34,13),(39,17),(32,17),(34,24),(25,21),(22,25),(17,23)]][i]
    F=[(14+(x-14)*(.82 if x>14 else 1),13+(q-13)*.9) for x,q in F]; m=c.polym(F); q=np.hypot((X-14)*.8,(Y-13)*1.25); c.shade(m,'fire2',15.6-q*.46+np.sin(X*.9+i*2+Y*.6)*.8); f=c.polym([(14+(x-14)*.55,13+(a-13)*.5) for x,a in F]); c.shade(f,'fire2',16-q*.16)
    j=(3,1,4)[i]; c.poly([(6,y+4+j),(16,y+4+j),(20,y+1),(20,y+5),(15,y+8+j),(7,y+8+j)],'ivory',6); c.line(6,y+4+j,15,y+4+j,'ivory',9)
    if j>1: c.poly([(5,y+4),(18,y+3),(16,y+5+j-1),(6,y+4+j)],'fire2',12)
    m=c.ellm(13,y-4,10.4,9.4)|c.polym([(3,y),(20,y),(18,y+5),(5,y+5)]); c.put(m,'ivory',steps(np.hypot(X-8,Y-6)/18,BONE))
    for x in range(6,18,3): c.line(x,y+2,x,y+5,'ivory',3)
    for x,r in((7.4,3.),(15.4,3.3)): c.put(c.ellm(x,y-3,r,3.2),'steel',0); c.put(c.ellm(x,y-2.6,r*.5,1.5),'fire2',14)
    c.poly([(9.6,y+.6),(11.4,y-2),(12.8,y+.8)],'steel',0); c.path([(13,y-13),(15,y-10),(13.6,y-8)],'ivory',3); c.path([(17,y-12),(19,y-8)],'fire2',12); c.path([(3,y-6),(10,y-7)],'ivory',11); c.path([(12,y-7),(19,y-6)],'ivory',9)
    c.crest(12,6,2,'crimson')
    c.outline(lit=6,dark=1.4,skip=('fire2',)); return c.p
def worm_head(i):
    """The lava worm. 0 to 2 with the jaws shut, 3 to 5 open; each to the left, up and down to the left."""
    o=i>2; a=(0,.62,-.62)[i%3]; c=Canvas(48,44); cx,cy=26,22; T=turn(a,cx,cy); L=lambda x,y:T([(x,y)])[0]
    X=(c.X+.5-cx)*np.cos(a)+(c.Y+.5-cy)*np.sin(a); Y=(c.Y+.5-cy)*np.cos(a)-(c.X+.5-cx)*np.sin(a); g=6 if o else 0
    for x,y,k in((3,-10,9),(9,-9,8),(14,-7,6)): c.poly(T([(x-3,y+2),(x+3,y-k),(x+3,y+2)]),'steel',5); c.line(*L(x-3,y+1),*L(x+3,y-k),'steel',7)
    # a ring of plates around a mouth of fire
    m=(np.hypot((X-3)/14,Y/11.5)<1); c.put(m,'steel',steps(np.clip((Y+11.5)/23,0,1),IRON)); 
    for x in(-3,3,9): r=m&(np.abs(X-x-(Y/11.5)**2*3)<.9); c.put(r,'fire2',steps(np.clip((Y+11)/22,0,1),[(.3,8),(.6,11),(1,13)])); c.put(shift1(r)&m&~r,'steel',0)
    q=c.ellm(*L(-9,0),4.6+g*.3,8.6+g*.25,a); c.put(q,'steel',0); q=c.ellm(*L(-9,0),3.4+g*.3,7+g*.25,a); c.shade(q,'fire2',15.5-np.hypot((X+9)*1.1,Y)*(.75 if o else 1.1))
    for s in(-1,1):                                                                                          # jaws like the tongs of a smith
        p=T([(-5,s*8),(-13-(-2 if o else 0),s*(11+g*.6)),(-21+(2 if o else 0),s*(2.4+g))]); limb(c,p,[3.4,2.6,.7],'ivory',[(.3,11),(.55,8),(1,5)] if s<0 else [(.3,8),(.6,6),(1,4)],1); c.put(c.ellm(*p[0],2.4,2.4),'gold',7 if s<0 else 5)
        for x in(-11,-8): 
            if o: c.poly(T([(x-1.4,s*7.6),(x+1.4,s*7.6),(x,s*3.6)]),'ivory',10)
    for x,y in((-1,-7.4),(4,-8.6)): eye(c,*L(x,y),1.2)
    c.outline(lit=5,dark=.8,skip=('fire2','ivory')); return c.p
def worm_body(i):
    """A ring of the worm: slabs of slag around a core of fire. It fits at any angle."""
    d=(22,19,16)[i]; r=d/2-.1; h=d/2; c=Canvas(d,d); m=c.ellm(h,h,r,r); y=(c.Y+.5-h)/r; x=(c.X+.5-h)/r; n=np.hypot(x+.42,y+.55)/1.68; c.put(m,'steel',steps(n,IRON))
    K=[(-.95,-.05),(-.45,.12),(-.1,-.12),(.35,.14),(.95,0)]; J=[((-.45,.12),(-.62,.85)),((-.1,-.12),(-.16,-.98)),((.35,.14),(.42,.95)),((.62,.07),(.75,-.62))]
    P=lambda q:(h+q[0]*r,h+q[1]*r)
    for a,b in list(zip(K,K[1:]))+J: g=c.linem(*P(a),*P(b))&m; c.put(np.roll(g,-1,0)&m,'steel',0); c.put(g,'fire2',11 if (a,b) in J else 14)
    for q in K[1:4]: c.dot(int(P(q)[0]),int(P(q)[1]),'fire2',15); c.dot(int(P(q)[0]),int(P(q)[1])+1,'fire2',12)
    c.outline(lit=5,dark=.8,skip=()); return c.p
def worm_tail():
    c=Canvas(24,18); m,u=c.limb([(5,9),(13,9),(22,9)],[4.8,3.6,.6]); c.put(m,'steel',steps((u+1)/2,IRON))
    for x in(8,12,16): c.line(x,4,x+1,13,'fire2',12,m); c.line(x+1,4,x+2,13,'steel',0,m)
    c.outline(lit=5,dark=.8,skip=('fire2',)); return c.p
def slab():
    """A slab of slag that drifts on the lava."""
    c=Canvas(58,18); m=c.polym([(3,8),(10,5),(24,6),(38,4),(50,6),(56,9),(52,14),(40,17),(18,17),(6,14)]); top=c.polym([(3,8),(10,5),(24,6),(38,4),(50,6),(56,9),(46,11),(32,10),(18,12),(8,10)])
    c.shade(m,'steel',2.4-(c.Y-10)*.22); c.shade(top,'steel',5.2-(c.X-6)*.05+.7*np.sin(c.X*.7+c.Y*2)); c.path([(3,8),(10,5),(24,6),(38,4),(50,6)],'steel',7)
    for p in([(8,10),(18,12),(32,10),(46,11),(56,9)],): c.path(p,'steel',0,m); c.path([(x,y+1) for x,y in p],'steel',3,m)
    for p in([(18,12),(16,15),(18,17)],[(32,10),(35,14),(33,17)],[(46,11),(44,15)],[(24,6),(27,8),(25,11)],[(38,4),(40,7),(38,10)]): c.path(p,'fire2',11,m); c.dot(*[int(v) for v in p[1]],'fire2',14)
    c.outline(lit=4,dark=.6,skip=('fire2',))
    for x in range(5,54):
        if np.sin(x*.8)+np.sin(x*.33)>-.4: c.dot(x,16+(8<x<50),'fire2',14 if x%5 else 12)
    return c.p
def golem(i):
    """A hunched golem of cast iron with a furnace in its chest. 0 and 1 breathe, 2 lifts the hammer, 3 has struck."""
    c=Canvas(56,42); b=(0,1,0,2)[i]; X,Y=c.X+.5,c.Y+.5; x0=(32,32,33,29)[i]
    P=[[(x0+6,16+b),(x0+3,26+b),(16,26+b)],[(x0+6,16+b),(x0+3,27+b),(16,27+b)],[(x0+7,14),(46,20),(47,11)],[(x0+5,17+b),(26,27),(17,28)]][i]; D=[(-.12,-1),(-.12,-1),(-.1,-1),(-1,.22)][i]; L=(15,15,6,8)[i]
    def arm(p,far): limb(c,p,[4,3.2,3.4],'steel',[(.4,3),(1,1)] if far else IRON,1)
    for x,far in((x0+6,1),(x0-4,0)): limb(c,[(x,28+b),(x-1,37)],[3.6,3.2],'steel',[(.4,3),(1,1)] if far else IRON,1); m=c.polym([(x-6,38),(x+3,37),(x+4,41.9),(x-7,41.9)]); c.put(m,'steel',steps(np.clip((X-x+7)/11,0,1),[(.4,2),(1,1)] if far else [(.25,7),(.5,5),(1,2)]))
    arm([(x0-7,16+b),(x0-13,21+b),(17,30+b)] if i<2 else [(x0-7,16+b),(x0-12,23+b),(x0-9,28+b)],1)
    m=c.polym([(x0-13,14+b),(x0-8,8+b),(x0+7,7+b),(x0+13,13+b),(x0+10,22+b),(x0+7,30+b),(x0-7,30+b),(x0-10,23+b)]); c.put(m,'steel',steps(np.hypot(X-x0+9,Y-9-b)/24,IRON)); c.line(x0-7,28+b,x0+7,28+b,'gold',6); c.line(x0-7,29+b,x0+7,29+b,'gold',3)
    d=c.ellm(x0-2,21+b,6,5); c.put(d,'steel',0); d=c.ellm(x0-2,21+b,5,4); c.shade(d,'fire2',(13,14.4,15.6,12)[i]-np.hypot(X-x0+2,Y-22-b)*.9)
    for k in(-3,0,3): c.put(d&(np.abs(X-x0+2-k)<.6),'steel',0)
    # two chimneys on its back, and the head, low between the shoulders
    for x,h in((x0+4,3),(x0+9,6)): q=(np.abs(X-x)<1.8)&(Y>h+b)&(Y<11+b); c.put(q,'steel',np.where(X<x,5,2)); c.put((np.abs(X-x)<2.6)&(np.abs(Y-h-b)<1),'steel',np.where(X<x,7,3)); c.dot(int(x-.5),h+b-2,'fire2',14-i%2*3); c.dot(int(x+.5),h+b-1,'fire2',11)
    hx,hy=x0-6,9+b; m=c.polym([(hx-6,hy-1),(hx-3,hy-5),(hx+3,hy-5),(hx+6,hy),(hx+4,hy+5),(hx-4,hy+6),(hx-7,hy+3)]); c.put(m,'steel',steps(np.hypot(X-hx+4,Y-hy+4)/12,[(.25,7),(.5,5),(.8,3),(1,2)])); c.path([(hx-7,hy),(hx-1,hy-1),(hx+4,hy)],'steel',0); 
    for x in(hx-4,hx): c.put((np.abs(X-x-.5)<1.1)&(np.abs(Y-hy-1.6)<1),'fire2',15)
    c.line(hx-5,hy+4,hx+1,hy+4,'steel',0)
    # the hammer: a shaft of brass and a head of iron, hot at the face
    H=P[2]; dx,dy=np.array(D)/np.hypot(*D); q=(H[0]+dx*L,H[1]+dy*L); limb(c,[(H[0]-dx*6,H[1]-dy*6),q],[1.4,1.4],'gold',[(.4,8),(1,4)],1); n=(-dy,dx); R=lambda a,s:(q[0]+dx*a+n[0]*s,q[1]+dy*a+n[1]*s); m=c.polym([R(-4.6,-7.4),R(4.6,-7.4),R(4.6,7.4),R(-4.6,7.4)]); c.put(m,'gold',steps(np.clip(((X-q[0])+(Y-q[1])*.7+8)/16,0,1),BRASS))
    for s in(-3.6,3.6): c.line(*R(-4,s),*R(4,s),'gold',1,m); c.line(*R(-4,s*.72),*R(4,s*.72),'gold',9,m)
    arm(P,0); c.put(c.ellm(P[1][0],P[1][1],1.2,1.2),'fire2',13); c.path([(H[0]-3,H[1]-1),(H[0]+1,H[1]-3)],'steel',7)
    c.outline(lit=4.6,dark=.8,skip=('fire2',)); return c.p
def bellows(i):
    """A bellows that hangs in the air on hot breath: open, half shut and shut, when it blows sparks."""
    h=(14,11,7)[i]; c=Canvas(38,38); cy=18; X,Y=c.X+.5,c.Y+.5
    for x,s in((20,0),(28,1)): m,u=c.limb([(x,cy+h),(x+np.sin(i*2+s),cy+h+4),(x,cy+h+9-s*2)],[2.6,1.8,.4]); c.shade(m&(Y<37),'fire2',14-(Y-cy-h)*.9)
    # folds of leather between two boards that meet at the nozzle
    top=lambda x:cy-3-(h-3)*np.clip((x-10)/21,0,1); m=(X>10)&(X<33)&(np.abs(Y-cy)<cy-top(X)); u=(Y-cy)/(cy-top(X)); fold=np.abs((u*2.5+10)%1-.5)*2; c.put(m,'crimson',np.clip(3+fold*5.4-u*1.6-(X-10)*.06,1,10)); c.put(m&(fold<.22),'crimson',1); c.put(m&(np.abs(X-32)<1),'crimson',2)
    for x in(16,22,28): c.put(m&(X>x)&(X<x+1.4),'crimson',2)
    for s in(-1,1):
        P=[(8,cy+s*3),(34,cy+s*h),(35,cy+s*(h+3)),(8,cy+s*5.4)]; b=c.polym(P); c.put(b,'gold',steps(np.clip((X-8)/32,0,1),[(.3,8),(.7,6),(1,5)] if s<0 else [(.3,5),(.7,4),(1,2)]))
        for x in(14,21,28,32): c.dot(x,int(cy+s*(4.4+(h-2)*(x-8)/26)),'steel',7)
        limb(c,[(33,cy+s*(h+1)),(36,cy+s*(h+1))],[1.8,1.6],'steel',[(.5,7),(1,3)])
    m,f=c.span([(0,cy-2.6),(3,cy-3),(5,cy-2),(12,cy-6)],[(0,cy+2.6),(3,cy+3),(5,cy+2),(12,cy+6)]); c.put(m,'steel',steps(f,IRON)); c.put(c.ellm(1,cy,1.8,2),'fire2',(8,11,15)[i]); eye(c,14,cy-1,2.2)
    if i==2: 
        for x,y in((0,-5),(1,5)): c.dot(x,cy+y,'fire2',14)
    c.outline(lit=4.6,dark=.8,skip=('fire2',)); return c.p
SPRITES=[('FIREBAT',[lambda i=i:firebat(i) for i in range(3)],None),('SKULL',[lambda i=i:skull(i) for i in range(3)],(13,14)),('GOLEM',[lambda i=i:golem(i) for i in range(4)],(32,41)),('SLAB',[slab],(29,8)),
 ('BELLOWS',[lambda i=i:bellows(i) for i in range(3)],(21,18)),('WORM_HEAD',[lambda i=i:worm_head(i) for i in range(6)],(26,22)),('WORM_BODY',[lambda i=i:worm_body(i) for i in range(3)],None),('WORM_TAIL',[worm_tail],(6,9))]
def ladle(i):
    """A founder's ladle that woke up. 0 with its lip shut, 1 with a glow in it, 2 pouring. Only the face at the lip and the wheel at the back change."""
    st=lambda f,s:steps(f,s,4); c=Canvas(118,94); X,Y=c.X+.5,c.Y+.5
    # hook, yoke and its far side
    o=c.ellm(66,7,7,7)&~c.ellm(66,7,3.4,3.4); c.put(o,'steel',np.where(X+Y<70,7,3)); 
    for p,far in(([(66,14),(92,18),(103,30),(103,52)],1),([(66,14),(42,18),(31,30),(30,52)],0)): limb(c,p,[3.8,3.6,3.3,3.2],'steel',[(.3,5),(.6,3),(1,1)] if far else IRON,1)
    limb(c,[(58,14),(74,14)],[5,5],'gold',BRASS,1)
    # the melt inside, and the bucket
    c.put(c.ellm(66,40,38,7.6),'steel',1); m=c.ellm(66,40,35,5.8); c.shade(m,'fire2',15.4-np.abs(X-58)*.13+np.sin(X*.7)*.5)
    m,f=c.span([(28,41),(44,45.6),(66,47),(88,45.6),(104,41)],[(29,42),(36,74),(45,83),(66,86),(87,83),(96,74),(103,42)]); w=np.interp(Y,[41,74,86],[37,30,23]); u=np.clip((X-66)/w,-1,1); v=np.interp(u,[-1,-.72,-.4,0,.45,.8,1],[4,7,6,4.4,2.6,1.2,2]); c.shade(m,'steel',v-f*1.1)
    for x in np.arcsin(np.linspace(-.92,.92,9)): q=m&(np.abs(X-66-w*np.sin(x*1.0))<.6); c.put(q,'steel',np.clip(v-2.4,0,7))                        # staves of iron
    bow=np.sqrt(np.clip(1-u*u,0,1))*5
    for y,h in((46,3.),(71,2.6)):
        b=m&(np.abs(Y-y-bow+2)<h); g=np.clip((Y-y-bow+2+h)/(2*h),0,1); c.put(b,'gold',st(g,[(.25,9),(.55,7),(.8,4),(1,2)])-np.clip(u*3+.4,0,3)); c.put(shift1(b)&~b&m,'steel',1)
        for a in np.linspace(-1.2,1.2,9): x=66+np.interp(y,[41,74],[37,30])*np.sin(a); z=int(y+np.cos(a)*5-2); c.dot(x,z,'gold',9 if a<.3 else 6); c.dot(x+1,z+1,'gold',1)
    for p in([(60,50),(56,58),(60,64),(56,69)],[(84,50),(88,60),(84,66),(86,70)],[(56,58),(50,62)],[(88,60),(93,63)]): c.path([(x+1,y) for x,y in p],'steel',0,m); c.path(p,'fire2',12,m)                        # cracks
    # trunnions
    for x,far in((103,1),(30,0)): ball(c,x,52,8,8,'steel',[(.3,4),(.7,2),(1,1)] if far else IRON); ball(c,x,52,4.6,4.6,'gold',[(.4,5),(1,2)] if far else BRASS); c.put(c.ellm(x,52,1.4,1.4),'steel',0)
    # a furnace door in the middle, its heart
    c.put(c.ellm(71,63,12,11.4),'steel',0); c.put(c.ellm(71,63,11,10.4),'gold',st(np.hypot(X-66,Y-58)/20,BRASS)); c.put(c.ellm(71,63,8.4,7.8),'steel',0); d=c.ellm(71,63,7.6,7); c.shade(d,'fire2',14.6-np.hypot(X-71,Y-65)*.75)
    for x in(66,71,76): c.put(d&(np.abs(X-x)<.9),'steel',0)
    # the wheel that tilts it
    a=i*np.pi/6; h=np.hypot(X-106,Y-70); r=(h<11)&(h>8); c.put(c.ellm(106,70,11.8,11.8)&~c.ellm(106,70,7.2,7.2),'steel',0); c.put(r,'crimson',st(np.hypot(X-101,Y-65)/16,[(.25,10),(.5,8),(.75,6),(1,3)]))
    for k in range(4): b=a+k*np.pi/2; limb(c,[(106,70),(106+np.cos(b)*9,70+np.sin(b)*9)],[1.6,1.3],'crimson',[(.4,9),(1,5)])
    limb(c,[(92,68),(105,70)],[2.2,2.6],'steel',IRON); ball(c,106,70,3.4,3.4,'gold',BRASS)
    # the face at the lip: brow, eye, jaws like a spout
    g=(0,4,9)[i]; c.poly([(12,40),(34,37),(42,52),(36,66),(22,66),(10,60)],'steel',0)
    if g: m=c.poly([(6,50),(30,46),(34,60),(24,62+g),(6,56+g)],'fire2',13 if i==1 else 15); c.shade(m,'fire2',(12 if i==1 else 15.5)-np.abs(Y-53-g*.4)*.4)
    m=c.polym([(24,58+g*.6),(36,56),(40,64),(30,70+g*.5),(10,63+g),(3,58+g),(6,55+g),(14,58+g)]); c.put(m,'steel',st(np.clip((Y-55-g*.7)/13,0,1),IRON)); c.path([(3,57+g),(14,59+g),(25,59+g*.6)],'steel',7)
    m=c.polym([(1,48),(8,40),(20,33),(34,32),(43,40),(42,53),(30,55),(18,52),(4,53)]); c.put(m,'steel',st(np.hypot(X-14,Y-36)/30,[(.2,7),(.4,6),(.62,4),(.85,2),(1,1)])); c.path([(4,53),(18,52),(30,55),(41,53)],'steel',0)
    for x,y in((7,52),(13,51),(19,52),(25,53)): c.poly([(x-1.8,y),(x+1.8,y),(x,y+5)],'ivory',10); c.poly([(x-.4,y+6+g),(x+3,y+6.4+g*.8),(x+1.4,y+2+g)],'ivory',7)
    c.put(c.ellm(26,42,6.6,5.6),'steel',0); ball(c,26,42,5.2,4.4,'fire2',[(.3,15),(.55,13),(.8,10),(1,7)]); c.put(c.ellm(23.6,42,1.1,3),'steel',0); m=c.poly([(17,40),(20,34),(33,34),(37,39),(28,38)],'gold',7); c.path([(17,39),(20,34),(33,34)],'gold',9)
    if i==2: melt=c.limb([(8,60),(5,72),(5,82),(4,93)],[4,3.4,3,4])[0]&(Y>58); c.shade(melt,'fire2',15.4-np.abs(X-5.5)*1.3)
    elif i: melt=c.limb([(9,66),(8,74)],[1.6,.8])[0]; c.put(melt,'fire2',13)
    c.crest(65,14,4,'crimson')
    for x in (49,62,75,88):
        c.crest(x,45,3)
    c.path([(45,73),(54,75),(84,75),(90,72)],'teal',6)
    solid = c.p != 0
    # Riveted cheek, lapped jaw, narrow nostril and a polished eye socket.
    c.path([(4,48),(11,43),(16,44),(19,49),(28,52),(34,48)],'steel',2)
    c.path([(9,45),(14,45),(18,50),(23,52)],'steel',7)
    c.line(7,48,11,46,'steel',0)
    c.line(9,48,12,47,'steel',5)
    c.path([(28,46),(32,44),(34,41),(38,42)],'gold',6)
    c.line(22,40,24,39,'ivory',11)
    for x,y in ((16,40),(11,50),(23,49),(32,50),(37,44),(37,47)):
        c.dot(x,y,'steel',0)
        c.dot(x-1,y-1,'steel',6)
    # Reflected tongues of flame lift over the lip and the gate bars.
    for x,y in ((42,39),(51,38),(58,39),(68,36),(79,39),(88,38),(95,40)):
        c.path([(x-3,y),(x,y+1),(x+3,y-1),(x+5,y-1)],'fire2',10)
        c.line(x+3,y,x+5,y,'fire2',15)
    c.line(42,43,50,44,'fire2',8)
    c.line(69,43,80,42,'fire2',9)
    for x in (65,70,75):
        c.line(x,60,x,66,'crimson',3)
        c.line(x+1,60,x+1,63,'fire2',8)
    for x,y in ((60,60),(64,56),(70,54),(76,55),(80,59),(80,66),(62,68)):
        c.dot(x,y,'gold',2)
        c.dot(x-1,y-1,'ivory',10)
    # Short runs of vents between the iron straps and two toothed clamps.
    for x,y in ((44,55),(49,57),(89,54)):
        for v in (0,3,6):
            c.line(x,y+v,x+2,y+v,'steel',2)
            c.line(x,y+v+1,x+1,y+v+1,'steel',6 if x<70 else 4)
    for x in (45,82):
        for u in range(x,x+6,3):
            c.line(u,15,u+1,19,'steel',0)
            c.line(u+1,15,u+2,18,'gold',6)
    c.p[~solid] = 0
    c.outline(lit=5,dark=.8,skip=('fire2','ivory')); return c.p
def founder(i):
    """The bell founder: a giant with a bell for a head, up to its waist in the melt. 0 holds the hammer, 1 lifts it, 2 has struck. Only the arm and the face change."""
    st=lambda f,s:steps(f,s,4); c=Canvas(126,104); X,Y=c.X+.5,c.Y+.5
    SKIN=[(.14,7),(.32,5),(.55,3),(.8,2),(1,1)]
    def arm(p,r,far=0): limb(c,p,r,'violet',[(.35,3),(1,1)] if far else [(.14,8),(.32,6),(.55,4),(.8,2),(1,1)],1)
    # far arm, the fist on the hip
    arm([(104,50),(119,65),(107,79)],[8,6.6,5.6],1)
    # trunk: soot dark skin, with a leather apron and brass
    m=c.polym([(56,44),(72,36),(98,36),(110,44),(112,58),(105,78),(102,96),(104,104),(60,104),(63,92),(57,74),(50,60)]); u=np.hypot((X-62)/62,(Y-44)/66); c.put(m,'violet',st(u,[(.16,7),(.34,5),(.56,3),(.8,2),(1.2,1)]))
    a=c.polym([(68,56),(75,62),(90,62),(98,55),(101,72),(102,104),(61,104),(63,78)])&m; q=np.clip((X-62)/46,0,1); c.shade(a,'crimson',7.4-q*4.4+.9*np.sin(X*.42+Y*.05)-np.clip((Y-92)/20,0,1)*1.6)
    for p in([(68,56),(75,62),(90,62),(98,55)],): c.path(p,'gold',8); c.path([(x,y+1) for x,y in p],'gold',3)
    for p,k in(([(68,56),(70,40)],8),([(98,55),(96,38)],5)): c.path(p,'crimson',k); c.path([(x+1,y) for x,y in p],'crimson',k-3)
    for x,y in((66,72),(65,81),(99,74),(99,83)): c.dot(x,y,'gold',9 if x<80 else 6)
    b=a&(Y>80)&(Y<87); c.put(b,'gold',st((Y-80)/7,[(.25,9),(.55,6),(.8,4),(1,2)])-np.clip(q*4-1.6,0,3)); c.put(c.ellm(80,83.5,6.4,6),'steel',0); ball(c,80,83.5,5.2,4.8,'gold',BRASS); c.put(c.ellm(80,83.5,2,1.9),'fire2',14)
    for x0,x1,y in((66,72,95),(87,94,92)): c.path([(x0,y),(x1,y+3),(x1+2,y+9)],'crimson',2,a)
    for p in([(84,64),(82,72),(86,79)],[(74,68),(78,74)]): c.path(p,'crimson',2,a)
    # beard of fire below the bell
    m=c.polym([(62,40),(92,40),(94,48),(88,58),(84,54),(80,66),(75,56),(70,63),(68,54),(62,56)]); c.shade(m,'fire2',15-(Y-38)*.28+np.sin(X*.8)*.7)
    # the bell on its shoulders: a head of cast bronze with a crack for a face
    m,f=c.span([(54,38),(58,33),(61,18),(65,9),(72,4),(80,3),(88,5),(94,11),(98,20),(100,33),(104,38)],[(54,44),(66,47),(80,48),(92,47),(104,44)]); u=np.clip((X-54)/50,0,1); w=np.hypot((u-.24)*1.0,(Y-10)/62); c.put(m,'gold',st(w,[(.10,9),(.24,8),(.42,6),(.60,4),(.76,3),(1.2,2)]))
    for y,t in((14,1.),(35,1.),(40,1.4)): h=m&(np.abs(Y-y-np.sin(u*np.pi)*3)<t); c.put(h,'gold',9.6-u*6); c.put(np.roll(h,1,0)&~h&m,'gold',1)
    o=c.ellm(80,2,6,4.6)&~c.ellm(80,2.6,2.6,2.2); c.put(o,'gold',np.where(X<80,8,4)); c.path([(94,14),(90,21),(95,27),(91,34)],'gold',1,m); c.path([(93,14),(89,21),(94,27)],'fire2',12,m)
    k=(0,1,2)[i]; e=c.polym([(56,26-k),(64,22-k),(70,25),(68,29),(59,30)])&m; c.put(e,'steel',0); c.put(c.ellm(63.4,26.4-k*.4,2.6+k*.3,1.8+k*.3)&e,'fire2',(13,15,15)[i]); e=c.polym([(74,25),(82,21-k),(88,25),(84,30),(76,29)])&m; c.put(e,'steel',0); c.put(c.ellm(80.4,26-k*.4,2.8+k*.3,1.8+k*.3)&e,'fire2',(13,15,15)[i])
    c.path([(56,24-k),(65,20-k),(71,24),(82,19-k),(89,23)],'gold',9,m); z=c.polym([(60,34),(66,32.4),(74,33),(82,32),(84,35+k),(76,36+k*2),(66,36+k*2),(60,35+k)])&m; c.put(z,'fire2',(10,13,15)[i])
    for x in(64,69,74,79): c.put(z&(np.abs(X-x)<.7),'steel',0)
    # hammer arm
    P,H,D,L=[([(54,56),(36,74),(22,62)],(22,62),(-.10,-1),30),([(54,52),(38,34),(36,18)],(34,18),(-1,-.10),17),([(54,58),(38,76),(26,88)],(26,88),(-1,.10),13)][i]
    dx,dy=np.array(D)/np.hypot(*D); n=(-dy,dx); q=(H[0]+dx*L,H[1]+dy*L); R=lambda a,s:(q[0]+dx*a+n[0]*s,q[1]+dy*a+n[1]*s)
    limb(c,[(H[0]-dx*13,H[1]-dy*13),q],[2.2,2.2],'gold',[(.35,6),(.65,4),(1,1)],1); m=c.polym([R(-8,-13),R(8,-13),R(8,13),R(-8,13)]); c.put(m,'steel',st(np.clip(((X-q[0])+(Y-q[1])*.6+17)/34,0,1),IRON))
    for s in(-8,8): 
        b=c.polym([R(-8,s-1.6),R(8,s-1.6),R(8,s+1.6),R(-8,s+1.6)]); c.put(b,'gold',st(np.clip(((X-q[0])+(Y-q[1])*.6+17)/34,0,1),BRASS))
    for s in(-12,12): c.line(*R(-7,s),*R(7,s),'fire2',14); c.line(*R(-7,s*.93),*R(7,s*.93),'fire2',11)
    c.put(c.ellm(*q,3.6,3.6),'steel',0); c.put(c.ellm(*q,2.4,2.4),'fire2',13)
    arm(P,[10,8,6.4]); a,b=np.array(P[1]),np.array(P[2]); t=a+(b-a)*.62; m=c.ellm(*t,7.6,7.6)&c.limb([tuple(a+(b-a)*.45),tuple(a+(b-a)*.8)],[7.6,7.2])[0]; c.put(m,'gold',st(np.hypot(X-t[0]+4,Y-t[1]+4)/13,BRASS))
    ball(c,*H,6.4,6,'violet',[(.2,8),(.42,6),(.7,4),(1,2)]); 
    for s in(-3,0,3): c.line(H[0]-5,H[1]+s,H[0]-1,H[1]+s+1,'violet',1)
    # the shoulder: a plate of iron with rivets, in front of all
    c.put(c.ellm(62,54,15,14),'steel',0); m=c.ellm(62,54,14,13); c.put(m,'steel',st(np.hypot(X-55,Y-45)/25,IRON)); h=m&(np.abs(np.hypot(X-62,(Y-54)*1.07)-11.6)<1.5); c.put(h,'gold',st(np.hypot(X-52,Y-44)/29,BRASS))
    for a in np.arange(0,6.28,.785): c.dot(62+np.cos(a)*11.6,54+np.sin(a)*10.8,'steel',0)
    c.put(c.ellm(60,54,4.6,4.4),'steel',1); c.put(c.ellm(60,54,3.2,3),'fire2',13)
    c.crest(76,12,5,'crimson')
    for x in (68,90):
        c.crest(x,42,3)
    c.crest(80,83,5)
    solid = c.p != 0
    # Temper lines run across the forged faces as the hammer turns.
    for sign in (-1,1):
        c.line(*R(-6,sign*6),*R(6,sign*6),'steel',1)
        c.line(*R(6,sign*5),*R(6,sign),'steel',6)
        for u in (-4,0,4):
            x,y = R(u,sign*8)
            c.dot(x,y,'gold',2)
            c.dot(x-1,y-1,'gold',9)
    c.path([R(3,-2),R(4,0),R(2,3)],'gold',6)
    c.dot(*R(1,-1),'ivory',11)
    # Fingers curl around the haft, leaving a lit edge above each joint.
    for v in (-3,0,3):
        c.line(H[0]-4,H[1]+v-1,H[0]-2,H[1]+v,'violet',8)
        c.line(H[0],H[1]+v+1,H[0]+2,H[1]+v,'violet',3)
    c.path([(107,53),(113,61),(116,64)],'violet',4)
    c.path([(108,57),(110,65),(114,66)],'violet',3)
    # Fluting on the bell, lighter along the hot seam and oxidised at
    # the rim. Do not mask the eyes as the hammer goes up.
    bronze = (c.p >= FIRST['gold']) & (c.p < FIRST['gold'] + 10)
    for x in (63,67,86,91,95):
        v = (x-77)//6
        c.path([(x-v,8),(x,12),(x+v,15)],'gold',3,bronze)
        c.line(x-v-1,8,x-1,12,'gold',9,bronze)
    for x in range(60,99,4):
        y = 43 - abs(x-79)//9
        c.line(x,y,x+1,y,'gold',2)
        c.dot(x,y-1,'gold',8)
    c.path([(70,26),(72,28),(70,31),(74,30)],'gold',3)
    c.line(72,28,73,30,'gold',9)
    c.path([(85,9),(89,14),(86,17),(90,21)],'gold',2)
    c.line(88,15,86,17,'fire2',11)
    for x in (68,73,78,83):
        c.line(x,49,x+1,55,'fire2',8)
        c.line(x+2,49,x+2,53,'fire2',13)
    # Chased steel shoulder and scalloped leather apron. Each seam is
    # interrupted by a single pale stitch on its light-facing side.
    for x,y in ((55,46),(50,52),(53,60),(61,64),(70,60),(72,53),(68,46)):
        c.dot(x,y,'steel',1)
        c.dot(x-1,y-1,'steel',7)
    c.path([(52,53),(54,49),(58,47),(64,47)],'steel',6)
    c.path([(54,57),(58,60),(65,60),(69,55)],'steel',2)
    c.line(57,53,60,51,'ivory',11)
    c.path([(67,65),(69,75),(77,79),(94,76),(97,64)],'crimson',2)
    c.path([(68,65),(70,74),(77,78),(93,75),(96,64)],'crimson',8)
    for x in (65,69,73,87,91,95,99):
        c.line(x,83,x+1,84,'gold',1)
        c.dot(x,82,'gold',9)
    for x in (68,78,88,98):
        c.path([(x-5,88),(x-3,93),(x,94),(x+4,90)],'crimson',3)
        c.line(x-4,88,x-2,92,'crimson',8)
        c.dot(x,91,'gold',6)
    c.p[~solid] = 0
    c.outline(lit=5,dark=.8,skip=('fire2',)); k=(X>58)&(X<106)&(Y>100+1.3*np.sin(X*.5)); c.put(k,'fire2',np.where(Y<101.6,14,11)); return c.p
LADLE=(ladle,48); FOUNDER=(founder,54)      # as GALLEON in storm.py
