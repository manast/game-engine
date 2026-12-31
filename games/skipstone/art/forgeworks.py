"""What stands in the hall of the forge: crucible, anvil, wheel, bell and unfinished colossi,
in the 16 steps of one ramp. y=124 is the lava. The light comes from below and from the
furnace, which is to the right (s=1) or to the left (s=-1).
"""
from wrecks import *
def sh(m,dx,dy): return np.roll(np.roll(m,dx,1),dy,0)
def part(c,m,v,s=1,rim=12,ram='near',dark=1):
    """A piece of iron: shaded, black where the light does not come, with a hot rim below and toward the furnace."""
    v=np.broadcast_to(np.asarray(v,float),m.shape); c.shade(m,ram,v); t=m&~(sh(m,0,1)&sh(m,s,0)); c.put(t,ram,np.minimum(v,dark)); r=m&~sh(m,-s,0); c.put(r,ram,np.maximum(v,rim-3)); b=m&~sh(m,0,-1); c.put(b,ram,np.maximum(v,rim)); return m
def up(c,y0,y1,lo,hi,p=1.4): return lo+(hi-lo)*np.clip((c.Y-y0)/(y1-y0),0,1)**p
def bar(c,p,r,s=1,lo=1.5,hi=7,rim=11):
    m,u=c.limb(p,r); return part(c,m,lo+(hi-lo)*np.clip((u+1)/2,0,1)**1.6,s,rim)
def melt(c,p,r,seed=0,ram='fire2',hi=13.6):
    """A stream of molten bronze."""
    m,u=c.limb(p,[q+1 for q in r]); c.put(m&(c.p>0),'near',1); m,u=c.limb(p,r); c.shade(m,ram,hi-.5-np.abs(u)**1.5*4.5-2*(np.sin(c.X*2.1+c.Y*.23+seed)>.6)); return m
def stones(c,m,v,s=1,h=8,w=13,ram='near'):
    """Masonry with joints, over a shade."""
    v=np.broadcast_to(np.asarray(v,float),m.shape); row=np.floor((124-c.Y)/h); col=np.floor((c.X+(row%2)*w/2)/w); part(c,m,v+np.sin(row*5.3+col*8.1)*.9,s,10,ram)
    j=m&(((124-c.Y)%h<1)|((c.X+np.floor((row%2)*w/2))%w<1)); c.put(j,ram,np.clip(v-3,0,15)); q=m&((124-c.Y)%h==1)&((c.X*3+row*17)%23<15); c.put(q,ram,v+2)
def slag(c,F,s=1):
    for p,a,b in F: part(c,c.polym(p),up(c,min(q[1] for q in p),124,a,b)+1.2*(np.sin(c.Y*.9+c.X*.35+np.sin(c.X*.3)*2)>.5),s,9)
def surf(c,x0,x1,seed=0):
    """Where the lava licks at things."""
    for x in range(int(x0),int(x1)):
        if 0<=x<c.w:
            h=int(round(1.6+.9*(np.sin(x*.5+seed)+np.sin(x*.21+seed*2))))
            for k in range(h): c.dot(x,123-k,'fire2',(14,11,8,6)[min(k,3)]-(x*7+k)%2)
