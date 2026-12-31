"""The enemies of the crystal caves: amber, brass, bone and moss, the colors that the caves do not have. They face left.

SPRITES lists them as storm.py does. ECHO is the player's own ship in the mirror, in other colors; the last boss is what it grows into.
"""
from pixels import *
from foes import turn
from storm import limb, shift1
from crystals import prism, cluster
import ship
BRASS=[(.22,9),(.45,7),(.72,5),(1,3)]; BONE=[(.2,11),(.45,9),(.7,7),(1,4)]; ROCK=[(.16,8),(.34,6),(.56,4),(.8,2),(1,1)]
def facet(c,p,ram,v,edge=2,dark=1):
    """One face of a cut stone: a light edge above, a dark one below."""
    m=c.polym(p); c.shade(m,ram,v+(c.X-np.mean([q[0] for q in p]))*-.05); n=len(p)
    for a,b in zip(p,p[1:]+p[:1]):
        if b[0]>a[0]+.5 or (abs(b[0]-a[0])<=.5 and b[1]<a[1]): c.line(*a,*b,ram,min(v+edge,SIZES[ram]-1),m)
    return m
def eye(c,x,y,r=1.6,ram='fire2',v=15): c.put(c.ellm(x,y,r+1,r+.9),'steel',0); c.put(c.ellm(x,y,r,r*.9),ram,v)
def moth(i):
    """A moth with wings of amber glass, set in black lead: up, level and down."""
    c=Canvas(42,34); b=(1,0,-1)[i]; y=17+b
    F=[[(16,14),(13,3),(20,0),(25,5),(22,13)],[(16,14),(18,5),(27,2),(29,7),(23,14)],[(16,15),(24,11),(31,12),(29,17),(21,18)]][i]
    N=[[(16,15),(22,3),(33,0),(38,6),(33,13),(24,17)],[(16,15),(27,8),(40,8),(41,15),(33,18),(23,18)],[(16,16),(27,16),(36,23),(35,31),(27,30),(20,20)]][i]; B=[[(18,17),(27,16),(36,19),(35,26),(27,25),(20,20)],[(17,18),(26,19),(35,23),(32,29),(25,27),(19,21)],[(16,18),(21,22),(25,30),(20,33),(15,28),(15,20)]][i]
    for p,k in((F,1),(B,0),(N,0)):
        p=[(x,q+b) for x,q in p]; m=c.polym(p); d=np.hypot(c.X-p[0][0],c.Y-p[0][1]); c.shade(m,'fire2',(6 if k else 8)+d*(.16 if k else .26)); e=[(p[0][0]+(x-p[0][0])*.55,p[0][1]+(q-p[0][1])*.55) for x,q in p[1:]]
        for q in p[2:-1]: c.line(*p[0],*q,'crimson',0,m)
        c.path(e,'crimson',0,m); q=np.mean(p[2:4],0)*.8+np.array(p[0])*.2; c.put(c.ellm(*q,2.4,2)&m,'crimson',1); c.put(c.ellm(*q,1.4,1.1)&m,'green',7); c.path(p[:3],'gold',3 if k else 6)
    limb(c,[(8,y-2),(14,y),(24,y+4)],[3,3.6,1.2],'gold',BRASS)
    for x in(13,16,19,22): c.line(x,y-3,x-1,y+5,'gold',2,c.p>0) if x>13 else 0
    ball(c,14,y-1,4,3.6,'ivory',[(.3,11),(.6,8),(1,5)]); ball(c,7,y-2,3.4,3.2,'gold',BRASS); eye(c,5.4,y-2.4,1.5); c.path([(6,y-5),(3,y-10),(0,y-11)],'gold',8); c.path([(8,y-5),(7,y-11),(4,y-13)],'gold',5)
    for x in(11,15,18): c.line(x,y+3,x-2,y+7,'gold',4)
    c.outline(lit=4.6,dark=.8,skip=('fire2','green')); return c.p
