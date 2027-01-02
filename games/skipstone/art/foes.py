"""The enemies. They face left, to the player."""
from pixels import *
def turn(a,cx,cy):
    c,s=np.cos(a),np.sin(a); return lambda pts:[(cx+x*c-y*s,cy+x*s+y*c) for x,y in pts]
def beetle(i):
    """Rhinoceros beetle: hard crimson shell above, a glowing belly below."""
    c=Canvas(44,34)
    # wings behind the opened shell: up, level, down
    w=[[(22,12),(27,3),(33,1),(37,2),(37,6),(31,16)],[(23,11),(33,4),(39,3),(41,6),(39,10),(30,17)],[(24,12),(35,9),(40,11),(41,15),(38,18),(29,18)]][i]
    a=np.array(w); m=c.polym(w); c.shade(m,'glass',2.2+np.hypot(c.X-w[0][0],c.Y-w[0][1])/18*1.8); c.line(*w[0],*a[2],'glass',5,m); c.line(*w[0],*a[3],'glass',4,m); c.line(*w[0],*a[4],'glass',1,m); c.path(w[1:4],'glass',5)
    # legs of the far side, then the belly
    m,f=c.span([(12,17),(34,17)],[(12,20),(18,24),(26,24.6),(34,19)]); c.put(m,'fire2',steps(f,[(.3,9),(.55,12),(.75,10),(1,6)]))
    for x in(17,22,27,32): c.line(x,17,x-1,26,'crimson',2,m)
    # shell
    m=c.ellm(23.5,17.6,13,11.8)&(c.Y<18); x,y=(c.X+.5-23.5)/13,(c.Y+.5-17.6)/11.8; c.put(m,'crimson',steps(np.hypot(x+.35,y+.72)/1.35,[(.13,11),(.28,9),(.5,7),(.72,5),(1.4,3)]))
    s=c.linem(19,5,21,17)&m; c.put(s,'crimson',1); c.put(np.roll(s,1,1)&m,'crimson',9)                            # where it splits
    for q in((27,8),(31,12),(26,13)): c.put(c.ellm(*q,1.7,1.4)&m,'crimson',2)
    r=m&(c.Y>=16); c.put(r,'gold',steps(x,[(-.5,8),(0,7),(.5,5),(2,3)])); c.put(m&(c.Y==17),'gold',2)
    # collar and head
    m=c.poly([(10,10),(14,7),(16,9),(15,20),(10,20)],'steel',3); c.line(12,9,11,18,'steel',6,m); c.line(14,8,14,19,'steel',1,m); c.line(15,9,15,19,'gold',6,m)
    ball(c,8.5,16.5,4.6,4.4,'steel',[(.25,7),(.45,5),(.7,3),(1,1)])
    m,u=c.limb([(7,13),(4,10),(2.4,6),(3.4,2)],[2.2,1.7,1.2,.5]); c.put(m,'gold',steps((u+1)/2,[(.35,9),(.6,7),(1,4)])); m,u=c.limb([(4,10),(.6,8.4)],[1.1,.5]); c.put(m,'gold',7)
    c.put(c.ellm(7.5,16,1.7,1.7),'fire2',10); c.dot(7,15,'fire2',15); c.path([(6,20),(3,21),(2,19)],'gold',6)
    # legs: a thick thigh, a gold joint and a claw
    for x,k in((14,0),(22,1),(29,0)):
        c.path([(x,21),(x-3,24)],'steel',5); c.path([(x+1,21),(x-2,24)],'steel',3); c.path([(x+1,22),(x-1,24)],'steel',1); c.path([(x-3,25),(x-1,28),(x-3,30-k)],'steel',3); c.path([(x-2,25),(x,28)],'steel',1); c.dot(x-3,24,'gold',8); c.dot(x-2,24,'gold',5)
    c.crest(26,12,3)
    c.outline(lit=4,dark=1,skip=('glass','gold')); return c.p
