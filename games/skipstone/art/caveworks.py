"""What stands in the crystal caves, by place. y=124 is the water. The near ramp has rock in its
steps 0 to 4 and the second family of crystals above them; the far ramp has the first family.
The light is the shaft of day: to the right (s=1) or to the left (s=-1).
"""
from crystals import *
def sh(m,dx,dy): return np.roll(np.roll(m,dx,1),dy,0)
def stone(c,pts,s=1,lo=.6,hi=3.8,rim=6.5,seed=0,cut=None,m=None):
    """Rock with cracks and facets, a lit edge on the side of the light and black on the other."""
    m=c.polym(pts) if m is None else m; m=m if cut is None else m&cut; X,Y=c.X,c.Y; ys=np.nonzero(m.any(1))[0]; xs=np.nonzero(m.any(0))[0]; y0,y1=ys[0],ys[-1]; x0,x1=xs[0],xs[-1]
    a=np.floor((X+Y*.6+3*np.sin(Y*.23+seed))/9); b=np.floor((Y-X*.35+3*np.sin(X*.19+seed))/8); f=.5+.5*np.sin(a*2.3+b*3.9+seed); g=np.clip((X-x0)/max(x1-x0,1),0,1); g=g if s>0 else 1-g; t=np.clip((Y-y0)/max(y1-y0,1),0,1)
    c.shade(m,'near',lo+(hi-lo)*(.42*f+.34*g+.24*(1-t))); e=m&((np.floor((X+1+Y*.6+3*np.sin(Y*.23+seed))/9)!=a)|(np.floor((Y+1-X*.35+3*np.sin(X*.19+seed))/8)!=b)); c.put(e&(f>.45),'near',.4)
    k=m&~sh(m,-s,0); c.put(k,'near',rim-1.5); k=m&~sh(m,0,1); c.put(k,'near',np.where((X*7+Y*3)%11<8,rim,rim-2)); k=m&~sh(m,s,0); c.put(k,'near',0); return m
def shore(c,x0,x1,seed=0):
    """A line of light where the water is still."""
    for x in range(int(x0),int(x1)):
        if 0<=x<c.w and np.sin(x*.31+seed)+np.sin(x*.13+seed*2)>-.7: c.dot(x,123,'far',9 if np.sin(x*.31+seed)>.2 else 6)
def throne():
    """The oldest crystals of the cave."""
    c=Canvas(128,124); cluster(c,64,116,[(-1.05,44,4,-14),(1.1,46,4.4,16),(-.78,62,6,-10),(.80,60,5.6,12),(-.46,82,7.6,-7),(.50,86,7.4,8),(-.16,84,9.4,-3),(.20,76,8.6,7),(-.62,38,4.6,-13),(.64,36,4.6,16),(.02,48,6,2)],'near',3.4,14.6)
    stone(c,[(22,124),(28,116),(40,111),(52,113),(64,109),(78,112),(92,110),(104,117),(110,124)]); cluster(c,38,116,[(-.7,14,2,-3),(.6,16,2.2,3),(-.1,22,2.8,0)],'far',2,14); cluster(c,92,116,[(.8,12,2,3),(-.5,14,2,-2),(.2,19,2.6,0)],'far',2,14); shore(c,16,116); return c.p,((62,88,70,54,.20),)