def prismal(i):
    """A prism that turns between two caps of brass. Each face has a color of its own."""
    c=Canvas(24,38); cx=12; a=i*np.pi/6; q=[(np.sin(a+k*np.pi/2)*10.5,np.cos(a+k*np.pi/2)) for k in range(4)]; R=(('crimson',8),('green',5),('violet',8),('gold',5))
    for k in range(4):
        (x0,z0),(x1,z1)=q[k],q[(k+1)%4]
        if x0*z1-x1*z0>=0: x0,x1,z0,z1=x1,x0,z1,z0; 
        if (z0+z1)<=0.01: continue
        x0,x1=min(x0,x1),max(x0,x1); ram,v=R[k]; l=(1.4 if x0+x1<0 else -1.6); t=c.poly([(cx,4),(cx+x1,18),(cx+x0,18)],ram,v); c.shade(t,ram,v+l+1-(c.Y-10)*.1); t=c.poly([(cx+x0,18),(cx+x1,18),(cx,34)],ram,v); c.shade(t,ram,v+l-2.4+(c.Y-18)*.16); c.line(cx+x0,18,cx+x1-1,18,'ivory',11); c.line(cx,4,cx+x0,18,'ivory',10 if x0<0 else 8); c.line(cx+x0,18,cx,33,ram,1)
        c.path([(cx+x0*.5+x1*.2,12),(cx+x0*.3+x1*.4,16)],'ivory',11)
    for y,s in((3,-1),(34,1)): m=c.polym([(cx-4,y-1.5),(cx+4,y-1.5),(cx+3,y+2),(cx-3,y+2)]); c.put(m,'gold',steps(np.clip((c.X-cx+4)/8,0,1),BRASS)); c.dot(cx,y+s*3,'gold',8); c.dot(cx-1,y+s*3,'gold',9)
    c.outline(lit=6,dark=1,skip=('ivory',)); return c.p
def geode(i):
    """A stone that rolls through the air: shut, open by a gap, and wide open with green crystals and an eye inside."""
    g=(0,3,7)[i]; c=Canvas(34,34+0); cx,cy=17,17; X,Y=c.X+.5,c.Y+.5
    if g:
        m=c.ellm(cx+1,cy,11,11); c.put(m,'steel',0); m=c.ellm(cx,cy,10,8); K=c.ellm(cx,cy,11.4,12); c.shade(m,'green',5.4-np.hypot(X-cx,Y-cy)*.4)
        for x in range(-9,12,4): prism(c,cx+x,cy-7,np.pi+x*.05,5+g*.35,1.8,'green',2,7,x,edge=None,cut=K); prism(c,cx+x+1,cy+8,-x*.05,5+g*.35,1.8,'green',2,7,x,edge=None,cut=K)
        if i==2: eye(c,cx-1,cy,3,'fire2',15); c.put(c.ellm(cx-2,cy,.9,2.2),'steel',0)
        else: c.line(cx-5,cy,cx+4,cy,'fire2',13)
    for s in(-1,1):
        o=s*g*.75; r=np.hypot(X-cx,Y-cy-o)*(1+.05*np.sin(np.arctan2(Y-cy-o,X-cx)*7)); zig=1.6*np.where(np.floor(X/3)%2==0,1,-1); m=(r<12.6)&((Y-cy-o)*s>(zig*s if not g else 1+zig*.8)-(.5 if not g else 0)); q=np.hypot(X-cx+6,Y-cy-o+7)/21; c.put(m,'stone',steps(q,ROCK)); f=m&(np.sin(np.floor((X+Y)/5)*3.1+np.floor((X-Y)/6)*2.3)>.55); c.put(f,'stone',steps(q,[(.3,7),(.6,3),(1,1)])); e=m&~np.roll(m,s,0)&(r<11); c.put(e if g else e&(s>0),'gold',7 if s<0 else 5)
        for a in((3.6,4.4,5.3) if s<0 else (.7,1.7,2.6)): p=(cx+np.cos(a)*11.4,cy+o+np.sin(a)*11.4); c.poly([(p[0]-2,p[1]),(p[0]+2,p[1]),(p[0]+np.cos(a)*4.6,p[1]+np.sin(a)*4.6)],'stone',7 if np.cos(a)<.3 and s<0 else 4)
    c.outline(lit=4.6,dark=.8,skip=('green','fire2')); return c.p