def jelly(i):
    """Glass bell with a burning heart. The bell pulses and the arms follow it."""
    c=Canvas(30,42); rx,h,sw=((12.4,13,0),(10.6,15,1.2),(11.6,14,-1.2))[i]; b=17
    for k,(x,l,hue) in enumerate(((-8.5,17,'violet'),(-4.5,22,'pink'),(4.8,21,'pink'),(8.6,16,'violet'),(-1.8,19,'violet'),(1.8,24,'pink'))):
        s=sw*(1 if k%2 else -1); x=x*rx/12; m,u=c.limb([(15+x,b),(15+x*1.05+s,b+l*.35),(15+x*.8-s*1.2,b+l*.7),(15+x*.9+s*1.6,b+l)],[1.7,1.5,1.2,.6]); n=(c.Y-b)/l
        c.put(m,hue,(7-3.4*n if hue=='pink' else 8-4*n)-(u>.1)*2)
    m=c.ellm(15,b,rx,h)&(c.Y<b+1); x,y=(c.X+.5-15)/rx,(c.Y+.5-b)/h; c.put(m,'violet',steps(np.hypot(x+.42,y+.62)/1.4,[(.12,11),(.26,9),(.44,7),(.66,5),(.86,3),(2,2)]))
    c.put(m&(x>.55)&(y>-.62)&(x*x+y*y<.86)&(x*x+y*y>.62),'violet',7)                                   # light through the far side
    q=c.ellm(15,b-4,4.8,4.4); c.put(q&m,'violet',2); ball(c,15,b-4,3.7,3.4,'fire2',[(.3,15),(.5,12),(.75,9),(1,6)])
    for a in(-.55,.0,.55): c.path([(15+a*4,b-h+1),(15+a*rx*1.2,b-h*.55),(15+a*rx*1.55,b)],'violet',9 if a<0 else 4 if a else 7,m&~q)
    for k in range(-2,3): c.put(c.ellm(15+k*rx*.42,b+.6,rx*.21,1.7),'gold',(9,8,7,6,4)[k+2])
    c.path([(7,12),(10,9),(14,7),(19,9),(22,12)],'gold',7)
    c.dot(14,7,'ivory',11)
    c.line(15-rx+1,b-1,15+rx-1,b-1,'gold',3,m); c.outline(lit=4.5,dark=1.5,skip=('fire2','pink')); return c.p
def dragonfly(i):
    """Needle gunship on four blades, wings up or down."""
    c=Canvas(48,32); up=i==0
    def blade(p,far):
        m=c.polym(p); c.shade(m,'glass',(1.4 if far else 2.2)+np.hypot(c.X-p[0][0],c.Y-p[0][1])/20*1.8); c.line(*p[0],*p[1],'glass',3 if far else 5); c.line(*p[0],*p[2],'glass',1 if far else 4,m); x,y=p[1]; c.put(m&(np.hypot(c.X-x,c.Y-y)<4),'crimson',5 if far else 8)
    T=(lambda p:p) if up else (lambda p:[(x+(17-y)*.35,17+(17-y)*.68) for x,y in p])
    blade(T([(17,15),(25,1),(29,2),(20,15)]),1); blade(T([(21,15),(34,4),(38,6),(25,15)]),1)
    # tail: segments that get thinner
    for k in range(7):
        x=24+k*3.1; r=2.7-k*.22; y=16.2+k*.35; m=c.poly([(x,y-r),(x+3.1,y-r+.3),(x+3.1,y+r),(x,y+r)],'green',4); f=(c.Y+.5-y+r)/(2*r); c.put(m,'green',steps(f,[(.3,6),(.6,4),(1,2)])); c.put(m&(c.X==int(x)),'green',1)
    c.poly([(45,17),(48,19.6),(44,20)],'gold',7); c.poly([(43,16),(48,13.5),(46,17.6)],'gold',6)
    # chest, head and the large eye
    ball(c,18,16,7.2,5.8,'teal',[(.22,9),(.42,7),(.68,5),(.88,3),(1,2)]); c.line(17,11,15,20,'teal',2,c.ellm(18,16,6.8,5.4)); c.line(21,11,20,21,'teal',2,c.ellm(18,16,6.8,5.4))
    m=c.poly([(8,19),(22,19),(24,21),(21,23),(9,23)],'steel',3); c.line(9,19,22,19,'steel',6); c.line(9,22,21,22,'steel',1); c.poly([(3,20),(9,20),(9,22),(3,22)],'gold',6); c.line(3,20,8,20,'gold',8); c.line(3,21,3,21,'fire2',12)
    ball(c,8.6,14,5.4,5.2,'crimson',[(.2,11),(.38,9),(.62,7),(.84,5),(1,3)]); 
    for x,y in((7,14),(9,16),(10,13),(6,17),(11,16)): c.dot(x,y,'crimson',3)
    c.line(13,10,13,18,'gold',7); c.line(5,9,2,5,'steel',5); 
    N=T([(14,14),(22,0),(27,1),(19,15)]); M=T([(20,15),(38,2),(42,5),(25,16)]); blade(N,0); blade(M,0); c.put(c.ellm(18.5,15 if up else 17,2.6,1.8),'gold',7)
    c.outline(lit=4,dark=1,skip=('glass','gold')); return c.p
