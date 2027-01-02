"""The two bosses. What moves should stay together at the front and at the back, see moving() in make_art.py."""
import functools
import numpy as np
from pixels import *
steps=functools.partial(steps,zone=4.2)           # big shapes have room for wide gradients
RED=[(.16,10),(.36,8),(.6,6),(.82,4),(1,2)]; DIM=[(.3,6),(.6,4),(1,2)]; GOLD=[(.22,9),(.45,7),(.72,5),(1,3)]
def arm(c,pts,rs,ram,st):
    """A limb with its own dark edge, so that it stands out from what is behind."""
    m,_=c.limb(pts,[r+1 for r in rs]); c.put(m,ram,0); m,u=c.limb(pts,rs); return c.put(m,ram,steps((u+1)/2,st))
def knob(c,x,y,r,st=GOLD): c.put(c.ellm(x,y,r+.9,r+.9),'gold',0); ball(c,x,y,r,r,'gold',st)
def crab(i,claw):
    """A hermit crab that carries a drowned shrine. i is the step of the legs, claw how far the claw opens."""
    c=Canvas(118,98); L=[(0,0,0),(-4,3,0),(0,-3,-4)][i]; F=[(0,0,0),(3,-4,0),(-4,0,2)][i]
    # far legs, dark
    for k,x in ((0,58),(2,90)):
        l=L[2-k]; f=F[2-k]; arm(c,[(x,64),(x+9+k*2,54+l),(x+14+k*3+f,72+l*.5),(x+11+k*3+f,90+min(l,0))],[2.6,2.4,1.8,.5],'crimson',[(.4,4),(1,2)])
    c0,c=c,Canvas(118,98)
    # shrine: steps, dark hall with the idol, columns, beam, roof
    S=lambda x0,y0,x1,y1,v:(c.shade(c.polym([(x0,y0),(x1,y0),(x1,y1),(x0,y1)]),'stone',v+1.4-(c.X-x0)/(x1-x0)*3),c.line(x0,y0,x1-1,y0,'stone',min(v+3,9)),c.line(x0,y1-1,x1-1,y1-1,'stone',1),c.poly([(x1-5,y0),(x1,y0),(x1,y1),(x1-5,y1)],'stone',max(v-3,1)))
    c.poly([(56,18),(92,18),(92,40),(56,40)],'violet',0); c.poly([(58,20),(90,20),(90,24),(58,24)],'violet',1)
    g=c.ellm(74,30,8,9.6); c.put(g,'fire2',2); c.put(c.ellm(74,30.4,5.8,7.6),'fire2',5); ball(c,74,28,3.6,4,'fire2',[(.3,15),(.55,12),(1,9)]); c.poly([(69,33),(79,33),(81,39),(67,39)],'fire2',9); c.poly([(71,34),(76,34),(76,39),(70,39)],'fire2',12); c.dot(73,28,'fire2',3); c.dot(76,28,'fire2',3)
    for x in(55,64,81,90):
        c.poly([(x-3,18),(x+3,18),(x+3,41),(x-3,41)],'stone',5); 
        for q,v in((-3,2),(-2,8),(-1,9),(0,6),(1,4),(2,1)): c.line(x+q,20,x+q,38,'stone',v)
        for y in(18,38): c.poly([(x-4,y),(x+4,y),(x+4,y+3),(x-4,y+3)],'stone',5); c.line(x-4,y,x+1,y,'stone',8); c.line(x-4,y+2,x+3,y+2,'stone',2)
    c.path([(90,24),(89,28),(91,31)],'stone',1); c.path([(54,30),(56,33),(54,36)],'stone',3)
    S(50,41,97,45,6); S(46,45,101,50,5); 
    for x in(58,69,80,91): c.line(x,46,x,48,'stone',2)
    S(50,14,96,18,6)
    m,f=c.span([(43,13),(47,11),(54,4),(92,4),(99,11),(103,13)],[(43,14.4),(103,14.4)]); c.put(m,'teal',steps(f,[(.2,7),(.55,6),(.8,5),(1,3)])); 
    for k in range(-6,7): x0,x1=73+k*3.3,73+k*4.6; c.line(x0,4,x1,13,'teal',2 if k<3 else 1,m); c.line(x0+1,4,x1+1,13,'teal',8 if k<1 else 6 if k<4 else 4,m)
    c.path([(42,12),(46,11),(53,3)],'gold',8); c.path([(93,3),(100,11),(104,12)],'gold',4); c.line(43,14,103,14,'gold',5); c.line(43,15,103,15,'gold',2); c.poly([(52,2),(94,2),(94,4.5),(52,4.5)],'gold',6); c.line(52,2,93,2,'gold',9)
    for x in(52,94): c.poly([(x-3,3),(x,-1),(x+2,3)],'gold',8 if x<60 else 5)
    c.p=np.vstack([np.zeros((5,c.w),np.uint8),c.p[:32],c.p[37:]]); c0.over(c.p); c=c0           # shorter columns
    # carapace
    m=c.ellm(68,61,31,14.4); c.put(m&(c.Y<50),'crimson',0); m&=c.Y>=50; x,y=(c.X+.5-68)/31,(c.Y+.5-61)/14.4; c.put(m,'crimson',steps(np.hypot((x+.42)*.8,y+.75)/1.6,[(.16,10),(.34,8),(.56,6),(.78,4),(1.4,2)]))
    b=m&(y>.32); c.put(b,'gold',steps((y-.32)/.68,[(.2,6),(.5,4),(1,2)])); c.put(m&(np.abs(y-.32)<.06),'gold',8); 
    for q in(47,56,65,74,83,91): c.path([(q,66),(q+1,70),(q+3,74)],'gold',1,b)
    for q,w in((49,57),(58,55),(68,55),(78,56),(87,58)): knob(c,q,w,1.9)
    for q,w in((53,61),(64,60),(73,61),(83,62)): c.put(c.ellm(q,w,1.6,1.2),'crimson',3)
    # head and eyes on stalks
    ball(c,46,63,10,9,'crimson',RED); c.path([(38,66),(42,69),(48,70)],'crimson',1); c.path([(38,67),(42,70),(48,71)],'gold',6); c.poly([(37,67),(40,68.6),(38,73)],'gold',7); c.poly([(42,69.6),(45,70),(42,75)],'gold',6)
    for q,w,k in((43,43,0),(36,46,1)):
        arm(c,[(q+4,58),(q+1,w+3)],[1.8,1.5],'crimson',RED); c.put(c.ellm(q,w,4.2,4.2),'steel',0); ball(c,q,w,3.4,3.4,'fire2',[(.25,15),(.5,13),(.75,10),(1,7)]); c.line(q-1,w-2,q-1,w+1,'steel',0)
    # near legs
    for k,x in enumerate((66,79,91)):
        l=L[k]; f=F[k]; p=[(x,66),(x+5+k*2,58+l),(x+9+k*3+f,76+l*.5),(x+6+k*4+f,96+min(l,0))]; arm(c,p[2:],[2.8,.5],'crimson',RED); arm(c,p[1:3],[3.4,2.5],'crimson',RED); arm(c,p[:2],[3.7,3.3],'crimson',RED); knob(c,*p[1],2.8); knob(c,*p[2],2.1)
        c.dot(p[3][0],p[3][1]-1,'gold',7)
    # near claw: upper arm, wrist, thick lower half and the finger above, which opens
    o=[0,.28,.6][claw]; arm(c,[(45,68),(33,79),(24,72)],[4.6,4.4,5],'crimson',RED); knob(c,33,79,3.6)
    pt=(25,64); r=lambda P,a:[(pt[0]+(x-pt[0])*np.cos(a)-(y-pt[1])*np.sin(a),pt[1]+(x-pt[0])*np.sin(a)+(y-pt[1])*np.cos(a)) for x,y in P]
    def half(P,a,hi,lo):
        Q=r(P,a); m=c.polym(Q); e=np.pad(m,1); g=(e[:-2,1:-1]|e[2:,1:-1]|e[1:-1,:-2]|e[1:-1,2:]); c.put(g,'crimson',0); H=r(hi,a); f=np.array(H); d=np.min([np.hypot(c.X+.5-(A[0]+(B[0]-A[0])*t),c.Y+.5-(A[1]+(B[1]-A[1])*t)) for A,B in zip(f,f[1:]) for t in np.linspace(0,1,14)],0); c.put(m,'crimson',steps(d,[(1.6,10),(3.6,8),(6.2,6),(8.6,4),(99,3)])); return m
    half([(33,64),(32,72),(24,76),(14,73),(5,64),(3,56),(9,61),(15,64),(19,63),(24,62)],-o*.35,[(5,59),(12,66),(22,68)],0)
    for x,y in((10,62),(14,64.4),(18,64)): q=r([(x,y)],-o*.35)[0]; c.put(c.ellm(q[0],q[1],1.4,1.3),'ivory',9)
    m=half([(33,66),(33,57),(26,50),(16,47),(7,50),(2,56),(10,56),(17,58),(22,62),(25,66)],o*.8,[(28,56),(22,51),(14,49),(6,52)],0)
    for x,y in((12,57),(17,58.6)): q=r([(x,y)],o*.8)[0]; c.put(c.ellm(q[0],q[1],1.4,1.3),'ivory',9)
    for x,y in((27,55),(20,51.4)): q=r([(x,y)],o*.8)[0]; knob(c,q[0],q[1],1.5)
    for x in (55,64,81,90):
        c.line(x-2,24,x+2,24,'crimson',6)
        c.line(x-2,25,x+2,25,'gold',8)
    c.path([(52,43),(58,45),(89,45),(96,43)],'teal',5)
    for x in (62,73,84):
        c.crest(x,45,2)
    knob(c,28,65,3.2)
    # Fired tiles, tied rafters and pierced stone screens. Keep the
    # column shafts pale so the dark openings still read at a distance.
    solid = c.p != 0
    for k in range(-5, 6):
        x = 73 + k*4
        for y in (12, 16):
            u = x + (k if y == 16 else 0)
            c.line(u-1,y,u+1,y,'teal',3)
            c.dot(u-1,y+1,'teal',7)
        c.dot(x,20,'gold',9)
        c.dot(x,21,'gold',3)
    for x in (59,72,86):
        if x != 72:
            for y in (27,32,37):
                c.path([(x-2,y),(x,y-2),(x+2,y),(x,y+2),(x-2,y)],'stone',3)
                c.dot(x,y,'fire2',10)
        for u in (-3,1):
            c.line(x+u,46,x+u+1,46,'stone',8)
            c.line(x+u+1,47,x+u+2,47,'stone',2)
    # The captive idol has a furrowed brow and a little beaten gold mask.
    c.path([(69,31),(73,33),(77,31)],'crimson',3)
    c.line(70,32,72,33,'gold',9)
    c.line(72,34,73,36,'gold',4)
    c.dot(75,33,'ivory',11)
    c.crest(73,14,5,'crimson')
    # The enamel edge turns with the claw about the wrist pin.
    c.path(r([(6,54),(13,50),(20,50),(24,52)],o*.8),'ivory',10,m)
    c.path(r([(9,55),(17,54),(23,57),(26,61)],o*.8),'crimson',4,m)
    for x,y in ((15,52),(18,52),(23,55),(28,58)):
        u,v = r([(x,y)],o*.8)[0]
        c.dot(u,v,'crimson',6)
        c.dot(u,v+1,'crimson',10)
    for x,y in ((43,43),(36,46)):
        c.line(x-2,y-2,x-1,y-2,'ivory',11)
        c.dot(x+1,y+1,'crimson',5)
        c.line(x,y+3,x+2,y+2,'gold',7)
    for x in (48,56):
        c.path([(x,60),(x+1,62),(x+5,63)],'crimson',4)
        c.line(x+1,63,x+3,64,'crimson',9)
    c.p[~solid] = 0
    c.outline(lit=3.5,dark=1,skip=('gold','ivory')); return c.p
