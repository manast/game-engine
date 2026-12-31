"""The player's ship, a kingfisher: gold bill, teal back and wings, rust belly and one big engine.

The parts are placed in space (x to the bow, y up, z to the viewer) and turned
around the long axis, so every bank angle is a drawing of its own.
"""
from pixels import *
W,H,CX,CY=66,40,0,20
BANKS=(-45,-24,22,38,54)        # degrees: climbing shows the belly, diving shows the back
LEAD=[(38,4),(30,9),(9,25),(3,25.6)]                                      # leading edge (x,z)
FEATHERS=[(3,25.6),(4.5,21),(14,18.6),(4,18.2),(6,13.4),(14,11.4),(13,4)]                     # tips and notches
def ship(t):
    c=Canvas(W,H); a=np.radians(t); co,si=np.cos(a),np.sin(a); top=t>0
    P=lambda x,y,z:(x,CY-(y*co-z*si)); Q=lambda pts:[P(*p) for p in pts]
    def wing(s):
        far=s<0; dim=1.7 if far else 0; at=lambda v:Q([(x,-.5,z*s) for x,z in v]); m=c.polym(at(LEAD+FEATHERS[1:]))
        z=np.abs((CY-c.Y-.5)/si); x=c.X+.5; k=np.interp(z,[5,10,21],[38,30,12])-x         # k: how far behind the leading edge
        if top: v=np.where(k<4,6,np.where(z>18.5,6,np.where((z<8)|(k>17),4,5))); c.put(m,'teal',v-dim)
        else: c.put(m,'teal',np.where(k<5,4,np.where((z<9)|(k>17),2,3))-dim*.6)
        # Tips of the feathers, then the gap between them
        q=np.where(z>=18.4,12,np.where(z>=11.4,11.5,0)); tip=m&(x<q); c.put(tip,'crimson',(8 if top else 6)-dim*1.4); bar=m&~tip&(x<q+2.6)&(q>0); c.put(bar,'ivory',(10 if top else 6)-dim*1.6)
        p,r=P(15,-.5,18.5*s),P(26.5,-.5,11.8*s); c.line(*p,*r,'teal',(2 if top else 0)-dim*.5,m&~bar)
        if top and not far: p,r=P(16,-.5,12.5*s),P(27,-.5,8.5*s); c.line(*p,*r,'teal',7,m&~bar)
        e=at(LEAD); u=-1 if s*si>0 else 1
        c.path([(x,y+u) for x,y in e],'gold',(8 if top else 5)-dim); c.path(e,'gold',(4 if top else 3)-dim)
    def crest():
        q=Q([(33,4,0),(24,9.5,0),(6,19,0),(12.5,11.5,0),(4,11.5,0),(13,4,0)]); m=c.poly(q,'teal',5)
        c.put(m&(c.Y<CY-10*co)&(c.X+.5>14),'teal',6); r=Q([(12.5,11.5,0),(22,7.5,0)]); c.line(*r[0],*r[1],'teal',2,m)
        c.put(m&(c.X<12),'crimson',9); c.put(m&(c.X>=12)&(c.X<14),'ivory',10); c.path([(x,y+1) for x,y in q[:3]],'teal',8,m&(c.X>13)); c.path(q[:3],'teal',4)
    wing(-1)
    if not top: crest()
    # Engine: a drum, a dark gap and the bell with the fire inside
    m,f=c.span([(7,15.8),(18,15)],[(7,24.4),(18,25.4)]); c.put(m,'steel',steps(f,[(.14,5),(.3,7),(.45,5),(.62,4),(.8,2),(1,3)])); c.put(m&((c.X==9)|(c.X==12)),'steel',steps(f,[(.5,2),(1,0)]))
    m,f=c.span([(3,16.6),(7,15.8)],[(3,23.4),(7,24.4)]); c.put(m,'gold',steps(f,[(.12,6),(.32,9),(.55,6),(.8,4),(1,2)])); c.put(m&(c.X==3)&(f>.15)&(f<.85),'fire2',13)
    # Hull: a round body, so the place across it is an angle
    m,f=c.span([(13,16),(20,14.6),(30,13.8),(40,14.4),(47,15.6),(52,17.2)],[(13,24.4),(20,25.6),(29,25.8),(38,25),(46,23.4),(52,21.6)])
    th=np.degrees(np.arccos(np.clip(1-2*f,-1,1)))-t          # angle from the spine on the ship itself
    c.put(m,'ivory',steps(f,[(.12,9),(.32,11),(.48,9),(.62,7),(.78,5),(1,3)]))
    hx=c.X+.5; sp=m&(th<np.interp(hx,[13,36,44],[44,40,10])); c.put(sp,'teal',steps(f,[(.14,7),(.32,8),(.5,6),(.7,4),(1,3)]))
    be=m&(th>np.interp(hx,[13,40,52],[86,92,125])); c.put(be,'crimson',steps(f,[(.32,10),(.55,9),(.68,8),(.82,6),(.92,4),(1,5)]))
    for x in(19,33): c.put(m&(c.X==x),'ivory',steps(f,[(.4,5),(.7,3),(1,1)])); 
    p=P(24,0,7); c.dot(p[0],CY+1,'ivory',4); c.dot(p[0]+2,CY+1,'ivory',4); c.dot(p[0]+4,CY+1,'ivory',4)
    # Bill, two halves with a dark gape
    m,f=c.span([(50,16.6),(56,17.8),(65,20)],[(50,20),(65,20.6)]); c.put(m,'gold',steps(f,[(.35,9),(.62,7),(1,5)]))
    m,_=c.span([(50,20.6),(60,20.6)],[(50,23),(54,22.4),(60,21.2)]); c.put(m,'gold',3); c.line(48,20,59,20,'gold',0); c.line(49,16,49,22,'ivory',2); 
    # Canopy
    cy=CY-5.4*co; ry=max(co,.78); g=c.ellm(41,cy+.6,7.4,4.2*ry,.17); c.put(g,'glass',0)
    g2=c.ellm(41,cy+.4,6.4,3.3*ry,.17); u=(c.X-41)*.30+(c.Y+.5-cy)*1.2; c.put(g2,'glass',steps(u,[(-2.2,4),(-.4,3),(1.6,2),(9,1)]))
    c.line(37,cy-1,40,cy-1.8,'glass',5,g2); c.line(43,cy-3,42,cy+4,'ivory',4,g2)
    if top: crest()
    wing(1)
    keep=c.p.copy(); c.outline(lit=4.5,dark=1); c.p[:,58:]=keep[:,58:]
    return c.p
