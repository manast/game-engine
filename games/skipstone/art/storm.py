"""The enemies of the storm fleet: brass, barnacled oak and bone, that read well on a dark blue night. They face left.

SPRITES lists them as make_art.py does: name, pictures, origin. None is the middle, and for the
ground the last row is where the feet stand.
"""
from pixels import *
from foes import turn
BRASS=[(.22,9),(.45,7),(.72,5),(1,3)]; IRON=[(.2,7),(.42,5),(.7,3),(1,1)]; BONE=[(.25,11),(.5,9),(.75,7),(1,4)]
def limb(c,pts,rs,ram,st,edge=False):
    if edge: m,_=c.limb(pts,[r+1 for r in rs]); c.put(m,ram,0)
    m,u=c.limb(pts,rs); return c.put(m,ram,steps((u+1)/2,st))
def barnacles(c,pts):
    for x,y in pts: c.dot(x,y,'ivory',9); c.dot(x+1,y,'ivory',6); c.dot(x,y+1,'ivory',4)
def petrel(i):
    """A brass bird that glides on the storm: wings up, level and down."""
    c=Canvas(40,26); b=(1,0,-1)[i]; y=13+b
    W=[[(14,12),(19,1),(26,0),(30,2),(26,4),(28,7),(23,8),(24,12)],[(13,12),(24,9),(34,11),(39,14),(33,14),(33,17),(27,15),(26,18),(21,16)],[(14,13),(17,20),(23,25),(28,25),(26,22),(29,21),(25,18),(26,15)]][i]
    F=[[(13,12),(12,3),(16,0),(19,2),(18,5),(20,11)],[(12,12),(19,5),(27,3),(31,4),(26,6),(25,8),(20,12)],[(13,13),(21,8),(29,7),(32,9),(27,10),(22,14)]][i]
    def wing(p,far):
        p=[(x,q+b) for x,q in p]; m=c.polym(p); g=np.pad(m,1); g=g[2:,1:-1]|g[:-2,1:-1]|g[1:-1,2:]; c.put(g&(c.p>0),'gold',1); d=np.hypot(c.X-p[0][0],c.Y-p[0][1]); c.shade(m,'gold',(3.4 if far else 8.2)-d/24*(1 if far else 3)); n=len(p); tips=m&(d>(17 if i==1 else 10)); c.shade(tips,'ivory',5.4 if far else 9.4)
        for q in p[3:n-1]: c.line(p[0][0]+2,p[0][1]+1,*q,'gold',1 if far else 3,m&~tips)
        c.path(p[:3],'gold',5 if far else 9)
    wing(F,1)
    c.poly([(27,y-1),(38,y-5),(34,y),(38,y+4),(27,y+2)],'gold',4); c.line(28,y-1,36,y-4,'gold',7)            # forked tail
    m,f=c.span([(5,y-2),(10,y-4),(18,y-3.4),(29,y-1)],[(5,y+2),(10,y+3),(18,y+4),(29,y+2)]); c.put(m,'gold',steps(f,[(.2,8),(.45,7),(.7,4),(1,2)])); be=m&(f>.55)&(c.X<24); c.put(be,'ivory',steps(f,[(.75,8),(1,5)]))
    for x in(15,19,23): c.line(x,y-3,x+1,y+1,'gold',2,m&~be)
    ball(c,8,y-1.6,4.2,3.8,'gold',BRASS); c.poly([(5,y-3),(1,y-2),(0,y+2),(2,y+1),(5,y+.6)],'ivory',9); c.line(1,y,4,y,'ivory',4); c.put(c.ellm(8,y-2,1.6,1.5),'steel',0); c.dot(7,y-3,'glass',5); c.dot(8,y-2,'glass',3); c.poly([(9,y-5),(13,y-8),(12,y-4)],'gold',7)
    wing(W,0); c.outline(lit=4.5,dark=1,skip=('glass',)); return c.p
