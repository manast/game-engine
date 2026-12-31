"""The player's ship, a kingfisher: gold bill, teal back and wings, rust belly and one big engine.

The parts are placed in space (x to the bow, y up, z to the viewer) and turned
around the long axis, so every bank angle is a drawing of its own.
"""
from pixels import *
W,H,CY=46,30,15                 # the ship's position in the game is at (23,15)
BANKS=(-46,-24,24,42,58)        # degrees: climbing shows the belly, diving shows the back
LEAD=[(27,3),(21,6.4),(6.5,16.4),(2,16.8)]                                    # leading edge (x,z)
FEATHERS=[(2,16.8),(3,13.4),(9.5,12.2),(2.6,11.8),(4,8.6),(9.5,7.6),(9,3)]    # tips and notches
def ship(t):
    c=Canvas(W,H); a=np.radians(t); co,si=np.cos(a),np.sin(a); top=t>0
    P=lambda x,y,z:(x,CY-(y*co-z*si)); Q=lambda pts:[P(*p) for p in pts]
    def wing(s):
        far=s<0; dim=1.7 if far else 0; at=lambda v:Q([(x,-.4,z*s) for x,z in v]); m=c.polym(at(LEAD+FEATHERS[1:]))
        z=np.abs((CY-c.Y-.5)/si); x=c.X+.5
        if top: c.shade(m,'teal',3.8+np.clip((z-4)/11,0,1)*2.6-dim)
        else: c.shade(m,'teal',1.8+np.clip((z-4)/11,0,1)*1.8-dim*.6)
        q=np.where(z>=7.4,8,0); tip=m&(x<q); c.put(tip,'crimson',(8 if top else 6)-dim*1.4); bar=m&~tip&(x<q+1.6)&(q>0); c.put(bar,'ivory',(10 if top else 6)-dim*1.6)
        p,r=P(10,-.4,12*s),P(18,-.4,7.8*s); c.line(*p,*r,'teal',(2 if top else 0)-dim*.5,m&~bar)
        e=at(LEAD); u=-1 if s*si>0 else 1; c.path([(x,y+u) for x,y in e],'gold',(8 if top else 5)-dim); c.path(e,'gold',(4 if top else 3)-dim)
    def crest():
        q=Q([(23,3,0),(17,6.6,0),(4,13.6,0),(8.6,8.4,0),(2.6,8.4,0),(9,3,0)]); m=c.polym(q); c.shade(m,'teal',3.8+np.clip((CY-3*co-c.Y)/(8*co),0,1)*2.6)
        r=Q([(9,7.6,0),(15.5,5.2,0)]); c.line(*r[0],*r[1],'teal',2,m); c.put(m&(c.X<8),'crimson',9); c.put(m&(c.X==8),'ivory',10); c.path([(x,y+1) for x,y in q[:3]],'teal',8,m&(c.X>8)); c.path(q[:3],'teal',4)
    wing(-1)
    if not top: crest()
    # Engine: a drum with a dark gap, and the bell with the fire inside
    m,f=c.span([(5,12),(12,11)],[(5,18),(12,19)]); c.put(m,'steel',steps(f,[(.18,5),(.38,7),(.55,5),(.75,3),(1,2)])); c.put(m&(c.X==7),'steel',steps(f,[(.5,2),(1,0)]))
    m,f=c.span([(2,12),(5,11.4)],[(2,18),(5,18.6)]); c.put(m,'gold',steps(f,[(.16,6),(.38,9),(.6,6),(.82,4),(1,2)])); c.put(m&(c.X==2)&(f>.18)&(f<.82),'fire2',13)
    # Hull: a round body, so the place across it is an angle
    m,f=c.span([(9,11.4),(14,10.4),(21,10),(28,10.4),(33,11.4),(37,13)],[(9,18.4),(14,19.4),(20,19.6),(27,19),(33,17.6),(37,16.4)])
    th=np.degrees(np.arccos(np.clip(1-2*f,-1,1)))-t; hx=c.X+.5          # angle from the spine on the ship itself
    c.put(m,'ivory',steps(f,[(.14,9),(.36,11),(.56,9),(.74,7),(.9,5),(1,3)],1.6))
    c.put(m&(th<np.interp(hx,[9,25,31],[44,40,10])),'teal',steps(f,[(.15,7),(.36,8),(.56,6),(.76,4),(1,3)],1.6))
    c.put(m&(th>np.interp(hx,[9,28,37],[86,92,125])),'crimson',steps(f,[(.34,10),(.56,9),(.72,7),(.88,5),(1,4)],1.6))
    c.put(m&(c.X==22),'ivory',steps(f,[(.4,5),(.7,3),(1,1)],0)); p=P(15,0,5); c.dot(15,CY+1,'ivory',4); c.dot(17,CY+1,'ivory',4)
    # Bill, two halves with a dark gape
    m,f=c.span([(35,12.6),(39,13.6),(46,15)],[(35,15),(46,15.8)]); c.put(m,'gold',steps(f,[(.35,9),(.65,7),(1,5)],0))
    m,_=c.span([(35,15.8),(42,15.8)],[(35,17.4),(42,16.2)]); c.put(m,'gold',3); c.line(34,15,41,15,'gold',0); c.line(34,12,34,16,'ivory',2)
    # Canopy
    cy=CY-4*co; ry=max(co,.8); g=c.ellm(28.6,cy+.5,5.3,3.1*ry,.16); c.put(g,'glass',0); g2=c.ellm(28.6,cy+.3,4.4,2.3*ry,.16); u=(c.X-28.6)*.34+(c.Y+.5-cy)*1.2
    c.put(g2,'glass',steps((u+6)/12,[(.36,4),(.5,3),(.66,2),(1,1)],1.6)); c.line(26,cy-1,28,cy-1.4,'glass',5,g2)
    if top: crest()
    wing(1)
    keep=c.p.copy(); c.outline(lit=4.5,dark=1); c.p[:,41:]=keep[:,41:]
    return c.p