def crucible():
    """A crucible on its pier: the fall fills it, and it runs over."""
    c=Canvas(128,124); m=c.polym([(50,90),(84,90),(88,124),(46,124)]); stones(c,m,up(c,90,124,2,8))
    part(c,c.polym([(42,87),(92,87),(88,94),(46,94)]),4)
    bar(c,[(24,66),(24,92),(44,92)],[2.2,2.4,2.4]); bar(c,[(110,66),(110,92),(88,92)],[2.2,2.4,2.4])
    m=c.polym([(30,52),(104,52),(100,72),(90,88),(44,88),(34,72)]); u=np.clip((c.X-30)/74,0,1); v=2.2+5*np.clip(u-.35,0,1)**1.2*1.3+up(c,56,88,0,4.4); part(c,m,v)
    for y in(60,74): h=m&(np.abs(c.Y-y-2.5*np.sin(np.clip(u,0,1)*np.pi))<2.2); part(c,h,v+1.6,1,11)
    for x in range(36,102,9): y=60+2.5*np.sin((x-30)/74*np.pi); c.put(c.ellm(x,y,1.3,1.3)&m,'near',11); c.dot(x,int(y)-1,'near',4)
    for x in(26,108): part(c,c.ellm(x,66,6,6),6); c.put(c.ellm(x,66,2.2,2.2),'near',1)
    part(c,c.ellm(67,52,40,5.4),5); c.put(c.ellm(67,51.6,36,3.6),'near',1); p=c.ellm(67,52,35,3); c.shade(p,'fire2',14.6-np.abs(c.X-67)*.12); part(c,c.polym([(22,48),(34,49),(36,57),(26,55)]),7)
    melt(c,[(38,52),(25,53),(22,62),(21,90),(21,124)],[2.2,2.8,2.6,2.2,3.2],1.); surf(c,12,32,1.); surf(c,42,94,2.); return c.p,((21,124,30,26,.30),(67,48,46,20,.16))
def chimneys():
    """Smelters along the far shore, in the glow."""
    c=Canvas(128,124)
    for x,w,y in((8,9,72),(27,6,86),(92,8,72),(110,10,80)):
        m=c.polym([(x-w*.7,y),(x+w*.7,y),(x+w,124),(x-w,124)]); part(c,m,up(c,y,124,3,8.5),1,10,'far',2); part(c,(np.abs(c.X+.5-x)<w*.9)&(np.abs(c.Y-y)<2),6,1,11,'far')
        for q in range(y+9,118,11): c.put((np.abs(c.X+.5-x)<w)&(c.Y==q)&m,'far',2)
        for k in range(2): z=c.ellm(x,y+16+k*20,1.7,3); c.put(z&m,'fire2',11)
    m=c.polym([(0,106),(46,102),(48,124),(0,124)])|c.polym([(86,104),(128,108),(128,124),(84,124)]); part(c,m,up(c,102,124,4,8),1,10,'far',2)
    for x in(4,14,24,34,96,104,118): c.put(c.ellm(x,113,2.2,4)&m,'fire2',9); c.put(((np.abs(c.X+.5-x)<2.4)&(c.Y>=113)&(c.Y<118))&m,'fire2',10)
    slag(c,[([(30,124),(36,117),(44,114),(50,119),(54,124)],2,6),([(84,124),(90,116),(100,112),(108,118),(113,124)],2,6)]); surf(c,26,56,3.); surf(c,80,116,4.); return c.p,()