def ray(i):
    """A manta that jumps out of the sea: nose up, level, nose down."""
    a=(.45,0,-.45)[i]; c=Canvas(48,36); T=turn(a,23,18); L=lambda x,y:T([(x,y)])[0]
    X=(c.X+.5-23)*np.cos(a)+(c.Y+.5-18)*np.sin(a); Y=(c.Y+.5-18)*np.cos(a)-(c.X+.5-23)*np.sin(a)
    limb(c,T([(10,1),(17,0),(23,-3)]),[1.6,1,.6],'violet',[(.5,7),(1,4)]); c.poly(T([(16,-1),(19,-5),(20,-1)]),'ivory',9)
    up=(2,0,-2)[i]
    far=T([(-9,-2),(-1,-7),(7,-12-up*.5),(9,-10-up*.5),(8,-5),(12,0)]); m=c.polym(far); c.shade(m,'violet',5-(Y+12)*.1); c.path(far[:4],'violet',8)
    near=T([(-12,0),(-7,4),(1,9+up*.5),(8,13+up),(9,11+up),(8,6),(13,1),(4,-3),(-6,-3.4)]); m=c.polym(near); c.shade(m,'violet',9.6-np.hypot(X+6,Y+3)*.42)
    b=m&(Y>1.6+(X+12)*.62-(X+12)**2*.004); c.shade(b,'ivory',10-(X+10)*.2)
    c.path(near[:4],'ivory',11); 
    for k in range(3): c.line(*L(-5+k*2.6,2.4+k*1.2),*L(-4+k*2.6,4.8+k*1.2),'violet',2,m)                      # gills
    for x,y,r in((-1,-1,1.6),(4,.6,1.3),(8,1,1),(3,4,1.1)): q=L(x,y); c.put(c.ellm(*q,r+.7,r+.7)&m,'violet',2); c.put(c.ellm(*q,r,r)&m,'glass',4)
    for p,v in(([(-10,-2),(-15,-3.4),(-18,-1)],6),([(-11,1),(-15,1),(-18,3.4)],9)): limb(c,T(p),[1.9,1.4,.8],'violet',[(.5,v),(1,v-3)])
    q=L(-9,-1); c.put(c.ellm(*q,1.7,1.5),'steel',0); c.dot(int(q[0]-.6),int(q[1]-.6),'fire2',15); c.dot(int(q[0]+.6),int(q[1]-.6),'fire2',11)
    c.outline(lit=5,dark=1.5,skip=('ivory','glass')); return c.p