def leaper(i):
    """Flying fish in blue plate: leaping, level, diving."""
    a=(.55,0,-.55)[i]; c=Canvas(48,44); T=turn(a,24,22); L=lambda x,y:T([(x,y)])[0]
    X=(c.X+.5-24)*np.cos(a)+(c.Y+.5-22)*np.sin(a); Y=(c.Y+.5-22)*np.cos(a)-(c.X+.5-24)*np.sin(a)
    c.poly(T([(-3,-5),(3,-14),(11,-15),(8,-9),(10,-4)]),'gold',5); 
    for x in(0,3,6): c.line(*L(x,-5),*L(x+4,-13),'gold',8 if x<3 else 7); c.line(*L(x+2,-5),*L(x+6,-12),'gold',2)
    m=c.poly(T([(13,-1),(21,-9),(23,-8),(19,0),(22,8),(20,8.6),(13,2)]),'gold',6); c.line(*L(14,0),*L(21,-8),'gold',9,m); c.line(*L(14,1),*L(20,7),'gold',3,m)
    top=np.interp(X,[-20,-12,-3,6,15],[-1,-5.4,-6.4,-4.4,-1.6]); bot=np.interp(X,[-20,-12,-3,6,15],[2,5,6,4,2]); m=(X>=-20)&(X<=15)&(Y>=top)&(Y<=bot); f=(Y-top)/(bot-top)
    c.put(m,'blue',steps(f,[(.13,4),(.3,6),(.45,4),(.6,2),(.75,1)]+[(1,0)])); be=m&(f>.62); c.put(be,'ivory',steps(f,[(.78,9),(.9,7),(1,4)]))
    for k in range(4): x0=-5+k*4.6; s=m&~be&(np.abs(np.hypot(X-x0+3,Y*1.0)-5)<.55)&(X>x0); c.put(s,'blue',1)
    # gill, jaw with teeth, eye
    s=m&(np.abs(X+7+Y*Y*.05)<.9); c.put(s,'gold',steps(f,[(.4,8),(.7,6),(1,3)])); j=T([(-21,.4),(-11,1.6),(-12,3.8),(-19,3)]); c.poly(j,'crimson',2)
    for x in(-19,-16.6,-14.2): q=L(x,1); c.dot(np.floor(q[0]),np.floor(q[1]),'ivory',11); q=L(x+1,3); c.dot(np.floor(q[0]),np.floor(q[1]),'ivory',10)
    e=L(-12,-2); c.put(c.ellm(*e,2.4,2.2),'steel',0); c.put(c.ellm(*e,1.6,1.5),'fire2',12); c.dot(np.floor(e[0]-.5),np.floor(e[1]-.5),'fire2',15)
    n=c.poly(T([(-6,1),(1,2),(12,9),(13,13),(5,11),(-2,6)]),'gold',5); c.line(*L(-5,2),*L(12,12),'gold',3,n); c.line(*L(-2,2),*L(12,10),'gold',8,n); c.line(*L(-4,4),*L(6,11),'gold',7,n)
    c.outline(lit=4,dark=1); return c.p