def needle(i):
    """A swift as sharp as a needle: wings up, and down."""
    c=Canvas(36,22); y=11; w=[[(15,10),(22,1),(31,0),(25,6),(21,11)],[(15,11),(22,17),(30,21),(25,14),(21,10)]][i]; f=[[(14,9),(18,2),(25,3),(20,9)],[(14,9),(20,5),(27,6),(21,10)]][i]
    c.poly(f,'crimson',5); c.path(f[:3],'crimson',8); m,u=c.span([(6,9.6),(12,7.6),(22,8.4),(35,9)],[(6,11.4),(12,13.4),(22,12.6),(28,11)]); c.put(m,'crimson',steps(u,[(.2,11),(.45,9),(.7,7),(1,4)])); b=m&(u>.6)&(c.X<24); c.put(b,'ivory',9); c.poly([(24,9),(35,5),(29,10),(35,14),(24,12)],'crimson',6); c.line(25,9,34,5,'crimson',10)
    m=c.polym(w); c.shade(m,'crimson',9.6-np.hypot(c.X-15,c.Y-11)*.22); c.path(w[:3],'ivory',10); c.line(17,11,(27,26)[i],(4,17)[i],'crimson',3,m)
    c.poly([(0,10.4),(7,9.4),(7,11.8)],'gold',8); c.line(1,11,6,11,'gold',4); eye(c,9.6,10,1.,'steel',7); c.outline(lit=5,dark=1,skip=('ivory','gold')); return c.p
def olm(i):
    """A blind salamander that rises from the water: it listens, it aims, it spits."""
    c=Canvas(46,46); X,Y=c.X+.5,c.Y+.5; hx,hy=[(15,17),(16,12),(12,15)][i]; o=i==2; P=[(33,45),(35,34),(29,25),(hx+7,hy+2)]
    m,u=c.limb(P,[8,7.6,6.6,5.8]); c.put(m,'ivory',steps((u+1)/2,[(.2,11),(.42,9),(.66,7),(.85,5),(1,3)])); b=m&(u>.25)&(X<36); c.put(b,'pink',steps((u-.25)/.75,[(.4,6),(.75,5),(1,4)]))
    for k,(x,y) in enumerate(((37,42),(38,37),(37,31),(32,25),(27,21))): c.path([(x-1,y-2),(x+2,y),(x+1,y+2)],'ivory',5,m)
    m=c.polym([(37,24),(43,28),(45,36),(42,44),(39,44),(41,36)])|c.polym([(28,17),(34,17),(38,24),(35,26)]); c.shade(m,'crimson',7-(Y-18)*.12); c.path([(28,17),(34,17),(43,28),(45,36)],'crimson',10)
    for k,(dx,dy) in enumerate(((13,-8),(16,-2),(14,5))):                                                     # gills like feathers
        a=(hx+6,hy-1+k*1.6); e=(a[0]+dx,a[1]+dy); limb(c,[a,((a[0]+e[0])/2,(a[1]+e[1])/2-2),e],[2,1.6,.6],'crimson',[(.4,9),(1,5)],1)
        for t in(.35,.6,.85): q=(a[0]+dx*t,a[1]+dy*t-1.6); c.line(*q,q[0]+2,q[1]-4,'crimson',10); c.line(q[0],q[1]+2,q[0]+3,q[1]+5,'crimson',7)
    if o: m=c.poly([(hx-9,hy+1),(hx+4,hy),(hx+3,hy+9),(hx-7,hy+9)],'crimson',2); c.put(c.ellm(hx-6,hy+4.6,3.6,3.2),'green',5); c.put(c.ellm(hx-6.6,hy+4,1.8,1.6),'green',7)
    j=6 if o else 0; m,f=c.span([(hx-9,hy+3+j),(hx,hy+3+j*.7),(hx+7,hy+2)],[(hx-8,hy+5+j),(hx,hy+7+j*.7),(hx+7,hy+6)]); c.put(m,'pink',steps(f,[(.4,6),(1,4)])); 
    m,f=c.span([(hx-11,hy-.5),(hx-8,hy-4),(hx-1,hy-6),(hx+6,hy-5),(hx+10,hy-2)],[(hx-11,hy+1),(hx-8,hy+2.4),(hx,hy+3),(hx+6,hy+4),(hx+10,hy+4)]); c.put(m,'ivory',steps(f,[(.2,11),(.45,10),(.7,8),(1,6)])); c.path([(hx-10,hy+2),(hx,hy+3),(hx+4,hy+2)],'crimson',3); c.dot(hx-9,hy-1,'crimson',3); c.put(c.ellm(hx-2,hy-2.4,1.5,1.2),'pink',4); c.dot(hx-3,hy-3,'pink',7)
    for x,y in((hx+2,hy-4),(hx+5,hy-2),(31,28),(35,38)): c.dot(x,y,'pink',5)
    c.outline(lit=6,dark=1.6,skip=('green',)); 
    for x in range(22,45): 
        if np.sin(x*.9)+np.sin(x*.4)>-.6: c.dot(x,45,'glass',5); c.dot(x+1,44,'glass',4) if x%4==0 else 0
    return c.p