def buoy(i):
    """A bell buoy: upright, and leaning to the left and to the right."""
    a=(0,-.22,.22)[i]; c=Canvas(34,40); T=turn(a,17,34); X=(c.X+.5-17)*np.cos(a)+(c.Y+.5-34)*np.sin(a); Y=(c.Y+.5-34)*np.cos(a)-(c.X+.5-17)*np.sin(a)
    R=lambda x0,y0,x1,y1:c.polym(T([(x0,y0),(x1,y0),(x1,y1),(x0,y1)])); L=lambda *q:c.line(*T([q[:2]])[0],*T([q[2:4]])[0],*q[4:])
    for x in(-5,5): L(x*1.3,-11,x*.5,-25,'gold',3)                                                            # far struts
    # the bell between the struts, with its clapper
    s=(0,1.6,-1.6)[i]; m=c.polym(T([(-1.6+s*.3,-22),(1.6+s*.3,-22),(3.4+s*.7,-15),(5+s,-13),(-5+s,-13),(-3.4+s*.7,-15)])); c.put(m,'gold',steps(np.clip((X-s*.6+5)/10,0,1),[(.2,7),(.42,9),(.65,6),(1,3)])); L(-5+s,-13,4.4+s,-13,'gold',2); q=T([(s*1.8,-11.6)])[0]; c.put(c.ellm(*q,1.3,1.3),'ivory',8)
    # float: oak staves between brass hoops
    m=c.polym(T([(-9,-11),(9,-11),(12,-6),(12,0),(9,5),(-9,5),(-12,0),(-12,-6)])); u=np.clip((X+12)/24,0,1); c.put(m,'gold',steps(u,[(.15,3),(.4,4),(.65,3),(.85,2),(1,1)]))
    for x in(-7,-3,1,5,9): L(x,-10,x*1.05,5,'gold',1,m)
    for y0,y1 in((-7,-4.6),(1,3)): h=R(-13,y0,13,y1)&m; c.put(h,'crimson',steps(u,[(.15,7),(.35,9),(.6,7),(.82,5),(1,3)]))
    h=R(-10,-12.4,10,-10.4); c.put(h,'gold',steps(np.clip((X+10)/20,0,1),[(.4,9),(.7,7),(1,4)]))
    for x in(-6.4,0,6.4): L(x,-12,x*.42,-26,'gold',8 if x<1 else 6)
    # lamp
    h=R(-4,-27,4,-25); c.put(h,'gold',6); q=T([(0,-29.4)])[0]; ball(c,*q,3,3,'fire2',[(.35,15),(.6,13),(1,10)]); c.poly(T([(-3.6,-31.6),(0,-34.4),(3.6,-31.6)]),'gold',7); 
    for x in(-3.4,3.4): L(x,-27,x,-31,'gold',4)
    for x,y in((-9,-2),(-5,-1),(7,-9),(3,-2)): q=T([(x,y)])[0]; barnacles(c,[(int(q[0]),int(q[1]))])
    c.p[c.Y>=36]=0; c.outline(lit=4.5,dark=1,skip=('fire2','ivory')); return c.p
def squall(i):
    """A drowned lantern with a ghost inside. It turns, and its rags follow."""
    c=Canvas(24,28); a=i*np.pi/6
    for k,(x,l) in enumerate(((-5,7),(0,10),(5,6))):                                                          # rags of light
        s=np.sin(a*4+k*2)*1.8; m,u=c.limb([(12+x,18),(12+x+s,18+l*.5),(12+x-s,18+l)],[2.6,1.7,.5]); c.shade(m,'glass',3.8-(c.Y-18)/l*2.6)
    m=c.ellm(12,13.5,7.4,7); c.put(m,'glass',1); g=c.ellm(11.6,13,5.8,5.6); c.shade(g,'glass',4.8-np.hypot(c.X-10,c.Y-11)*.36)
    e=(-1.6,0,1.6)[i]                                                                                         # the face looks around
    for x in(-2.6,2): c.put(c.ellm(11.4+x+e,12.4,1.4,1.8),'blue',0)
    c.put(c.ellm(11.2+e,16.6,1.6,1.3),'blue',0)
    for k in range(4):                                                                                        # bars, near ones only
        b=a+k*np.pi/2; x=np.sin(b); 
        if np.cos(b)>.1: c.path([(12+x*5,6),(12+x*7.6,12),(12+x*6,20)],'gold',8 if x<0 else 5)
    for y,w,v in((5,6,7),(20,6.6,6)): h=(np.abs(c.X+.5-12)<w)&(c.Y>=y)&(c.Y<y+2); c.put(h,'gold',steps(np.clip((c.X-12+w)/(2*w),0,1),[(.4,9),(.7,v-1),(1,3)]))
    c.poly([(7,5),(10,2),(14,2),(17,5)],'gold',6); c.line(8,4,11,2,'gold',9); o=c.ellm(12,1.6,2.4,2)&~c.ellm(12,1.8,1.2,1.1); c.put(o,'gold',7)
    c.outline(lit=5,dark=1.2,skip=('glass','blue')); return c.p