def mask(i):
    """Temple mask of stone and gold. It opens its mouth to fire."""
    c=Canvas(34,42); o=i*3
    # horns
    for s,p,d in((1,[(22,12),(28,10),(31,5),(29,0)],2),(-1,[(11,12),(5,10),(2,5),(4,0)],0)):
        m,u=c.limb(p,[3,2.6,1.8,.6]); c.put(m,'gold',steps((u+1)/2,[(.3,9),(.55,7),(.8,5),(1,3)])-d)
        for q in(p[1],((p[1][0]+p[2][0])/2,(p[1][1]+p[2][1])/2)): c.line(q[0]-2,q[1]+(-1 if s>0 else 1),q[0]+2,q[1]+(1 if s>0 else -1),'gold',2,m)
    face=[(8,11),(16,8),(24,11),(27,18),(26,26),(22,34+o),(17,38+o),(11,36+o),(7,29),(5,20)]; m=c.polym(face)
    X=c.X+.5; Y=c.Y+.5; c.shade(m,'stone',np.where(X<9,4.4+(X-5)*.4,7.4-np.clip((X-14)/11,0,1)*4.6)-np.clip((Y-24)/14,0,1)*1.2)
    k=lambda p,v,ram='stone':c.shade(c.polym(p),ram,v+(np.mean([q[1] for q in p])-Y)*.12+(np.mean([q[0] for q in p])-X)*.10 if v>3 else v)
    k([(8,12),(16,9),(16,16),(8,17)],8); k([(16,9),(23,12),(25,17),(16,16)],6); k([(7,22),(12,23),(13,30),(9,30)],8); k([(20,23),(26,21),(24,30),(20,32)],4)
    # brow, eyes, nose
    k([(5,16),(13,18.5),(13,21.5),(6,20)],2); k([(16,18.5),(26,16),(26,20),(17,21.5)],1); c.poly([(7,18),(12,19.5),(11,21),(7,20)],'fire2',10); c.poly([(18,19.6),(24,18),(23,20),(18,21.3)],'fire2',9); c.dot(9,19,'fire2',15); c.dot(20,19,'fire2',15)
    c.path([(5,15),(12,17),(14,16),(17,17),(26,14)],'gold',8); c.path([(5,16),(12,18),(14,17),(17,18),(26,15)],'gold',4)
    k([(13,17),(16,17),(18,27),(11,27)],8); k([(16,17),(18,27),(16,28),(15,20)],3); c.line(13,18,12,26,'stone',9); c.line(11,28,17,28,'stone',1)
    # crown and stone
    n=k([(7,12),(16,8),(25,12),(25,14),(16,10.5),(7,14.6)],6,'gold'); c.line(7,12,15,8,'gold',9,n); c.line(17,11,25,14,'gold',3,n); c.put(c.ellm(15.5,9,3.2,3.6),'gold',4); ball(c,15.5,9,2.4,2.8,'pink',[(.3,7),(.55,5),(1,3)])
    # mouth: full lips, or the fire behind them
    if i:
        k([(10,30),(20,30),(21,33),(18,38),(12,38),(9,33)],2); c.poly([(11,31),(19,31),(20,33),(17.5,37),(12.5,37),(10,33)],'fire2',9); c.poly([(12,32),(18,32),(18,34),(16,36),(13,36),(11.6,34)],'fire2',14)
        for x in(12,14,16,18): c.dot(x,31,'ivory',10)
    else: c.line(10,31,14,30,'stone',9); c.line(15,30,20,31,'stone',5); c.line(9,32,20,32,'stone',0); c.line(11,33,15,33,'stone',8); c.line(16,33,19,33,'stone',4); c.line(12,34,17,34,'stone',2)
    c.path([(22,24),(20,27),(22,30)],'stone',1); c.path([(8,24),(10,26)],'stone',4); c.path([(20,11),(19,14),(21,16)],'stone',2)
    for x in(5.5,26.5): c.put(c.ellm(x,26,2.6,3.4)&~c.ellm(x,26,1.1,1.8)&~m,'gold',7 if x<9 else 4)
    c.crest(16,10,3,'crimson')
    c.outline(lit=4,dark=1,skip=('gold',)); return c.p
def missile(i):
    a=-i*np.pi/6; c=Canvas(20,20); T=turn(a,10,10); X=(c.X+.5-10)*np.cos(a)+(c.Y+.5-10)*np.sin(a); Y=(c.Y+.5-10)*np.cos(a)-(c.X+.5-10)*np.sin(a)
    n=np.array([-np.sin(a),np.cos(a)]); lit=-1 if n@[.45,.9]>0 else 1; V=Y*lit*-1
    c.poly(T([(-6.5,-4),(-4,-4),(-1,-1),(-1,1),(-4,4),(-6.5,4),(-5.2,0)]),'teal',4); c.put((c.p>0)&(V<-1),'teal',6)
    m=(np.abs(Y)<=1.7)&(X>=-5.6)&(X<=7-np.abs(Y)*1.6); c.put(m,'ivory',steps(V/3.4+.5,[(.3,11),(.6,9),(1,5)])); c.put(m&(X>2.9),'crimson',steps(V/3.4+.5,[(.3,10),(.6,8),(1,5)])); c.put(m&(np.abs(X+2.4)<.6),'gold',6)
    f=(X<-5.6)&(X>-9)&(np.abs(Y)<=1.4+(X+5.6)*.35); c.put(f,'fire2',np.where(X>-7.6,14,10)); k=c.p.copy(); c.outline(lit=5,dark=2,skip=('fire2','crimson')); return c.p