MIRROR=dict(ivory='steel',teal='crimson',crimson='blue',gold='violet',glass='fire2',steel='ivory',fire2='green')
def echo(i):
    """The player's ship as the mirror shows it: turned around, and in the colors of the other side. Banked as in a climb, level, as in a dive."""
    p=ship.ship((-24,24,42)[i])[:,::-1]; o=np.zeros_like(p)
    for a,b in MIRROR.items(): m=(p>=FIRST[a])&(p<FIRST[a]+SIZES[a]); o[m]=(FIRST[b]+np.rint((p[m]-FIRST[a])*(SIZES[b]-1)/(SIZES[a]-1))).astype(np.uint8)
    return o
SPRITES=[('MOTH',[lambda i=i:moth(i) for i in range(3)],(12,17)),('PRISM',[lambda i=i:prismal(i) for i in range(3)],None),('GEODE',[lambda i=i:geode(i) for i in range(3)],None),('NEEDLE',[lambda i=i:needle(i) for i in range(2)],(14,11)),
 ('OLM',[lambda i=i:olm(i) for i in range(3)],(33,45)),('ECHO',[lambda i=i:echo(i) for i in range(3)],(22,15))]
def spider(i):
    """The spider of the caves, whose back has grown a garden of crystals. 0 waits, 1 lifts its forelegs and opens its fangs, 2 strikes. Only the front and the glow in its back change."""
    st=lambda f,s:steps(f,s,4); c=Canvas(124,96); X,Y=c.X+.5,c.Y+.5; IRON=[(.14,9),(.32,7),(.54,5),(.8,3),(1,1)]
    def leg(p,r,far=0):
        limb(c,p,r,'gold',[(.4,3),(1,1)] if far else [(.16,8),(.34,6),(.58,4),(.82,2),(1,1)],1)
        for q,w in list(zip(p,r))[1:-1]: ball(c,*q,w+1.5,w+1.5,'crimson',[(.4,5),(1,2)] if far else [(.25,10),(.5,8),(.75,5),(1,3)])
    c.line(66,0,66,22,'ivory',9); c.line(67,0,67,22,'ivory',5)
    for p in([(58,52),(56,26),(40,14),(30,24)],[(70,54),(92,30),(112,44),(116,78)],[(66,56),(84,40),(98,62),(100,90)]): leg(p,[3.4,3,2.6,.8],1)
    # crystals on the back, then the body that they grow from
    for a,l,w,x,y in((-.95,17,3,66,30),(1.15,22,3.2,101,36),(-.5,24,3.8,73,27),(.85,27,4,96,31),(.04,25,4.6,83,26),(.44,29,4.6,90,28),(-.22,20,3.4,77,27)): prism(c,x,y,a,l,w,'green',1.6,7.2,x)
    m=c.ellm(83,44,26,22); c.put(m,'stone',st(np.hypot(X-72,Y-30)/42,[(.13,9),(.28,7),(.46,5),(.64,3),(.82,2),(1.2,1)])); f=np.sin(np.floor((X+Y*.7+2*np.sin(Y*.3))/8)*3.1+np.floor((X*.5-Y+2*np.sin(X*.3))/7)*2.3); c.put(m&(f>.6),'stone',st(np.hypot(X-72,Y-30)/42,[(.2,8),(.4,6),(.7,2),(1.2,1)]))
    for p in([(60,34),(68,40),(66,50),(74,60)],[(100,30),(98,40),(106,48)],[(82,62),(90,54),(100,58)]): c.path([(x+1,y) for x,y in p],'stone',0,m); c.path(p,'green',6,m)
    # a gap in the stone, in which its heart glows
    q=c.polym([(74,44),(80,36),(88,35),(95,41),(94,50),(86,54),(77,52)]); c.put(grow(q),'gold',st(np.hypot(X-74,Y-36)/26,BRASS)); c.put(q,'steel',0); c.shade(c.ellm(84.6,44.6,8.4,7.4)&q,'fire2',(11,13,16)[i]-np.hypot(X-84.6,Y-44.6)*.8)
    for x in(79,85,91): prism(c,x,54,(x-85)*-.03,8,1.8,'green',2,7,x,edge=None,cut=q)
    # chest and head
    for p in([(56,58),(76,64),(82,78),(78,95)],[(62,56),(94,58),(110,70),(108,94)]): leg(p,[4,3.6,3,.9])
    ball(c,52,54,14,12,'gold',IRON); ball(c,52,54,14,12,'stone',[(.16,8),(.34,6),(.56,4),(.8,2),(1,1)]); 
    for a in np.linspace(2.6,5.2,5): c.poly([(52+np.cos(a)*11,54+np.sin(a)*9.6-1.6),(52+np.cos(a)*11,54+np.sin(a)*9.6+1.6),(52+np.cos(a)*17,54+np.sin(a)*15)],'gold',8 if a<4.4 else 5)
    P=[[(46,60),(24,66),(12,78),(8,95)],[(44,56),(26,40),(14,24),(4,14)],[(46,60),(26,58),(12,66),(1,80)]][i]; Q=[[(48,64),(34,72),(26,84),(28,95)],[(48,64),(34,72),(24,82),(18,92)],[(48,64),(32,70),(20,78),(12,92)]][i]
    leg(Q,[3.8,3.4,2.8,.9])
    ball(c,34,54,11,9.6,'stone',[(.16,9),(.34,7),(.56,5),(.8,3),(1,1)]); o=(0,3,5)[i]
    for z,(x,y) in enumerate(((27,60),(36,62))): limb(c,[(x,y),(x-3-o*(.8 if z==0 else -.6),y+6),(x-1-o*.4*(1 if z==0 else -1),y+13)],[3.2,2.6,.6],'ivory',BONE,1)
    if i: c.put(c.ellm(31,65,3+o*.3,2.6),'green',6); c.put(c.ellm(31,65,1.6,1.4),'green',7)
    for x,y,r in((26,50,2.6),(33,48.6,3.2),(40,50.6,2.2),(28.6,55.4,1.6),(36,55.6,1.6),(23.8,55.4,1.2)): c.put(c.ellm(x,y,r+1,r+1),'steel',0); ball(c,x,y,r,r,'fire2',[(.4,(13,14,15)[i]),(.7,(10,12,14)[i]),(1,(7,9,11)[i])])
    c.path([(23,46),(31,43),(40,45),(44,49)],'gold',8)
    leg(P,[4.2,3.8,3,.9]); c.outline(lit=5,dark=.8,skip=('fire2','green','ivory')); return c.p