def harpooner(i):
    """A hermit crab that lives in a ship's cannon. 0 and 1 walk, 2 aims up, 3 fires."""
    c=Canvas(42,34); fire=i==3; a=(.3,.3,.88,.88)[i]; b=(0,1,0,1)[i]; ox,oy=25,18+b
    st=((0,2,-1),(2,-1,1),(1,0,0),(-1,1,2))[i]
    def leg(x,k,far):
        s=st[k]; l=1.6 if (i<2 and (k+i)%2) else 0; p=[(x,24+b),(x+(4 if x>22 else -4)+s*.5,22+b-l),(x+(6 if x>22 else -5)+s,33-l)]; limb(c,p,[2.2,1.8,.6],'crimson',[(.5,5),(1,3)] if far else [(.3,10),(.6,8),(1,5)],1); 
        if not far: c.dot(p[1][0]-1,p[1][1]-1,'crimson',11)
    leg(18,1,1); leg(31,0,1)
    # the cannon: an iron barrel with brass rings, the breech behind
    co,si=np.cos(a),np.sin(a); X=c.X+.5-ox; Y=c.Y+.5-oy; A=-X*co-Y*si+(2 if fire else 0); V=X*si-Y*co; w=np.interp(A,[-12,-9,-6,12],[2.6,5.4,6,4.4]); f=np.clip((w-V)/(2*w),0,1)      # A along the barrel, V across it, up is +
    m=(A>-12)&(A<14)&(np.abs(V)<w); c.put(m,'steel',steps(f,[(.12,4),(.2,6),(.34,7),(.46,5),(.66,3),(.84,2),(1,1)],1.2))
    for p,q in((-6,1),(3,.8)): h=(np.abs(A-p)<q)&(np.abs(V)<w+1); c.put(h,'gold',steps(f,[(.32,9),(.55,7),(.78,4),(1,2)]))
    h=(A>=11.4)&(A<14.6)&(np.abs(V)<5.6); c.put(h,'gold',steps(np.clip((5.6-V)/11.2,0,1),[(.3,9),(.52,7),(.75,4),(1,2)])); k=((A-14.4)/1.5)**2+(V/4.2)**2<1; c.put(k,'fire2',13 if fire else 0); c.put((A<=-12)&(A>-15)&(np.abs(V)<1.6),'gold',6)
    if fire: t=(A>=14)&(A<19)&(np.abs(V)<4-np.abs(A-15.4)*1.1); c.put(t,'fire2',15); t=(A>=14)&(A<21)&(np.abs(V)<.9); c.put(t,'fire2',13)
    else:                                                                                                     # the harpoon waits in the muzzle
        c.put((A>=14)&(A<20)&(np.abs(V)<.8),'gold',4); c.put((A>=18)&(A<22.6)&(np.abs(V)<(22.6-A)*.75),'ivory',np.where(V>0,11,8))
    for x,y in((-1,-1),(7,-2)): barnacles(c,[(int(ox-x*co+y*si),int(oy-x*si-y*co))])
    # the crab looks out below: head, eyes, claw
    ball(c,15,24+b,6.6,4.8,'crimson',[(.2,10),(.4,8),(.65,6),(1,3)]); c.line(10,26+b,17,27+b,'crimson',2)
    for x,y in((10,18.6+b),(14.6,17.6+b)): c.line(x+1,y+2,x+2,y+5,'crimson',7); c.put(c.ellm(x,y,2.3,2.3),'steel',0); c.put(c.ellm(x,y,1.6,1.6),'ivory',11); c.dot(x-1,y,'steel',0)
    leg(33,2,0); leg(26,1,0); leg(20,0,0)
    q=(0,-1,-3,1)[i]; limb(c,[(11,27+b),(7,28+b+q*.3)],[2,1.8],'crimson',[(.5,8),(1,5)],1); m=c.poly([(8,25+b+q),(3,23+b+q),(0,26+b+q),(4,27+b+q),(1,30+b+q),(6,31+b+q),(9,29+b+q)],'crimson',8); c.line(2,24+b+q,6,24+b+q,'crimson',11); c.line(3,30+b+q,7,30+b+q,'crimson',4)
    c.outline(lit=4,dark=1,skip=('ivory','fire2')); return c.p