def mask():
    """The head of a colossus that never left the forge. The fall breaks on its crown."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; cx=67
    m=c.polym([(33,124),(31,104),(33,84),(39,69),(50,59),(67,55),(84,59),(95,69),(101,84),(103,104),(101,124)]); u=(X-cx)/36; v=up(c,55,122,1.6,7.4)+np.clip(u,0,1)*2.6-np.clip(-u-.3,0,1)*1.6; part(c,m,v)
    for k in range(7):                                                                                        # curls at both sides
        for z in(-1,1):
            for q in range(2): x,y=cx+z*(33-q*6-(k==0)*5),76+k*7.4+q*2; part(c,c.ellm(x,y,4,3.9),2.6+k*.75+(z>0)*1.6,1,10+(z>0)); c.put(c.ellm(x,y,1.2,1.2),'near',1)
    f=c.ellm(cx,96,23,34)&m; vf=up(c,72,124,2.6,8.6)+np.clip(X-cx,0,24)*.10-np.clip(cx-X-8,0,24)*.10; c.shade(f,'near',vf); c.put(f&~sh(f,1,0),'near',1); c.put(f&~sh(f,-1,0),'near',2)
    band=m&(np.abs(Y-73+((X-cx)/40)**2*-5)<4.4); part(c,band,up(c,68,78,3,8),1,12)
    for x in range(cx-28,cx+30,8): z=c.ellm(x,73+((x-cx)/40)**2*5,2,2); c.put(z,'gold',6 if x>cx else 4)
    for z in(-1,1):
        q=lambda a,b:(cx+z*a,b)
        e=c.polym([q(3,87),q(8,84.6),q(17,85.6),q(21,90),q(16,95),q(7,95),q(3,92)]); c.put(e,'near',1); w=c.polym([q(6,91),q(11,88.6),q(17,90),q(12,93.4)]); c.put(w,'fire2',13); c.put(c.ellm(cx+z*11.4,91,1.4,2.4),'fire2',15)
        b=c.polym([q(2,86),q(8,82),q(17,82.6),q(23,87),q(17,85.4),q(8,85.4),q(3,88.4)]); part(c,b,6 if z>0 else 4.6,1,12)
        ck=c.ellm(cx+z*13,108,9,8)&f; c.shade(ck,'near',np.clip(vf+2.6-np.hypot((X-cx-z*13)/9,(Y-111)/8)*2.6,vf,14)); c.path([q(6,103),q(9,109),q(9,115)],'near',3)
    n=c.polym([(cx-3,86),(cx+3,86),(cx+4,98),(cx+7,106),(cx+4,109),(cx-4,109),(cx-7,106),(cx-4,98)]); part(c,n,np.where(X>cx,8.6,4.4)+up(c,86,108,0,2),1,13); c.put(c.ellm(cx-3.4,107.4,1.6,1.1)|c.ellm(cx+3.6,107.4,1.6,1.1),'near',1)
    l=c.polym([(cx-12,118),(cx-5,114),(cx,115.4),(cx+5,114),(cx+12,118),(cx+5,122.6),(cx-5,122.6)]); part(c,l,8,1,12); c.poly([(cx-9,118),(cx,117),(cx+9,118),(cx,120)],'fire2',12)
    c.path([(88,62),(84,69),(87,78),(82,84)],'near',0); c.path([(44,100),(48,106),(45,114)],'near',0)
    m=c.ellm(cx,57,15,4.4); c.shade(m,'fire2',14.5-np.abs(X-cx)*.18)
    for p,r in(([(56,58),(50,66),(48,78),(46,86)],[2.6,1.8,1.6,1.2]),([(70,59),(71,70),(69,82),(70,92)],[2.4,1.6,1.4,.8]),([(79,59),(90,68),(95,82),(94,100),(96,122)],[2.6,2.,1.8,1.6,2.])): melt(c,p,r,p[0][0])
    surf(c,26,108,5.); return c.p,((67,56,34,22,.20),)
def anvil():
    """The anvil of the giants. The bronze splashes on it."""
    c=Canvas(128,124); m=c.polym([(30,110),(100,110),(106,124),(24,124)]); stones(c,m,up(c,108,124,3,8),1,7,15)
    m=c.polym([(38,111),(42,104),(50,100),(52,90),(44,84),(90,84),(84,90),(86,100),(95,104),(99,111)]); part(c,m,up(c,84,111,2,7.4)+np.clip((c.X-70)*.09,-1,3))
    m=c.polym([(8,76),(24,73),(38,70),(112,70),(112,82),(100,86),(44,86),(30,83)]); v=up(c,70,86,2.4,7.6)+np.clip((c.X-64)*.05,-1.4,2.6); part(c,m,v); c.path([(10,75),(38,70),(111,70)],'near',9); c.path([(38,72),(110,72)],'near',5)
    c.put((np.abs(c.X-40)<1)&(c.Y>71)&(c.Y<85),'near',1); part(c,(c.X>97)&(c.X<104)&(c.Y>=70)&(c.Y<74),1)
    # the hammer leans at the side
    bar(c,[(100,112),(118,52)],[2.6,2.],1,2,8); m=c.polym([(104,42),(127,49),(123,64),(100,57)]); part(c,m,up(c,42,64,2.4,8)); c.path([(108,44),(104,58)],'near',9,m); c.path([(120,48),(116,61)],'near',9,m); 
    p=c.ellm(68,70,17,3.2); c.shade(p,'fire2',15-np.abs(c.X-68)*.2)
    for a,b,h in((-19,3,8),(-12,5,13),(13,4,12),(21,3,7),(-26,2,4),(27,2,5)): c.dot(68+a,69-h,'fire2',14); c.dot(68+a+(a>0)*2-1,70-h,'fire2',11); c.line(68+a*.6,69,68+a*.8,69-h*.6,'fire2',13)
    melt(c,[(54,71),(51,76),(52,86),(47,92),(46,108),(44,124)],[2.2,2,1.4,1.5,1.4,2.],2.); melt(c,[(80,71),(82,78),(81,88),(87,97),(92,106),(96,124)],[2,1.8,1.4,1.4,1.6,1.8],3.)
    surf(c,18,112,6.); return c.p,((68,70,40,26,.24),)
def aqueduct():
    """A channel of bronze on arches, far away; the fall feeds it."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; u=(X-8)%28-14; on=(X>4)&(X<124); m=on&(Y>78)&~((np.hypot(u,np.minimum(Y-102,0)*.9)<10.5)&(Y>86)&(X>8)&(X<120)); stones(c,m,up(c,78,124,3,9),1,7,11,'far'); r=(np.abs(np.hypot(u,np.minimum(Y-102,0)*.9)-11.5)<1.2)&(Y<106)&m; c.put(r,'far',10)
    k=(X>2)&(X<126)&(Y>75)&(Y<80); part(c,k,6,1,11,'far'); c.put((X>4)&(X<124)&(np.abs(Y-75)<1.2),'fire2',np.where(np.sin(X*.7)>.2,14,12))
    for x in(22,103): melt(c,[(x,79),(x+.5,100),(x,124)],[1.3,1.1,1.8],x)
    slag(c,[([(0,124),(4,117),(14,114),(22,119),(28,124)],2,6)]); surf(c,0,32,7.); surf(c,96,112,8.); surf(c,56,80,8.); return c.p,((68,75,30,18,.2),)