def ships(): return [ship(t) for t in BANKS]
def gun(i):
    """The gun below the bill: at rest, thrown back with a hot muzzle, half way out again."""
    c=Canvas(15,5); x=14-(0,3,1)[i]
    c.poly([(6,1),(x,1),(x,3),(6,3)],'steel',5); c.line(6,2,x-1,2,'steel',1); c.poly([(x-2,0),(x,0),(x,4),(x-2,4)],'gold',5); c.line(x-2,1,x-1,1,'gold',8); c.line(x-2,3,x-1,3,'gold',2)
    if i==1: c.dot(x-1,1,'fire2',15); c.dot(x-1,2,'fire2',12)
    c.poly([(1,0),(8,0),(9,2),(7,5),(2,5),(0,2)],'steel',3); c.line(1,0,7,0,'steel',2); c.line(1,1,8,1,'steel',6); c.line(2,3,7,3,'steel',1); c.line(2,4,6,4,'steel',0); c.dot(3,2,'gold',7); c.dot(5,2,'gold',7)
    return c.p
def flame(i):
    """The jet, three lengths with two flickers each. It ends at the right border."""
    n=(4.5,7,11)[i//2]+(i&1)*1.4; c=Canvas(14,7); x=14-(c.X+.5); y=abs(c.Y+.5-3.5); k=np.clip(x/n,0,1.2); r=2.9*(1-k**1.5)*(1+.12*np.sin(x*1.5+(i&1)*2)); e=y/np.maximum(r,.01)
    c.put((k<1)&(e<=1),'fire2',steps(e*.66+k*.62,[(.26,15),(.42,13),(.58,11),(.74,9),(.92,7),(9,5)],1.4)); return c.p
def muzzle(i):
    """Flash in front of the gun: a star with a long point, then a ragged ring."""
    if i==0: r=["...c......",".c.bc.....","..baab....","baaaaaabc.","aaaaaaaabc","baaaaaabc.","..baab....",".c.bc.....","...c......"]
    else: r=["..........","...c......",".c.bc.....","..b..b.d..",".b....abcd","..b..b.d..",".c.bc.....","...c......",".........."]
    return stamp(r,dict(a=('fire2',15),b=('fire2',12),c=('fire2',9),d=('fire2',6)))
def pod(i):
    """An escort: a blue eye in a gold shell, whose wing blades turn."""
    c=Canvas(14,14); a=i*np.pi/8
    for k in range(4):
        b=a+k*np.pi/2; u,v=np.cos(b),np.sin(b); q=[(7+u*3.4-v*2.2,7+v*3.4+u*2.2),(7+u*6.8+v,7+v*6.8-u),(7+u*3.4+v*2.2,7+v*3.4-u*2.2)]; c.poly(q,'teal',7 if v<.3 else 4); c.line(q[0][0],q[0][1],q[1][0],q[1][1],'gold',8 if v<.3 else 4)
    ball(c,7,7,4.6,4.6,'gold',[(.25,9),(.5,7),(.75,5),(1,3)]); c.put(c.ellm(7,7,3.2,3.2),'glass',0); ball(c,7,7,2.6,2.6,'glass',[(.32,5),(.55,4),(.8,3),(1,2)]); c.outline(lit=5,dark=1); return c.p
def life():
    """The ship for the status line."""
    return stamp(["...h............","..hcc...........","..icttt.ggg.....",".otttttgGgbg....","oOiiiiiibbbiyy..","oOriiiiiiiiiYYYy",".ootrrrrrrrr....","..iccttt........","..YYy..........."],
      dict(h=('teal',5),c=('crimson',9),i=('ivory',10),t=('teal',6),g=('glass',2),G=('glass',5),b=('glass',3),o=('gold',4),O=('gold',8),r=('crimson',8),y=('gold',5),Y=('gold',8)))