def anchor(i):
    """An anchor that walks on its flukes and whirls its chain. It takes one step in four pictures."""
    c=Canvas(44,44); t=(-.12,0,.12,0)[i]; T=turn(t,22,40); up=(0,1,0,1)[i]; T0=T; T=lambda p:T0([(x,y-up) for x,y in p])
    top=T([(0,-29)])[0]
    # chain: links along a bow around the ring, and the weight at its end
    a=i*np.pi/2+.5; n=6
    def chain(front):
        for k in range(1,n+1):
            b=a-k*.16; r=2.2+k*2.3; x,y=top[0]+np.cos(b)*r,top[1]+np.sin(b)*r*.5; near=np.sin(b)>0
            if near!=front: continue
            if k<n: c.put(c.ellm(x,y,1.6,1.2),'steel',7 if front else 4); c.dot(int(x),int(y),'steel',1)
            else: ball(c,x,y,3,3,'gold',BRASS if front else [(.5,5),(1,2)]); c.dot(int(x-3),int(y),'ivory',9); c.dot(int(x+2),int(y),'ivory',7); c.dot(int(x),int(y-3),'ivory',9)
    chain(0)
    # arms and flukes, one foot ahead of the other
    s=(2,0,-2,0)[i]
    for k,sg in((1,1),(0,-1)):
        g=sg*(13+s*sg*.5); P=T([(0,-3),(sg*7,-3.6),(g*.96,-9)]); limb(c,P,[3.2,2.8,1.8],'steel',IRON if sg<0 else [(.25,5),(.5,4),(1,1)])
        q=T([(g*.62,-8.6),(g*1.02,-16),(g*1.24,-6)]); m=c.poly(q,'steel',6 if sg<0 else 4); c.line(*q[1],*q[0],'steel',7 if sg<0 else 5,m); c.line(*q[1],*q[2],'steel',2,m)
    for sg in(-1,1):                                                                                          # feet of bone below the crown
        x=sg*4+(s if sg<0 else -s)*1.2; l=up*(1 if (sg<0)==(i==1) else 0)*2; P=[T([(sg*2.4,-3)])[0],(22+x*1.2,38.5-l)]; limb(c,P,[2,1.6],'ivory',BONE); m=(np.abs(c.X+.5-(22+x*1.2-1))<3.4)&(c.Y>=39-l)&(c.Y<41-l); c.put(m,'ivory',np.where(c.Y<40-l,10,6))
    # shank and stock
    limb(c,T([(0,-3),(0,-25)]),[3,2.2],'steel',IRON); 
    P=T([(-9,-22),(9,-22)]); m=c.polym(T([(-9.6,-24),(9.6,-24),(9.6,-20),(-9.6,-20)])); c.put(m,'gold',np.where(c.Y<P[0][1]+(c.X-P[0][0])*t-.4,4,2)); c.line(*T([(-9.6,-24)])[0],*T([(8.6,-24)])[0],'gold',5)
    for x in(-7,6): c.poly(T([(x-1,-25),(x+1.6,-25),(x+1.6,-19),(x-1,-19)]),'gold',7 if x<0 else 5)
    # the eye in the crown
    q=T([(-.6,-6.4)])[0]; c.put(c.ellm(*q,4.6,4),'steel',0); ball(c,*q,3.6,3.1,'fire2',[(.3,15),(.55,13),(.8,10),(1,7)]); c.dot(int(q[0]-1.4),int(q[1]),'steel',0); c.dot(int(q[0]-1.4),int(q[1]-1),'steel',0)
    q=T([(0,-28)])[0]; o=c.ellm(*q,3.8,3.8)&~c.ellm(*q,2,2); c.put(o,'steel',np.where(c.X<q[0],6,3))
    for x,y in((-1,-15),(8,-6),(-9,-9)): q=T([(x,y)])[0]; barnacles(c,[(int(q[0]),int(q[1]))])
    chain(1); c.p[41:]=0; c.outline(lit=4.5,dark=1,skip=('ivory','fire2','gold')); return c.p[:41]