def angler(i,tail):
    """An angler fish built as an airship. i opens the mouth, tail turns the fin."""
    c=Canvas(132,96); J=[2,7,13][i]
    # tail fin
    w=(-5,0,5)[tail]; q=[(92,44),(104,44),(124,24+w),(129,21+w),(121,38+w*.6),(114,49+w*.3),(121,61+w*.6),(127,75+w),(121,72+w),(104,56),(92,55)]; m=c.polym(q); c.shade(m,'pink',np.where(c.Y<=50,3.2+(c.X-104)/24*2.2,2.2+(c.X-104)/24*1.6))
    for a,b in(((102,47),(126,24+w)),((104,48),(119,38+w*.6)),((104,51),(119,59+w*.6)),((102,54),(124,72+w))): c.line(*a,*b,'pink',1,m); c.line(a[0],a[1]-1,b[0],b[1]-1,'pink',6 if a[1]<50 else 5,m)
    c.path([(104,44),(124,24+w),(129,21+w)],'gold',8); c.path([(104,56),(121,72+w),(127,75+w)],'gold',5)
    # back sail with gold spines
    m=c.poly([(50,28),(55,15),(64,21),(68,12),(76,20),(81,13),(87,25),(92,22),(96,40)],'pink',4); c.shade(m,'pink',5.6-np.clip((c.Y-13)/18,0,1)*2.4-np.clip((c.X-60)/36,0,1)*1.2)
    for a,b in(((54,28),(55,14)),((64,26),(68,11)),((76,28),(81,12)),((87,34),(92,21))): c.line(*a,*b,'gold',4); c.line(a[0]-1,a[1],b[0]-1,b[1],'gold',9)
    # hull
    top=[(18,46),(22,37),(32,29),(46,24),(62,24),(78,29),(92,38),(104,45)]; bot=[(18,52),(26,63),(38,71),(52,74),(68,72),(84,65),(96,57),(104,54)]; m,f=c.span(top,bot)
    x=(c.X+.5-48)/56; v=f+np.clip(x,0,1)*.22; c.put(m,'violet',steps(v,[(.07,8),(.13,10),(.24,9),(.40,8),(.56,6),(.72,4),(.88,3),(2,2)])); hull=m
    hl=c.ellm(38,34,9,2.6,-.42)&m; c.put(hl,'violet',11)
    c.put(m&(f>.90)&(c.X>40),'violet',5)                                   # light from the lake on the keel
    for r in range(5):
        for k in range(12):
            sx=60+k*5+(r%2)*2.5; sy=36+r*7; s=m&(np.abs(np.hypot(c.X+.5-sx,c.Y+.5-sy)-3)<.55)&(c.X+.5>sx+.5)&(c.X>66); c.p=np.where(s&(f>.12)&(f<.9),np.maximum(c.p.astype(int)-2,FIRST['violet']),c.p).astype(np.uint8)
    for x0,b in((67,5),(80,4),(92,3)):
        s=m&(np.abs(c.X+.5-x0-b*np.sqrt(np.clip(1-(2*f-1)**2,0,1)))<1.3); c.put(s,'gold',steps(f,[(.12,7),(.3,9),(.5,7),(.72,5),(1,3)])); c.put(np.roll(s,1,1)&~s&m,'violet',1)
    # mouth: a cavity, the jaw below it turns down
    up=[(14,48),(24,50),(38,53),(50,54),(58,52)]; jaw=[(12,52+J),(18,60+J*.9),(30,66+J*.7),(44,66+J*.35),(58,56)]
    c.p[(c.X<59)&(c.Y+.5>np.interp(c.X+.5,*zip(*up)))&hull&(c.Y<78)&(c.X<34)]=0
    m=c.poly([(17,49)]+up[1:]+[(60,56),(46,64+J*.3),(26,62+J*.6),(18,57+J*.9),(20+i*2,54+J*.4)],'violet',0)
    if i: d=np.hypot((c.X+.5-52)/(16+i*5),(c.Y+.5-57)/(5+i*2.5)); g=m&(d<1); c.put(g,'fire2',steps(d,[(.4,14 if i==2 else 11),(.62,11 if i==2 else 8),(.82,7),(1,4)]))
    m2,f2=c.span([(11,51+J),(24,60+J*.75),(44,62+J*.3),(60,55)],[(11,54+J),(20,64+J*.75),(36,min(73,69+J*.4)),(50,74),(60,74)]); m2&=c.Y<74; c.put(m2,'violet',steps(f2,[(.2,7),(.5,5),(.8,3),(1,2)])); 
    c.path([(12,50+J),(24,59+J*.75),(44,61+J*.3),(59,54)],'gold',8); c.path([(12,51+J),(24,60+J*.75),(44,62+J*.3),(59,55)],'gold',4)
    c.path([(14,47),(24,49),(38,52),(50,53),(59,52)],'gold',9); c.path([(14,48),(24,50),(38,53),(50,54),(59,53)],'gold',5)
    for k,x0 in enumerate((16,21,26,31,36,41,46)):
        y0=np.interp(x0+1.5,*zip(*up))+1; h=5.4-(k%2)*1.6; c.poly([(x0,y0),(x0+3.4,y0+.4),(x0+1.2,y0+h)],'ivory',10); c.line(x0+2,y0,x0+1,y0+h-2,'ivory',7)
        y1=np.interp(x0,[12,24,44,59],[50+J,59+J*.75,61+J*.3,54]); h=min(5-(k%2)*1.4,max(2.4,y1-y0-1)); c.poly([(x0-2,y1),(x0+1.4,y1+.8),(x0-.6,y1-h)],'ivory',9)
    # eye in a gold ring
    c.put(c.ellm(43,38,9.4,9.2),'gold',1); ball(c,43,38,8.4,8.2,'gold',GOLD); c.put(c.ellm(42.6,38,6.2,6.2),'steel',0); ball(c,42.6,38,5.4,5.4,'fire2',[(.2,15),(.4,13),(.65,10),(.85,8),(1,6)]); c.put(c.ellm(40.6,38.6,1.6,3.6),'steel',0); c.put(c.ellm(39.4,35.8,1.2,1.2),'ivory',11); m=c.poly([(33,30),(44,27.6),(52,33),(44,32),(36,35)],'violet',4); c.path([(33,30),(44,28),(51,32)],'violet',8,m)
    # nostril and cheek plate
    c.put(c.ellm(24,43,1.8,1.2,-.4),'violet',1); c.path([(56,42),(60,46),(60,51)],'violet',2,hull); c.path([(57,42),(61,46),(61,51)],'violet',9,hull)
    # chest fin
    m=c.poly([(66,58),(75,56),(87,66),(92,75),(82,74),(73,68)],'pink',5); c.shade(m,'pink',5.8-np.clip((c.Y-57)/18,0,1)*2.6)
    for a,b in(((69,59),(82,73)),((72,58),(87,74)),((75,57),(91,74))): c.line(*a,*b,'pink',2,m); c.line(a[0]+1,a[1],b[0]+1,b[1],'pink',6,m)
    c.path([(66,57),(75,55),(87,65),(92,74)],'gold',8); c.path([(66,58),(75,56),(87,66),(91,74)],'gold',4)
    # gondola
    c.line(56,73,56,78,'steel',2); c.line(71,70,71,78,'steel',2); c.poly([(50,78),(74,78),(78,81),(72,86),(55,86),(48,81)],'steel',3); c.line(50,78,73,78,'steel',6); c.line(49,79,75,79,'steel',5); c.line(53,84,73,84,'steel',1); c.line(55,85,72,85,'steel',0)
    for x0 in range(54,74,5): c.poly([(x0,81),(x0+3,81),(x0+3,83),(x0,83)],'fire2',12); c.dot(x0,81,'fire2',15)
    c.poly([(42,80),(50,79),(50,83),(42,82)],'gold',5); c.line(42,80,49,79,'gold',8)
    # lure
    c.path([(46,24),(42,14),(33,7),(22,7),(16,14),(15,22)],'steel',2); c.path([(45,24),(41,14),(33,6),(22,6),(15,14),(14,22)],'steel',6)
    c.put(c.ellm(15,31,7.4,7.4),'gold',1); ball(c,15,31,6.4,6.4,'fire2',[(.22,15),(.45,14),(.7,12),(.9,10),(1,8)]); c.poly([(11,24),(19,24),(18,27),(12,27)],'gold',5); c.line(11,24,18,24,'gold',9); c.poly([(13,37),(17,37),(15,41)],'gold',6)
    # Gilded gills and the three lights of its pressure vessel.
    for x,y in ((62,35),(77,43),(89,49)):
        c.crest(x,y,4 if x==62 else 3)
    c.path([(27,43),(33,46),(46,48),(54,45)],'violet',2)
    c.path([(27,44),(33,47),(46,49),(54,46)],'gold',8)
    # Punched gill slits, nail heads in the gold ribs and tiny
    # iridescent scales on the air bladder.
    solid = c.p != 0
    for x,y in ((54,34),(58,37),(62,41)):
        c.path([(x,y),(x+2,y+3),(x+1,y+6)],'violet',3)
        c.path([(x+1,y),(x+3,y+3),(x+2,y+6)],'violet',10)
        c.dot(x+1,y+1,'ivory',11)
    for j in range(4):
        for k in range(5):
            x,y = 74+5*k+(j&1)*2, 39+5*j
            if hull[y,x] and FIRST['violet'] < c.p[y,x] < FIRST['violet']+11:
                c.dot(x,y,'violet',9-j)
                c.dot(x+1,y+1,'violet',7-j)
    for x,y in ((68,30),(71,38),(72,47),(71,54),(82,36),(84,49),(94,45)):
        c.dot(x,y,'gold',2)
        c.dot(x-1,y-1,'gold',9)
    # Whalebone spars and the lens in the fishing light.
    for x,y in ((55,17),(68,14),(81,16),(92,25)):
        c.line(x,y+2,x+4,y+7,'pink',2)
        c.line(x+1,y+2,x+4,y+5,'pink',6)
    c.path([(10,30),(12,27),(17,27),(19,29)],'gold',6)
    c.line(11,30,13,28,'ivory',11)
    c.path([(12,34),(15,35),(18,33)],'fire2',8)
    c.dot(16,31,'ivory',11)
    c.line(38,42,42,44,'gold',4)
    c.path([(48,37),(46,41),(43,42)],'fire2',6)
    c.path([(28,39),(33,35),(34,33)],'violet',6)
    c.line(30,39,33,37,'violet',10)
    c.line(34,30,40,28,'violet',11)
    c.line(53,80,74,80,'steel',1)
    for x in range(54,74,5):
        c.dot(x+2,82,'fire2',8)
        c.dot(x+3,81,'steel',0)
    c.p[~solid] = 0
    c.outline(lit=4,dark=1,skip=('gold','ivory','fire2')); return c.p