def ships(): return [ship(t) for t in BANKS]

def gun(i):
    """The gun below the bill: at rest, thrown back with a hot muzzle, half way out again."""
    c=Canvas(20,7); b=(0,4,2)[i]; x=19-b
    c.poly([(8,1),(x,1),(x,4),(8,4)],'steel',4); c.line(8,1,x-1,1,'steel',6); c.line(8,3,x-1,3,'steel',1); c.poly([(x-3,0),(x,0),(x,5),(x-3,5)],'gold',5); c.line(x-3,1,x-1,1,'gold',8); c.line(x-3,4,x-1,4,'gold',1); c.line(x-3,0,x-1,0,'gold',3)
    if i: c.dot(x-1,2,'fire2',13); c.dot(x-1,1,'fire2',15); c.dot(x-2,2,'fire2',9)
    c.poly([(1,0),(11,0),(12,3),(10,6),(3,6),(0,3)],'steel',3); c.line(1,0,10,0,'steel',2); c.line(1,1,11,1,'steel',6); c.line(2,4,11,4,'steel',1); c.line(3,5,9,5,'steel',0); c.dot(4,2,'gold',7); c.dot(7,2,'gold',7)
    return c.p
def flame(i):
    """The jet, three lengths with two flickers each. It ends at the right border."""
    n=(6,9.5,14.5)[i//2]+(i&1)*1.6; c=Canvas(18,9); x=18-(c.X+.5); y=abs(c.Y+.5-4.5); k=np.clip(x/n,0,1.2); r=3.9*(1-k**1.5)*(1+.12*np.sin(x*1.5+(i&1)*2)); e=y/np.maximum(r,.01)
    c.put((k<1)&(e<=1),'fire2',steps(e*.66+k*.62,[(.26,15),(.42,13),(.58,11),(.74,9),(.92,7),(9,5)])); d=(abs((x-3-(i&1))%5-1)<.6)&(y<1.2)&(k<.7); c.put(d&(c.p>0),'fire2',15)
    return c.p
def muzzle(i):
    """Flash in front of the gun: a star with a long point, then a ragged ring."""
    if i==0: r=["....c.........","..c.bc........",".bb.bb..c.....","..baabbb......","baaaaaaaabbcc.","aaaaaaaaaaaabc","baaaaaaaabbcc.","..baabbb......",".bb.bb..c.....","..c.bc........","....c........."]
    else: r=["..............","...c...c......","..cbc.........",".cb.bbc..d....","cb...abbc.....","b.....aabbcd..","cb...abbc.....",".cb.bbc..d....","..cbc.........","...c...c......",".............."]
    return stamp(r,dict(a=('fire2',15),b=('fire2',12),c=('fire2',9),d=('fire2',6)))
def pod(i):
    """An escort: a blue eye in a gold shell, whose wing blades turn."""
    c=Canvas(20,20); a=i*np.pi/8
    for k in range(4):
        b=a+k*np.pi/2; u,v=np.cos(b),np.sin(b); q=[(10+u*5-v*3,10+v*5+u*3),(10+u*9.6+v*1.5,10+v*9.6-u*1.5),(10+u*5+v*3,10+v*5-u*3)]; c.poly(q,'teal',7 if v<.3 else 4); c.line(q[0][0],q[0][1],q[1][0],q[1][1],'gold',8 if v<.3 else 4)
    ball(c,10,10,6.6,6.6,'gold',[(.25,9),(.5,7),(.75,5),(1,3)]); m=c.ellm(10,10,4.6,4.6); c.put(m,'glass',0); ball(c,10,10,3.8,3.8,'glass',[(.28,5),(.5,4),(.75,3),(1,2)]); c.outline(lit=5,dark=1); return c.p
def life():
    """The ship for the status line."""
    return stamp(["...h............","..hcc...........","..icttt.ggg.....",".otttttgGgbg....","oOiiiiiibbbiyy..","oOriiiiiiiiiYYYy",".ootrrrrrrrr....","..iccttt........","..YYy..........."],
      dict(h=('teal',5),c=('crimson',9),i=('ivory',10),t=('teal',6),g=('glass',2),G=('glass',5),b=('glass',3),o=('gold',4),O=('gold',8),r=('crimson',8),y=('gold',5),Y=('gold',8)))