EEL=[(.12,9),(.3,7),(.52,5),(.76,3),(1,1)]
def eel_head(i):
    """The thunder eel. 0 to 2 with the mouth shut, 3 to 5 open; each to the left, up and down to the left."""
    o=i>2; a=(0,.55,-.55)[i%3]; c=Canvas(52,46); cx,cy=27,23; T=turn(a,cx,cy); L=lambda x,y:T([(x,y)])[0]
    X=(c.X+.5-cx)*np.cos(a)+(c.Y+.5-cy)*np.sin(a); Y=(c.Y+.5-cy)*np.cos(a)-(c.X+.5-cx)*np.sin(a); J=5 if o else 0
    sh=lambda lo,hi:np.clip((Y-lo)/(hi-lo),0,1)
    # crest: spines of brass with a skin of light between them
    m=c.polym(T([(-4,-10),(3,-18),(6,-12),(13,-17),(13,-10),(19,-11),(16,-5)])); c.shade(m,'glass',4.4-(Y+17)*.22)
    for x0,y0,x1,y1 in((-3,-9,3,-18),(5,-9,13,-17),(12,-7,19,-11)): c.line(*L(x0,y0),*L(x1,y1),'gold',8 if x0<8 else 6); c.line(*L(x0+1,y0),*L(x1+1,y1),'gold',4,m)
    if o:                                                                                     # the open throat, full of light
        m=c.poly(T([(-19,-1),(4,-2),(8,4),(4,10),(-15,10)]),'crimson',1); g=np.hypot(X-1,(Y-3)*1.3); c.shade(m&(g<11),'glass',5.4-g*.42)
        m=c.polym(T([(-15,8),(-8,8),(0,6),(7,1),(12,4),(9,11),(0,14),(-10,13.4),(-17,11)])); c.put(m,'teal',steps(sh(5,14),[(.3,7),(.6,5),(1,3)])); c.path(T([(-16,8.6),(-8,8),(0,6)]),'ivory',8)
        for x,y in((-14,8),(-9.6,8),(-5,7)): c.poly(T([(x-1.2,y+.6),(x+.2,y-4.4),(x+1.6,y+.6)]),'ivory',10)
    # skull
    top=np.interp(X,[-20,-14,-6,2,10,17],[-3,-6,-8.6,-10.6,-10,-7.6]); bot=np.interp(X,[-20,-14,-4,4,10,17],[1.4,1.6,1.4,3 if o else 7,8.6,7.6]) if o else np.interp(X,[-20,-14,-4,4,10,17],[4,6,8,9.4,9,7.6])
    m=(X>-20)&(X<17)&(Y>top)&(Y<bot); f=np.clip((Y-top)/np.maximum(bot-top,.1),0,1); c.put(m,'teal',steps(f,EEL))
    if not o:
        j=m&(Y>1.6-(X+20)*.0+np.clip(X+2,0,9)*.3); c.put(j,'teal',steps(f,[(.62,7),(.8,5),(1,2)])); s=m&(np.abs(Y-1.6-np.clip(X+2,0,9)*.3)<.7)&(X<7); c.put(s,'teal',0)
        for x in(-17,-13,-9,-5): c.poly(T([(x-1.2,1),(x+.2,5),(x+1.6,1)]),'ivory',10)
        for x in(-15,-11,-7): c.poly(T([(x-1,3.6),(x+.2,-.4),(x+1.4,3.6)]),'ivory',8)
    else:
        for x in(-17,-12.6,-8,-3.6): c.poly(T([(x-1.4,.6),(x,6),(x+1.8,.6)]),'ivory',11)
    # brass plate over the brow, nostril, gills
    b=c.polym(T([(-9,-7),(1,-10.6),(9,-10),(5,-6.4),(-3,-4.6)])); c.shade(b,'gold',8.6-(Y+10)*.6); c.path(T([(-9,-5.6),(-3,-4),(6,-6)]),'gold',2)
    q=L(-16,-2.4); c.put(c.ellm(*q,1.3,1),'teal',0)
    for x in(8,11,14): s=(np.abs(X-x-np.abs(Y-1)*.25)<.7)&(np.abs(Y-1)<5-(x-8)*.3)&m; c.put(s,'glass',5 if o else 3); c.put(shift1(s)&m&~s,'teal',1)
    # eye
    q=L(-3,-2.4); c.put(c.ellm(*q,4.2,3.7),'steel',0); ball(c,*q,3.3,2.9,'fire2',[(.3,15),(.55,13),(.8,10),(1,7)]); e=L(-4.2,-2.4); c.put(c.ellm(*e,.8,2),'steel',0)
    c.outline(lit=5,dark=1,skip=('glass','ivory','fire2')); return c.p