def sleeper():
    """A colossus that the crystal has grown around."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; cluster(c,60,118,[(-.46,56,6,-25),(.60,54,6,27),(-.34,78,7,-24),(.38,74,7,26)],'near',3,12)
    m=prism(c,62,122,0,86,27,'near',3.4,11.5,.4); cx,cy=59,78; h=(((X-cx)/18)**2+((Y-cy)/26)**2<1)&m; b=c.polym([(38,124),(42,106),(52,99),(66,99),(76,106),(80,124)])&m; q=np.hypot((X-cx+6)/24,(Y-cy+12)/36)
    c.shade(b,'near',5.4-(X-40)*.06-(Y-100)*.04); c.shade(h,'near',8.4-q*5.4); c.put(h&~sh(h,1,0),'near',2); c.put((h|b)&~sh(h|b,-1,0),'near',2)
    k=(np.abs(Y-cy+15+((X-cx)/18)**2*3)<2.6)&h; c.put(k,'near',np.where(X<cx,10,6)); c.put(sh(k,0,1)&~k&h,'near',2)
    for z in(-1,1):
        c.path([(cx+z*3,cy-5),(cx+z*8,cy-7),(cx+z*14,cy-4)],'near',10 if z<0 else 7,h); c.path([(cx+z*3,cy-3),(cx+z*8,cy-4),(cx+z*14,cy-1)],'near',2,h); c.path([(cx+z*4,cy+1),(cx+z*8,cy+2.4),(cx+z*13,cy)],'near',1,h); c.path([(cx+z*5,cy),(cx+z*8,cy+1),(cx+z*12,cy-1)],'near',9 if z<0 else 6,h); c.path([(cx+z*6,cy+12),(cx+z*9,cy+18)],'near',3,h)
    c.poly([(cx-2,cy-4),(cx+1,cy-4),(cx+1,cy+11),(cx-4,cy+11)],'near',9); c.poly([(cx+1,cy-4),(cx+3,cy-3),(cx+5,cy+11),(cx+1,cy+11)],'near',4); c.line(cx-4,cy+12,cx+5,cy+12,'near',1); c.path([(cx-7,cy+17),(cx,cy+16),(cx+7,cy+17)],'near',1,h); c.path([(cx-5,cy+19),(cx,cy+20),(cx+5,cy+19)],'near',9,h)
    for x0,y0,x1,y1 in((36,40,48,58),(40,38,50,52),(80,64,86,86),(78,96,86,108),(37,88,41,104)): c.line(x0,y0,x1,y1,'near',14,m)
    stone(c,[(16,124),(22,115),(34,111),(44,117),(58,119),(72,116),(86,112),(100,114),(110,124)]); cluster(c,28,114,[(-.6,14,2,-2),(.4,20,2.6,2)],'far',2,14); shore(c,12,116,1.); return c.p,((60,86,60,50,.16),)
def organ():
    """Six-sided columns of basalt, as steps, with crystals on their heads."""
    c=Canvas(128,124)
    for x,h,w in((20,92,8),(108,96,8),(34,76,9),(94,84,9),(50,58,9),(78,68,9),(64,46,10),(26,106,8),(100,108,8),(42,98,9),(58,86,9),(74,94,9),(88,104,9),(64,108,9)):
        for z,(a,b,l,r) in enumerate(((-1,-.35,1.2,2.4),(-.35,.45,2.6,4.2),(.45,1,3.4,3.4))): m=c.polym([(x+a*w,h+(2.4 if z==0 else 3.6)),(x+b*w,h+(3.6 if z==0 else 2.6 if z==2 else 3.6)),(x+b*w,124),(x+a*w,124)]); c.shade(m,'near',r-(c.Y-h)*(r-l)/50+.5*np.sin(np.floor((c.Y+x)/9)*3.1)); c.put(m&((c.Y+x*3)%17==0),'near',.6)
        t=c.polym([(x-w,h+2),(x-w*.4,h),(x+w*.5,h),(x+w,h+2),(x+w*.45,h+4),(x-w*.35,h+4)]); c.put(t,'near',5); c.line(x-w*.35,h+4,x+w*.45,h+4,'near',6.5); c.line(x-w*.35,h+4,x-w*.35,123,'near',.4); c.line(x+w*.45,h+4,x+w*.45,123,'near',5); c.line(x+w-1,h+3,x+w-1,123,'near',5); c.line(x-w,h+3,x-w,123,'near',0)
    cluster(c,64,48,[(-.6,14,2.4,-3),(.6,20,2.6,3),(-.12,24,3.6,0)],'near',4,14.6); cluster(c,42,100,[(-.5,13,2,-2),(.3,18,2.4,1)],'far',2,14); cluster(c,94,86,[(-.3,16,2.2,-2),(.5,14,2,2)],'near',4,14); cluster(c,22,94,[(-.4,12,1.8,-1),(.3,16,2.2,1)],'far',2,14); shore(c,8,120,2.); return c.p,((64,48,30,26,.14),)
def crossing():
    """Two giants that have grown across each other, a bridge over the water."""
    c=Canvas(128,124); prism(c,112,122,-.92,124,8.4,'near',3,13.4,.2,False); prism(c,14,122,.86,126,9.6,'near',3.4,14.6,.7); 
    cluster(c,14,120,[(-.12,34,4.4,-6),(.3,46,5.4,8),(1.2,30,3.6,8)],'near',3.4,14); cluster(c,108,120,[(.22,30,4,7),(-.2,44,5,-5)],'near',3,13,False)
    stone(c,[(0,124),(3,114),(14,109),(26,113),(36,118),(42,124)]); stone(c,[(88,124),(94,116),(106,111),(118,113),(126,120),(127,124)],1,.6,3.8,6.5,3.); cluster(c,64,123,[(-.7,16,2,-3),(.7,17,2.2,3),(-.15,27,3,0),(.25,20,2.6,3)],'far',2,14); shore(c,0,127,3.); return c.p,((64,76,56,34,.14),)
def geode():
    """A geode as big as a house, broken open."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; cx,cy=62,78; a=np.arctan2(Y-cy,X-cx); r=np.hypot(X-cx,(Y-cy)*1.04)*(1+.03*np.sin(a*7+1)+.02*np.sin(a*13)); stone(c,None,1,.8,4.2,6.5,1.,m=r<47)
    for k,(q,v) in enumerate(((39,8),(37,3),(35,10),(33,5))): c.put(r<q,'near',v)                         # bands of agate
    c.put(r<31.6,'near',1); g=r<31; c.shade(g,'near',12.5-r*.30)
    for k in range(26):
        b=k*2*np.pi/26+.08*np.sin(k*3); l=13+7*abs(np.sin(k*2.3)); prism(c,cx+np.cos(b)*33,cy+np.sin(b)*32,b-np.pi/2,l,2.6+.8*np.sin(k*1.7),'near',3,14.6,k,np.cos(b)<.2,1,.1,g)
    c.shade(c.ellm(cx,cy,9,8),'near',18-np.hypot(X-cx,Y-cy)*.6); 
    stone(c,[(6,124),(14,114),(30,111),(44,118),(64,121),(84,117),(98,112),(112,116),(122,124)],1,.6,3.8,6.5,2.); cluster(c,104,116,[(-.4,16,2.2,-2),(.5,20,2.6,2)],'far',2,14); cluster(c,20,116,[(-.5,14,2,-2),(.3,18,2.4,2)],'far',2,14); shore(c,2,126,4.); return c.p,((62,86,64,48,.26),)