def hand():
    """The hand of a colossus, cast up to the wrist. It holds the bronze that falls into it."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5
    def finger(p,r,k=0):
        m,u=c.limb(p,[q+1.2 for q in r]); c.put(m,'near',0); m,u=c.limb(p,r); v=np.interp(u,[-1,-.2,.5,1],[1.5,3.2,6.4,9.6])+up(c,40,110,0,2)+k; part(c,m,v,1,11)
        for (a,b),q in list(zip(p,r))[1:-1]: z=m&(np.abs(Y-b-(X-a)*.15)<.8); c.put(z,'near',1); z=m&(np.abs(Y-b-1.4-(X-a)*.15)<.6); c.put(z,'near',9)
    finger([(86,88),(93,68),(90,54),(84,47)],[6,5.6,5,3.6]); finger([(74,82),(79,56),(76,42),(70,36)],[6.6,6,5.4,4])          # behind the bowl
    p=c.ellm(66,82,25,8); c.put(p,'near',1); c.shade(c.ellm(66,83,22,6),'fire2',15-np.abs(X-67)*.16)
    m=c.polym([(44,124),(47,108),(40,96),(39,83),(48,88),(66,91),(84,88),(94,80),(96,92),(88,104),(86,124)]); v=up(c,82,124,3,8.4)+np.clip((X-66)*.13,-2,4); part(c,m,v,1,11); c.path([(46,98),(60,104),(80,99),(90,90)],'near',2); c.path([(47,99),(60,105),(80,100),(90,91)],'near',10); c.path([(54,92),(58,98),(56,108)],'near',2)
    m=c.polym([(42,112),(88,112),(90,120),(40,120)]); part(c,m,6+(X-64)*.06,1,12); 
    for x in range(46,88,7): c.put(c.ellm(x,116,1.8,1.8),'gold',4 if x<64 else 6)
    finger([(44,96),(33,76),(33,60),(39,50)],[6.4,6,5.4,4],-.6); finger([(52,92),(47,72),(50,58),(56,51)],[6.6,6,5.2,3.8],0); finger([(92,98),(106,88),(111,76),(108,66)],[6.6,6,5.2,3.8],.6)
    melt(c,[(66,89),(67,98),(65,110),(66,124)],[2.2,1.6,1.4,2.],1.); melt(c,[(79,88),(80,96),(79,104)],[1.6,1.2,.7],2.); surf(c,36,96,9.); return c.p,((66,82,40,26,.22),)
def smith():
    """The founder's first work, black before the furnace: a colossus with its hammer."""
    c=Canvas(128,124); cx=66
    def dark(p=None,m=None): 
        m=c.polym(p) if m is None else m; c.put(m,'near',0); return m
    b=dark([(cx-23,72),(cx-14,64),(cx+14,64),(cx+23,72),(cx+21,88),(cx+15,102),(cx+18,124),(cx-18,124),(cx-15,102),(cx-21,88)]); b|=dark(m=c.ellm(cx-1,54,8.4,10)); b|=dark([(cx-6,58),(cx+6,58),(cx+9,67),(cx-9,67)]); b|=dark([(cx-10,48),(cx,41),(cx+9,48),(cx+8,51),(cx-10,51)])
    for p,r in(([(cx-20,74),(cx-31,90),(cx-28,106)],[7.4,6,5]),([(cx+20,73),(cx+35,64),(cx+37,44)],[7.4,6,4.8])): b|=dark(m=c.limb(p,r)[0])
    b|=dark(m=c.limb([(cx+27,58),(cx+48,26)],[1.8,1.8])[0]); b|=dark([(cx+36,16),(cx+57,28),(cx+50,39),(cx+29,27)]); b|=dark(m=c.ellm(cx-28,109,5.4,5))
    e=b&~(sh(b,1,0)&sh(b,-1,0)); c.put(e,'near',10); e=b&~sh(b,0,1); c.put(e,'near',np.where(np.abs(c.X-cx)<30,13,9)); i=b&~e&(sh(e,1,0)|sh(e,-1,0)); c.put(i,'near',3)
    for z in(-1,1): c.path([(cx+z*12,78),(cx+z*5,84),(cx,85)],'near',3); c.path([(cx+z*8,96),(cx+z*7,108)],'near',2)
    m=b&(np.abs(c.Y-103)<2.4)&(np.abs(c.X-cx)<17); c.put(m,'near',4); c.put(c.ellm(cx,103,3.4,3.4),'near',9); c.dot(cx-4,54,'fire2',14); c.dot(cx-3,54,'fire2',14); c.dot(cx+2,54,'fire2',14); c.dot(cx+3,54,'fire2',14); surf(c,cx-28,cx+30,3.); return c.p,()