def shift1(m): return np.roll(m,1,1)
def eel_body(i):
    """A round segment that joins at any angle: scales, a brass spine on the back, and a pale belly below."""
    d=(21,18,16)[i]; r=d/2-.1; c=Canvas(d,d+10); h=d/2; v=h+5; m=c.ellm(h,v,r,r); y=(c.Y+.5-v)/r; x=(c.X+.5-h)/r; n=np.hypot(x+.4,y+.55)/1.68
    p=[(h-3.4,7),(h+1.6,0),(h+3.4,7)]; w=c.poly(p,'gold',6); c.line(h-3,6,h+1,1,'gold',9,w); c.line(h+2,2,h+3,6,'gold',3,w)
    c.put(m,'teal',steps(n,[(.16,9),(.34,7),(.55,5),(.76,3),(1,1)])); q=c.X+.5-h; t=c.Y+.5-v+r             # t: rows from the top
    for k in range(5): z=(q+(k%2)*2.5+50)%5-2.5; e=m&(np.abs(t-3.4-k*3.4+np.abs(z)*.8)<.6)&(y<.36); c.put(e,'teal',steps(n,[(.34,5),(.55,3),(.76,2),(1,0)],0))
    b=m&(y>.46-x*x*.2); c.shade(b,'ivory',7.6-(x+.6)*2.6-(y-.46)*3); c.put(b&(np.abs((q+50)%4-2)<.5),'ivory',2); c.put(m&~b&np.roll(b,-1,0),'teal',1)
    c.outline(lit=5,dark=1,skip=('gold',)); return c.p
def eel_tail():
    """The end of the eel, to the right: a brass fork that sparks."""
    c=Canvas(26,20); m,u=c.limb([(6,10),(14,10),(20,10)],[5.4,3.6,1.6]); c.put(m,'teal',steps((u+1)/2,EEL))
    for x in(8,12,16): c.line(x,5,x+1,15,'teal',1,m)
    for s in(-1,1): p=[(13,10+s*1.5),(19,10+s*8.6),(25,10+s*9),(21,10+s*4),(20,10)]; w=c.polym(p); c.shade(w,'glass',4.6-(c.X-13)*.2-(s>0)); c.line(*p[0],*p[1],'gold',8 if s<0 else 5); c.line(*p[1],*p[2],'gold',7 if s<0 else 4); c.line(17,10+s*2,23,10+s*7,'gold',5,w)
    c.outline(lit=5,dark=1,skip=('glass',)); return c.p
SPRITES=[('PETREL',[lambda i=i:petrel(i) for i in range(3)],None),('RAY',[lambda i=i:ray(i) for i in range(3)],None),('BUOY',[lambda i=i:buoy(i) for i in range(3)],(17,34)),('SQUALL',[lambda i=i:squall(i) for i in range(3)],None),
 ('HARPOONER',[lambda i=i:harpooner(i) for i in range(4)],(21,33)),('ANCHOR',[lambda i=i:anchor(i) for i in range(4)],(22,40)),
 ('EEL_HEAD',[lambda i=i:eel_head(i) for i in range(6)],(27,23)),('EEL_BODY',[lambda i=i:eel_body(i) for i in range(3)],None),('EEL_TAIL',[eel_tail],(10,10))]