def gate():
    """A gate of the drowned city, that crystals have burst."""
    c=Canvas(128,124); X,Y=c.X,c.Y
    def block(x0,y0,x1,y1,v,h=9,w=14):
        m=(X>=x0)&(X<x1)&(Y>=y0)&(Y<y1); row=np.floor((Y-y0)/h); col=np.floor((X-x0+(row%2)*w/2)/w); c.shade(m,'near',v+.8*np.sin(row*4.7+col*7.1)+(X-x0)/(x1-x0)*1.2); j=m&(((Y-y0)%h<1)|((X-x0+np.floor((row%2)*w/2))%w<1)); c.put(j,'near',.4); k=m&((Y-y0)%h==1)&((X*3+row*17)%23<14); c.put(k,'near',v+2.4); c.put(m&(X==x1-1),'near',6.5); c.put(m&(Y==y0),'near',6.5)
    block(22,60,42,124,2.); block(84,60,104,124,2.4); block(14,50,112,60,2.6,10,18); block(20,42,106,50,2.2,8,20); m=c.polym([(24,42),(63,30),(102,42)]); c.shade(m,'near',2.6+(X-24)*.02); c.path([(24,41),(63,30),(102,41)],'near',7); c.path([(32,41),(63,33),(94,41)],'near',1)
    e=c.ellm(63,37,7,4); c.put(e,'near',1); c.put(c.ellm(63,37,4,3),'far',13); c.put(c.ellm(63,37,1.2,2.4),'near',0)
    for x in(26,31,36,88,93,98): c.line(x,64,x,120,'near',.6); c.line(x+1,64,x+1,120,'near',5)
    d=(X>=42)&(X<84)&(Y>=60); c.shade(d,'far',1+np.clip((Y-64)/60,0,1)*5+np.clip(1-np.abs(X-63)/20,0,1)*3)
    cluster(c,62,124,[(-.6,34,4,-8),(.6,36,4,9),(-.25,50,5.4,-4),(.22,56,5.8,5)],'far',2,14.6); cluster(c,100,60,[(-.5,20,2.8,-4),(.7,18,2.6,3),(.1,30,3.8,0)],'near',4,14.4); cluster(c,24,118,[(-.8,20,2.8,-3),(-.3,30,3.8,0),(.4,18,2.6,4)],'near',4,14.4); shore(c,8,118,5.); return c.p,((62,92,40,40,.2),)