def hanging():
    """A cast bell and a hook on chains, beside the light."""
    c=Canvas(128,124)
    def chain(x,y): 
        for y0 in range(11,y,7): m=c.ellm(x,y0+2.5,2.6,3.6)&~c.ellm(x,y0+2.5,1.1,2.2); part(c,m,3,1,8); c.line(x,y0+5,x,y0+8,'near',6)
    chain(20,40); chain(112,66); m,f=c.span([(0,84),(5,78),(9,56),(14,46),(20,43),(26,46),(31,56),(35,78),(40,84)],[(0,88),(20,91),(40,88)]); u=np.clip(c.X/40,0,1); v=1.6+7*u**1.5+up(c,46,90,0,3); part(c,m,v,1,13)
    for y in(56,60,79): h=m&(np.abs(c.Y-y-np.sin(u*np.pi)*2)<.9); c.put(h,'near',v+3); c.put(sh(h,0,1)&m,'near',1)
    c.put(c.ellm(20,68,5,5)&m,'near',v+2); c.put(c.ellm(20,68,3,3),'near',2); part(c,c.ellm(20,92,4,4),8); m=c.limb([(112,68),(112,76),(118,82),(114,90),(106,88),(104,83)],[2,2.4,2.8,2.8,2.2,.8])[0]; part(c,m,4,-1,10); 
    slag(c,[([(94,124),(99,116),(108,112),(117,117),(123,124)],2,6)],-1); surf(c,90,126,4.); return c.p,()