def grow(m): p=np.pad(m,1); return m|p[2:,1:-1]|p[:-2,1:-1]|p[1:-1,2:]|p[1:-1,:-2]
def reflection(i):
    """The reflection grown large: the player's kingfisher cut out of crystal, in the colors of the mirror. 0 with its bill shut, 1 open, 2 with all its light in it. Only the head and the heart change."""
    st=lambda f,s:steps(f,s,4); c=Canvas(134,108); X,Y=c.X+.5,c.Y+.5
    # far wing, tail
    for k,(a,l) in enumerate(((1.10,40),(.84,42),(.58,42),(.32,38))): prism(c,70+k*-1.5,46,a-.42,l,4.2,'violet',1,6.4,k)
    for a,l,w,x,y in((2.15,34,4,88,76),(1.95,38,4.4,92,76)): prism(c,x,y,a,l,w,'blue',1.4,6.4,a)
    # body: cut faces, bright above and dark below
    B=[(40,44),(56,40),(74,44),(92,56),(104,68),(94,78),(76,84),(58,82),(44,72),(38,58)]; c.put(grow(grow(c.polym(B))),'steel',0)
    facet(c,[(40,44),(56,40),(58,54),(44,57)],'steel',6.4); facet(c,[(56,40),(74,44),(76,58),(58,54)],'steel',5.4); facet(c,[(74,44),(92,56),(92,64),(76,58)],'steel',4.4); facet(c,[(92,56),(104,68),(92,64)],'steel',5.6)
    facet(c,[(38,58),(44,57),(58,54),(56,70),(44,72)],'crimson',8.4); facet(c,[(58,54),(76,58),(78,72),(56,70)],'crimson',6.6); facet(c,[(76,58),(92,64),(104,68),(94,78),(78,72)],'crimson',5); facet(c,[(44,72),(56,70),(58,82)],'crimson',4.4); facet(c,[(56,70),(78,72),(76,84),(58,82)],'crimson',3.6); facet(c,[(78,72),(94,78),(76,84)],'crimson',2.6)
    for p in([(58,54),(56,70),(58,82)],[(76,58),(78,72),(76,84)],[(38,58),(44,57),(58,54),(76,58),(92,64),(104,68)]): c.path(p,'ivory',11)
    # near wing: long feathers of crystal, from the last to the first
    for k,(a,l,w) in enumerate(((1.50,36,4.2),(1.30,44,4.6),(1.10,50,5),(.90,53,5.2),(.70,53,5.2),(.50,50,5),(.28,44,4.6))): prism(c,82-k*2.6,56-k*.6,a,l,w,('pink','violet')[k%2],1.4,(7.2,11.4)[k%2],k*.7)
    m=c.polym([(58,50),(66,44),(80,46),(92,54),(94,61),(82,63),(66,60)]); c.put(grow(m),'steel',0); facet(c,[(58,50),(66,44),(72,53),(66,60)],'steel',7); facet(c,[(66,44),(80,46),(84,55),(72,53)],'steel',5.6); facet(c,[(80,46),(92,54),(94,61),(84,55)],'steel',4.4); facet(c,[(66,60),(72,53),(84,55),(82,63)],'steel',3.4); facet(c,[(84,55),(94,61),(82,63)],'steel',2.4)
    # heart
    g=(0,1,2)[i]; q=c.polym([(62,64),(68,59),(75,63),(75,71),(68,76),(62,71)]); c.put(grow(q),'steel',0); c.shade(q,'fire2',(10.6,13,16)[i]-np.hypot(X-68,Y-67)*.7); c.path([(62,64),(68,67),(75,63)],'fire2',15,q); c.path([(68,67),(68,76)],'fire2',(7,9,12)[i],q)
    # the engine of the ship, with green fire
    m,f=c.span([(100,60),(108,58),(114,57)],[(100,76),(108,78),(114,80)]); c.put(grow(m),'steel',0); c.put(m,'violet',steps(f,[(.2,10),(.45,8),(.7,5),(1,2)])); c.put(m&(np.abs(X-107)<1),'violet',1); m=c.ellm(114,68.5,3,9.6); c.put(m,'steel',0); c.shade(m&(X<116.4),'green',7.4-np.abs(Y-68.5)*.45)
    # crest, swept back
    for k,(a,l,w) in enumerate(((1.62,30,3),(1.42,40,3.8),(1.20,42,4.2),(.98,38,4.2),(.74,28,3.6))): prism(c,58-k*3.4,37-k*1.6,a,l,w,'crimson',2,11,k*.5)
    # bill, a dagger
    o=(0,4,9)[i]; hy=42
    if i: m=c.poly([(42,hy-2),(12,hy+2-o*.3),(14,hy+5+o),(42,hy+8)],'fire2',12); c.shade(m,'fire2',(12.6 if i==1 else 16)-np.abs(Y-hy-4)*.5-(42-X)*.04)
    p=[(44,hy+3),(43,hy+11),(24,hy+9+o*.8),(4,hy+5.6+o*1.25),(22,hy+4.6+o*.8)]; c.put(grow(c.polym(p)),'steel',0); facet(c,p,'blue',3); c.path([(44,hy+3),(22,hy+4.6+o*.8),(4,hy+5.6+o*1.25)],'blue',7)
    U=[(42,hy-10),(22,hy-3-o*.3),(0,hy+4-o*.5),(20,hy+1-o*.3),(43,hy-3)]; V=[(43,hy-3),(20,hy+1-o*.3),(0,hy+4-o*.5),(20,hy+4.4-o*.25),(44,hy+4)]; c.put(grow(c.polym(U)|c.polym(V)),'steel',0); facet(c,U,'blue',6.6); facet(c,V,'blue',4.2)
    # head: a flat skull of cut faces, with a brow that frowns
    m=c.polym([(36,38),(42,30),(54,27),(66,33),(70,42),(62,52),(48,54),(38,49)]); c.put(grow(m),'steel',0); facet(c,[(42,30),(54,27),(58,35),(46,36)],'steel',7); facet(c,[(54,27),(66,33),(68,40),(58,35)],'steel',5); facet(c,[(66,33),(70,42),(62,52),(60,42)],'steel',3.4); facet(c,[(36,38),(42,30),(46,36),(42,44),(37,45)],'steel',6)
    facet(c,[(37,45),(42,44),(52,47),(48,54),(38,49)],'crimson',8.6); facet(c,[(42,44),(58,41),(60,42),(62,52),(48,54),(52,47)],'crimson',5.4)
    q=c.polym([(41,41),(57,34),(59,41),(51,48),(43,46.6)]); c.put(q,'steel',0); q=c.polym([(43,41),(55,36),(57,41),(50.6,46.6),(44,45.4)]); c.shade(q,'fire2',(11,13.6,16)[i]-np.hypot(X-48,Y-42)*.4); c.put((np.abs(X-49-(Y-42)*.3)<1)&q,'steel',0)
    p=[(38,39),(58,30),(64,32),(58,36),(40,42)]; c.put(grow(c.polym(p)),'steel',0); facet(c,p,'violet',8); c.path(p[:3],'violet',11)
    c.outline(lit=6,dark=1,skip=('fire2','ivory')); return c.p
SPIDER=(spider,50); REFLECTION=(reflection,58)      # as GALLEON in storm.py