def splitter():
    """The crystal in the shaft of day. It breaks the light into its colors."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5
    for k,(ram,v) in enumerate((('crimson',8),('gold',7),('green',5),('blue',5),('violet',7))):
        a=.10+k*.115; d=(Y-62)-(X-62)*np.tan(a); w=1.3+(X-62)*.050; m=(np.abs(d)<w)&(X>62)&(X<127); f=(1-(X-62)/70)*1.7-np.abs(d)/w*.25; c.put(m&(f+bayer(m.shape)*1.1>.42),ram,v); c.put(m&(f+bayer(m.shape)*1.1>.95),ram,v+2)
    cluster(c,60,118,[(-.7,34,4.4,-9),(.72,32,4.2,10),(-.38,48,5.4,-7),(.40,44,5.2,8)],'near',3,12); prism(c,60,120,0,84,11,'near',4,15,.3); stone(c,[(30,124),(36,117),(46,112),(58,115),(72,112),(84,117),(92,124)]); shore(c,24,98,6.); return c.p,()
def bearer():
    """A colossus on its knees in the light, that lifts a crystal to the day."""
    c=Canvas(128,124); cx=61; b=np.zeros((124,128),bool)
    for q in([(cx-19,84),(cx-11,77),(cx+11,77),(cx+19,84),(cx+14,100),(cx+13,112),(cx-13,112),(cx-14,100)],[(cx-15,108),(cx+15,108),(cx+30,117),(cx+32,124),(cx-32,124),(cx-30,117)]): b|=c.polym(q)
    b|=c.ellm(cx,68,7,8.6)|c.polym([(cx-5,73),(cx+5,73),(cx+7,79),(cx-7,79)])|c.polym([(cx-8,64),(cx,57),(cx+8,64),(cx+7,67),(cx-7,67)])
    for z in(-1,1): b|=c.limb([(cx+z*16,84),(cx+z*24,66),(cx+z*11,48)],[5.6,5,3.8])[0]
    prism(c,cx,48,0,23,7,'far',3,15,.2); cluster(c,cx,47,[(-.6,16,2.6,-4),(.6,16,2.6,4)],'far',3,14); b|=c.polym([(cx-14,47),(cx+14,47),(cx+9,53),(cx-9,53)])
    c.put(grown(b),'near',0); c.put(b,'near',1); e=b&~sh(b,0,1); c.put(e,'near',8); e=b&~(sh(b,1,0)&sh(b,-1,0)); c.put(e,'near',6); i=b&sh(e,1,0)&~e; c.put(i|(b&sh(e,-1,0)&~e),'near',3)
    c.path([(cx-9,86),(cx,90),(cx+9,86)],'near',4); c.path([(cx,90),(cx,104)],'near',3); c.path([(cx-20,118),(cx-8,112),(cx,115),(cx+8,112),(cx+20,118)],'near',4); c.path([(cx-6,67),(cx+6,67)],'near',4); shore(c,20,104,7.); return c.p,((61,42,30,18,.16),)
def stones():
    """Stepping stones and young crystals at both sides of the light."""
    c=Canvas(128,124); cluster(c,20,118,[(-.6,20,3,-4),(.75,26,3.2,5),(-.3,38,4.4,-2),(.24,44,5,2)],'near',3.4,14.6); cluster(c,106,118,[(-.7,26,3.2,-4),(.6,20,3,4),(-.2,46,5,-1),(.3,34,4.2,3)],'near',3.4,14.6,False)
    stone(c,[(2,124),(6,116),(18,112),(28,117),(33,124)]); stone(c,[(96,124),(101,116),(112,113),(122,117),(127,124)],-1,.6,3.8,6.5,2.); 
    for x,w,y in((44,7,120),(62,9,119.4),(82,6,120.4)): stone(c,[(x-w,124),(x-w*.8,y),(x,y-1.6),(x+w*.8,y),(x+w,124)],1,1,4,8,x)
    shore(c,0,127,8.); return c.p,()
def chandelier():
    """Crystals that hang from the roof like a lamp, and a drop that falls."""
    c=Canvas(128,124); pi=np.pi; stone(c,[(30,12),(98,12),(92,20),(80,26),(66,23),(50,27),(38,20)],-1)
    cluster(c,64,20,[(pi+.95,34,3.6,-16),(pi-.95,34,3.6,16),(pi+.66,46,4.6,-12),(pi-.66,44,4.6,12),(pi+.36,60,6,-8),(pi-.38,56,5.8,8),(pi+.12,63,7.4,-3),(pi-.14,54,6.6,5),(pi+.5,26,3.4,-10),(pi-.46,24,3.4,11)],'near',3.4,14.6,False,glow=.1); cluster(c,64,24,[(pi+.7,16,2.2,-10),(pi-.7,16,2.2,12),(pi,24,3,2)],'far',2,14,False)
    c.dot(56,100,'far',14); c.dot(56,101,'far',15); c.dot(56,102,'far',12)
    for x0,x1,y in((46,66,122),(50,62,120),(40,72,123)): c.line(x0,y,x1,y,'far',11); c.line(x0+5,y,x1-5,y,'near',0) if y<123 else 0
    return c.p,((62,46,56,30,.18),)
def ammonite():
    """A creature of the old sea in the rock, whose chambers have turned into crystal."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; stone(c,[(6,124),(10,96),(20,66),(40,44),(66,36),(92,46),(112,70),(118,98),(122,124)],-1,.6,3.,5.5,5.); cx,cy=68,84; d=np.hypot(X-cx,Y-cy); a=np.arctan2(Y-cy,X-cx); g=.205
    n=np.log(np.maximum(d,.5)/29)/(2*np.pi*g); k=n-a/(2*np.pi); w=k-np.floor(k); turn_=np.floor(k)                                 # w: 0 at the inner edge of a coil, 1 at the outer
    m=(turn_<0)&(d>2.4); th=(turn_*2*np.pi+a); rib=.5+.5*np.sin(th*11+w*1.6); v=2.2+7.4*np.sin(np.clip(w,0,1)*np.pi)**.8*(.55+.45*rib)-(X-cx)*.045-(Y-cy)*.03; c.shade(m,'near',v); c.put(m&((w<.07)|(w>.95)),'near',0)
    s=m&(np.sin(th*11+w*1.6)<-.86)&(w>.1)&(w<.92); c.put(s,'far',np.where(w>.5,12,9)); c.put(d<3,'far',14); z=m&(w>.80)&(w<.88)&(rib>.4); c.put(z,'near',12)
    cluster(c,102,112,[(-.6,18,2.4,-3),(.6,20,2.6,3),(0,30,3.6,0)],'far',2,14,False); cluster(c,20,116,[(-.4,20,2.6,-2),(.4,16,2.2,3)],'near',4,14,False); shore(c,2,126,9.); return c.p,()