def crane():
    """A crane on a rock, with a ladle at its rope."""
    c=Canvas(128,124); slag(c,[([(92,124),(96,112),(106,106),(118,110),(125,124)],2,6)],-1); bar(c,[(108,110),(106,62)],[3,2.2],-1); bar(c,[(112,72),(76,48)],[2.,1.5],-1); bar(c,[(107,84),(92,60)],[1.6,1.4],-1); rope(c,106,60,78,48,i=5); rope(c,106,60,120,108,i=3)
    c.put(c.ellm(77,48,3,3),'near',2); c.put(c.ellm(77,48,1.4,1.4),'near',10); rope(c,77,50,77,84,i=5); c.path([(70,92),(77,84),(84,92)],'near',6); m=c.polym([(68,92),(86,92),(83,104),(71,104)]); part(c,m,3+(86-c.X)*.2,-1,12); c.put(c.ellm(77,92,8,1.8),'fire2',14)
    for x,y in((100,52),(106,56)): pass
    part(c,c.polym([(100,58),(112,58),(114,68),(100,68)]),3,-1,10); c.put((c.X>=103)&(c.X<107)&(c.Y>=61)&(c.Y<65),'fire2',13); surf(c,88,128,5.); return c.p,()
def wheel():
    """A wheel with buckets that the fall turns."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; cx,cy=62,88; d=np.hypot(X-cx,Y-cy); a=np.arctan2(Y-cy,X-cx)
    for k in range(8): t=k*np.pi/4+.2; bar(c,[(cx+np.cos(t)*8,cy+np.sin(t)*8),(cx+np.cos(t)*36,cy+np.sin(t)*36)],[2.4,1.8],-1)
    k=a/(2*np.pi)*20; m=(d<41+3.6*(np.abs(k%1-.5)<.27))&(d>34); v=3.4+3.4*np.sin(a)*(Y>cy)+2.2*np.clip(-(X-cx)/40,-.5,1); part(c,m,v,-1,11); j=m&(np.abs(d-37.6)<.8); c.put(j,'near',1); j=m&(np.abs(d-36.4)<.6); c.put(j,'near',9)
    for q in range(20): t=(q+.0)*np.pi/10; c.put(c.ellm(cx+np.cos(t)*39.6,cy+np.sin(t)*39.6,1,1),'near',11)
    m=(np.abs(d-20)<2); part(c,m,v,-1,10); part(c,d<9,v+1,-1,12); c.put(d<4,'near',1); c.put(d<2,'near',9)
    slag(c,[([(94,124),(100,112),(110,106),(120,111),(127,124)],2,6)],-1); part(c,c.polym([(100,66),(116,66),(118,112),(98,112)]),up(c,66,112,2,6),-1,10)
    for y in(74,90): c.put(c.ellm(108,y,2.4,3.6),'fire2',12)
    bar(c,[(62,88),(108,88)],[3,3],-1,3,8); melt(c,[(68,44),(73,46),(84,56),(94,66)],[2.4,2,1.4,.6],3.); surf(c,20,128,6.); return c.p,((68,46,26,20,.2),)
def bell():
    """A bell as high as a house, cracked when it was cast."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; m,f=c.span([(18,120),(24,110),(32,84),(40,66),(52,57),(68,54),(84,57),(96,66),(104,84),(112,110),(118,120)],[(18,124),(118,124)]); u=np.clip((X-18)/100,0,1); v=8.6-7.4*u**.8+up(c,56,122,-1,3.4)+.6*np.sin(u*40)*(np.abs(u-.4)<.3); part(c,m,v,-1,12)
    for y,w in((70,1.2),(74,.8),(106,1.4),(111,.9)): h=m&(np.abs(Y-y-np.sin(u*np.pi)*3)<w); c.put(h,'near',v+3); c.put(sh(h,0,1)&m,'near',np.clip(v-4,0,9))
    for k in range(6):                                                                                        # a frieze of small colossi
        x=36+k*12.6; w=v+2.6; z=(c.ellm(x,84,2.6,3)|c.polym([(x-5,98),(x-4,90),(x-1,87.6),(x+1,87.6),(x+4,90),(x+5,98)]))&m; c.put(z,'near',w); c.put(sh(z,1,1)&~z&m,'near',np.clip(v-4,0,9))
    k=[(76,56),(72,66),(79,74),(73,84),(80,94),(75,104),(82,112),(79,124)]; 
    for (x0,y0),(x1,y1) in zip(k,k[1:]): g=c.limb([(x0,y0),(x1,y1)],[2.4,2.4])[0]&m; c.put(g,'near',10)
    melt(c,k,[1.6,1.2,1.5,1.1,1.4,1.2,1.7,2.4],1.)
    part(c,c.ellm(68,51,9,6)&~c.ellm(68,51,4.4,3),6,-1,12); m=c.ellm(68,56,17,3.4); c.shade(m,'fire2',15-np.abs(X-68)*.2); melt(c,[(54,57),(42,67),(35,84),(30,102),(22,122)],[2.4,1.8,1.6,1.6,2.2],2.); melt(c,[(83,57),(95,67),(100,80)],[2,1.6,.8],4.)
    surf(c,12,124,7.); return c.p,((68,56,34,20,.2),)