def spring():
    """Water that falls from a gap in the rock, thin as glass."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; stone(c,[(30,46),(44,38),(66,36),(86,40),(98,50),(92,58),(78,55),(64,60),(48,55),(38,58)],-1,.6,3.8,6.5,6.); 
    for x,w,y0,y1 in((56,5,42,104),(72,2.6,44,124),(47,1.8,48,124)): q=(X-x-np.sin(Y*.06+x)*.6)/w; m=(np.abs(q)<1)&(Y>y0)&(Y<y1); c.shade(m,'far',12.6-np.abs(q)*4.6+2.6*(np.sin(np.floor(X-x)*2.3+x)*np.sin(Y*.13+np.floor(X)*1.7)>.2)-1.4)
    stone(c,[(24,124),(30,112),(42,105),(58,103),(74,107),(88,113),(96,124)],-1,.6,3.8,6.5,7.)
    for x,w,y0 in((38,3,107),(52,5,104),(66,4,106),(82,2.6,112)): q=(X-x-(Y-y0)*(x-56)*.012)/w; m=(np.abs(q)<1)&(Y>y0); c.shade(m,'far',11-np.abs(q)*4+2*(np.sin(np.floor(X)*2.1)>.3))
    for x in range(44,70): 
        h=int(3+2.4*np.sin(x*.9)*np.sin(x*.4)); c.line(x,104-h,x,104,'far',13 if x%3 else 9)
    cluster(c,98,52,[(-2.6,14,2,0),(2.5,16,2.4,0),(3.1,22,3,0)],'near',4,14,False); cluster(c,104,122,[(-.6,20,2.6,-3),(.5,22,2.8,3),(-.1,34,4,0)],'near',4,14.4,False); shore(c,18,120,10.); return c.p,((56,104,40,26,.18),)
SET=[[throne,organ,sleeper],[crossing,gate,geode],[splitter,stones,bearer],[chandelier,spring,ammonite]]