def waiting():
    """Unfinished colossi that wait in the glow, one behind the other."""
    c=Canvas(128,124)
    for x,y,k,d in((104,86,.62,0),(28,74,.92,1)):
        P=lambda q:[(x+a*k,y+b*k) for a,b in q]; h=up(c,y,124,3.4-d*.6,8.6-d*.7)
        b=c.polym(P([(-23,24),(-14,16),(14,16),(23,24),(21,40),(15,54),(17,90),(-17,90),(-15,54),(-21,40)]))|c.polym(P([(-6,8),(6,8),(10,19),(-10,19)]))|c.polym(P([(-9,2),(0,-7),(9,2),(8,6),(-9,6)]))|c.ellm(x,y+6*k,8*k,9.6*k)
        for z in(-1,1): b|=c.limb(P([(z*20,26),(z*27,42),(z*24,62)]),[7*k,5.6*k,4.6*k])[0]
        part(c,b,h,-1,10,'far',2)
        for z in(-1,1): c.path(P([(z*16,30),(z*14,46),(z*15,62)]),'far',2); c.put(c.ellm(x+z*3.4*k,y+6*k,1.6*k,.9*k),'fire2',11)
        c.path(P([(-12,32),(-5,37),(0,38),(5,37),(12,32)]),'far',2); c.path(P([(0,38),(0,54)]),'far',2); c.path(P([(-9,2),(9,2)]),'far',2); c.path(P([(-14,56),(14,56)]),'far',min(9-d,8))
    slag(c,[([(78,124),(84,117),(92,115),(98,120),(102,124)],2,6)],-1); surf(c,0,30,1.); surf(c,24,54,2.); surf(c,74,116,3.); return c.p,()
SET=[[crucible,chimneys,mask],[anvil,aqueduct,hand],[smith,hanging,crane],[wheel,waiting,bell]]
