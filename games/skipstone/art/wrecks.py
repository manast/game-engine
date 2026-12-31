"""Wrecks and rocks, drawn by hand in the 16 steps of one ramp. y=124 is the water line."""
import scenery as S, pixels as px; from pixels import *
for _n in('near','far'): px.FIRST[_n]=S.RM[_n][0]; px.SIZES[_n]=S.RM[_n][1]
G=124
def lamp(c,x,y,w,h):
    c.put((c.X>=x-1)&(c.X<=x+w)&(c.Y>=y-1)&(c.Y<=y+h),'near',0)
    for j in range(h):
        for i in range(w): c.dot(x+i,y+j,'gold',9 if j<h/2 else 7)
def spar(c,p,r,ram='near',hi=9,lo=1):
    if ram=='near': m,_=c.limb(p,[q+.8 for q in r]); c.put(m,ram,0)
    m,u=c.limb(p,r); c.put(m,ram,steps((u+1)/2,[(.35,hi),(.6,(hi+lo)/2),(1,lo)]))
def rope(c,x0,y0,x1,y1,ram='near',i=3): c.line(x0,y0,x1,y1,ram,i)
def cloth(c,top,rag,hi=11,lo=3,ram='near',holes=(),folds=4,ph=0.):
    """A sail: top (x0,y0,x1,y1), rag the points of its torn foot from left to right. The wind bellies it to the left."""
    x0,y0,x1,y1=top; X,Y=c.X+.5,c.Y+.5; h=np.mean([p[1] for p in rag])-min(y0,y1); f=np.clip((Y-min(y0,y1))/h,0,1); b=np.sin(f*np.pi)*3.4
    m=(X>x0-b*.8)&(X<x1-b*.4)&(Y>np.interp(X,[x0,x1],[y0,y1]))&(Y<np.interp(X,*zip(*rag)))
    for q in holes: m&=~c.ellm(*q)
    u=np.clip((X-x0+b)/(x1-x0),0,1); v=hi-(hi-lo)*u**.8+np.sin(u*folds*6.28+ph+f*1.5)*1.3-np.clip(f-.6,0,1)*4-np.clip(.14-f,0,1)*16; c.shade(m,ram,v); e=m&~np.roll(m,-1,0); c.put(e,ram,max(lo-2,0)); e=m&~np.roll(m,1,1); c.put(e,ram,min(hi+2,15)); return m
def planks(c,top,bot,hi,lo,ram='near',w=5.,wales=(),cut=None,ph=0):
    """The side of a ship between two outlines, with seams that follow the deck."""
    m,f=c.span(top,bot); X,Y=c.X+.5,c.Y+.5
    if cut is not None: m&=~c.polym(cut)
    a=np.interp(X,*zip(*top)); d=Y-a; x0,x1=top[0][0],top[-1][0]; u=(X-x0)/(x1-x0); v=hi-(hi-lo)*(f*.62+u*.38); k=np.floor(d/w); rnd=np.sin(k*37.7+np.floor((X+k*13)/19)*91.3); v=v+rnd*.8
    c.shade(m,ram,v); s=m&(np.floor((d+1)/w)!=k); c.put(s,ram,np.clip(v-3.4,0,15)); s=m&(np.floor((d-1)/w)!=k)&((X*3+k*17)%29<20); c.put(s,ram,v+1.6)
    s=m&(np.floor((X+k*13)/19)!=np.floor((X+1+k*13)/19)); c.put(s,ram,np.clip(v-3.4,0,15))
    for q,t in wales: s=m&(d>=q)&(d<q+t); c.put(s,ram,np.where(d<q+1,hi+3,np.where(d<q+t-1,hi,lo))-u*(hi-lo)*.8)
    return m
def rock(c,F,ram='near'):
    """Facets: (points, step at the top, step at the foot). Dark edges where two meet, a light one at the upper left."""
    for p,a,b in F:
        m=c.polym(p); ys=[q[1] for q in p]; y0,y1=min(ys),max(ys); c.shade(m,ram,a+(b-a)*(c.Y-y0)/max(y1-y0,1)+1.1*(np.sin(c.Y*.8+c.X*.33+np.sin(c.X*.21)*2)>.55)-.5)
    for p,a,b in F:
        for (x0,y0),(x1,y1) in zip(p,p[1:]+p[:1]):
            if y1<y0-1 or (abs(y1-y0)<=2 and x1>x0): c.line(x0,y0,x1,y1,ram,min(a+2.4,14),c.polym(p))
def foam(c,x0,x1,seed=0,ram='near',hi=13):
    """White water at the foot of things."""
    for x in range(int(x0),int(x1)):
        if not 0<=x<c.w: continue
        a=np.sin(x*.55+seed)+np.sin(x*.23+seed*2.1); h=int(round(1.5+a*.9)); 
        for k in range(h): c.dot(x,G-1-k,ram,hi-k*2-(x*7+k*3)%3)
def lighthouse():
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5; cx=66
    w=np.interp(Y,[34,60,90,112],[8.4,9.6,12,14.6]); u=(X-cx)/w; m=(np.abs(u)<1)&(Y>34)&(Y<114); course=np.floor((Y-34)/5); v=np.interp(u,[-1,-.72,-.45,0,.5,.86,1],[7,11.5,10,6.6,3.6,1.6,3]); v=v+np.sin(course*5.1+np.floor((np.arcsin(np.clip(u,-1,1))*4+course*.5))*7.7)*.9
    c.shade(m,'near',v); s=m&((Y-34)%5<1); c.put(s,'near',v-2.6); s=m&(np.floor(np.arcsin(np.clip(u,-1,1))*4+course*.5)!=np.floor(np.arcsin(np.clip((X+1-cx)/w,-1,1))*4+course*.5)); c.put(s,'near',v-2.6)
    for y0,y1 in((52,64),(82,94)): s=m&(Y>=y0)&(Y<y1); c.shade(s,'near',v*.55-.6)                      # dark bands
    for x,y in((70,46),(72,70),(75,98)): lamp(c,x,y,3,5); c.line(x-1,y-2,x+3,y-2,'near',9)
    # gallery on brackets, lamp room, roof
    for q in range(-9,10,3): c.line(cx+q*.86,36,cx+q*1.2,32,'near',8 if q<0 else 4)
    s=(np.abs(X-cx)<12.6)&(Y>=30)&(Y<33); c.put(s,'near',np.interp(X,[cx-13,cx,cx+13],[13,8,3])-(Y>32)*3)
    for q in range(-12,13,3): c.line(cx+q,25,cx+q,30,'near',9 if q<2 else 4)
    c.line(cx-12,25,cx+12,25,'near',11); g=(np.abs(X-cx)<6.4)&(Y>=15)&(Y<30); c.shade(g,'gold',9.4-np.abs(X-cx+1)*.5-np.abs(Y-22)*.12); q=c.ellm(cx-.5,22,3,4.4); c.put(q,'ivory',11)
    for q in(-6,-2,2,6): c.line(cx+q,15,cx+q,29,'near',2)
    m,f=c.span([(cx-9,15),(cx-6,10),(cx,5),(cx+6,10),(cx+9,15)],[(cx-9,16),(cx+9,16)]); c.shade(m,'near',np.interp(X,[cx-9,cx-3,cx+9],[12,9,2])); c.line(cx-9,15,cx+8,15,'near',5); 
    for q in(-5,1,4): c.line(cx+q*.2,6,cx+q*1.4,14,'near',3,m)
    c.line(cx,0,cx,5,'near',8); c.put(c.ellm(cx+.5,4,1.6,1.6),'near',11)
    # crag with steps
    rock(c,[([(30,124),(36,113),(44,108),(50,114),(47,124)],9,4),([(44,108),(52,102),(60,106),(58,124),(47,124),(50,114)],11,4),([(60,106),(74,105),(80,110),(77,124),(58,124)],7,2),([(80,110),(90,107),(97,114),(94,124),(77,124)],8,2),([(97,114),(106,112),(114,124),(94,124)],6,1),([(20,124),(25,119),(32,120),(34,124)],8,3)]); 
    for k in range(5): c.line(66-k*3,113+k*2,71-k*3,113+k*2,'near',12); c.line(66-k*3,114+k*2,71-k*3,114+k*2,'near',2)
    foam(c,18,118,1.); return c.p,((cx,22,58,40,.42),)
def galleon():
    """A great wreck, broken in the middle, with a list to the left."""
    c=Canvas(128,124)
    for a in((60,36,30,92),(60,36,46,92),(60,36,84,92),(60,36,72,92),(99,54,88,92),(99,54,112,90),(28,60,12,96),(28,60,40,96)): rope(c,*a,i=2)
    spar(c,[(66,98),(56,30)],[2.6,1.4]); spar(c,[(102,94),(97,50)],[2.2,1.1]); spar(c,[(31,100),(25,56)],[2.2,1.2]); spar(c,[(12,92),(1,76)],[1.8,.7])
    cloth(c,(42,45,76,40),[(40,64),(44,70),(48,66),(53,73),(57,67),(62,72),(66,63),(70,68),(74,60),(77,64)],12,3,holes=[(66,54,2.4,4),(50,60,1.6,2.4)])
    cloth(c,(46,32,69,29),[(44,42),(50,43),(55,42),(60,44),(66,39),(70,40)],11,3,holes=[(60,36,1.3,2)],folds=3)
    cloth(c,(86,62,111,60),[(84,76),(88,82),(92,77),(97,83),(101,76),(106,80),(111,72)],10,2,holes=[(103,68,2,3)],folds=3,ph=1.); cloth(c,(16,68,37,64),[(13,80),(18,86),(22,80),(27,87),(31,79),(36,82)],11,3,folds=3,ph=2.)
    for p in([(40,46),(78,39)],[(45,33),(71,28)],[(84,63),(113,59)],[(14,69),(39,63)]): spar(c,p,[1.3,1.1],hi=11)
    c.poly([(56,30),(56,26),(47,25),(51,27),(46,30)],'near',8); c.line(55,20,57,30,'near',8)
    # hull: bow part and stern part, ribs in the break
    c.poly([(60,98),(88,98),(86,124),(62,124)],'near',0)
    for x in(64,69,74,79,84): c.path([(x-2,95-(x%3)*2),(x,106),(x-1,124)],'near',8); c.path([(x-1,97-(x%3)*2),(x+1,106),(x,124)],'near',3)
    planks(c,[(9,91),(20,96),(40,99),(58,100),(66,99)],[(9,97),(16,111),(26,124),(66,124)],9,2,wales=((0,3),(10,3)),cut=[(68,98),(60,104),(65,109),(59,114),(63,119),(58,124),(70,124)])
    planks(c,[(80,97),(96,95),(104,94),(104.2,86),(122,82)],[(80,124),(118,124),(122,106)],7,1,wales=((0,3),(11,3)),cut=[(79,96),(87,100),(82,106),(88,111),(83,117),(87,124),(78,124)])
    c.path([(9,90),(16,111),(25,124)],'near',12); c.path([(10,91),(17,111),(26,124)],'near',7)
    for x in(26,36,46): lamp(c,x,105,3,3)
    for x,y in((108,90),(115,88)): lamp(c,x,y,3,5)
    for x in(94,102,110): lamp(c,x,108,3,3)
    for x in range(12,60,6): y=int(np.interp(x,[9,20,40,58],[91,96,99,100])); c.line(x,y-4,x,y,'near',8)
    c.path([(9,86),(20,91),(40,94),(56,95)],'near',10); c.path([(104,81),(123,77)],'near',11)
    for x in range(105,123,5): c.line(x,79-(x-105)//5,x,85-(x-105)//5,'near',6)
    c.line(121,68,122,78,'near',6); c.put(c.ellm(121.5,66,2.6,3),'near',0); ball(c,121.5,66,1.9,2.3,'gold',[(.5,9),(1,7)])
    foam(c,8,126,2.); return c.p,((121,66,16,14,.18),)
def ribs():
    """The keel of a ship with bare ribs, like the bones of a whale."""
    c=Canvas(128,124); T=[70,64,62,66,60,68,72,78,84,92]
    for k,t in enumerate(T):
        x=24+k*9; c.path([(x+7,124),(x+12,110),(x+11,t+12)],'near',3); c.path([(x+8,124),(x+13,110),(x+12,t+12)],'near',1)
    planks(c,[(12,104),(40,113),(80,115),(118,110)],[(12,110),(20,124),(118,124)],6,1,w=4.)
    for k,t in enumerate(T): x=18+k*9.6; spar(c,[(x+5,124),(x-1,108),(x-1,t+10),(x+4,t)],[2.4,2.3,1.8,.6],hi=11 if k%3 else 9)
    spar(c,[(16,124),(9,108),(8,92),(14,78)],[3,2.8,2.4,1.2],hi=12); c.path([(12,96),(40,104),(76,104),(100,108)],'near',9); c.path([(12,97),(40,105),(76,105),(100,109)],'near',2)
    for x,y in((54,60),(53,59),(56,59),(55,58)): c.dot(x,y,'near',3)                                  # a bird that rests
    foam(c,6,122,3.); return c.p,()
def stern():
    """The high stern of a ship that sinks. Lights still burn behind its windows."""
    c=Canvas(128,124); 
    spar(c,[(84,70),(112,26)],[2.4,1.2],hi=8); spar(c,[(96,36),(118,50)],[1.4,1.],hi=9); cloth(c,(98,38,117,50),[(95,58),(99,64),(103,60),(108,68),(112,62),(116,66)],9,2,folds=2)
    rope(c,112,26,60,44,i=3); rope(c,112,26,124,96,i=2)
    # side of the ship, going down to the right
    planks(c,[(52,42),(70,56),(92,78),(116,104),(121,124)],[(52,118),(60,124),(121,124)],6,1,wales=((0,3),(17,3)))
    # the transom, seen from the left behind
    p=[(20,48),(50,38),(56,60),(58,92),(54,124),(18,124),(13,96),(14,68)]; m=c.polym(p); X,Y=c.X+.5,c.Y+.5; r=(Y-48)+(X-20)*.32; c.shade(m,'near',9.4-(X-14)*.07-(Y-40)*.045+np.sin(np.floor(r/5)*9.1)*.6); s=m&(r%5<1); c.put(s,'near',2)
    for a,b,t in((0,4,1),(26,30,0),(50,54,0)): s=m&(r>=a)&(r<b); c.put(s,'near',np.where(r<a+1,13,np.where(r<b-1,9,3))-(X-14)*.05)
    for row,n in((11,4),(35,4)):
        for k in range(n):
            x=20+k*8.4; y=48+row-(x-20)*.32; q=[(x,y),(x+5,y-1.6),(x+5,y+8),(x,y+9.6)]; g=c.polym([(q[0][0]-1.2,q[0][1]-1.4),(q[1][0]+1.2,q[1][1]-1.4),(q[2][0]+1.2,q[2][1]+1.4),(q[3][0]-1.2,q[3][1]+1.4)]); c.put(g,'near',12 if k<2 else 10); c.poly(q,'near',0)
            if (k+row)%5!=2: w=c.polym(q); c.shade(w,'gold',9.4-(Y-y)*.35); c.line(x+2,y-1,x+2,y+9,'near',1,w); c.line(x,y+3.6,x+5,y+2,'near',1,w)
    c.path([(19,47),(50,37),(57,60),(59,92)],'near',13); c.path([(20,48),(14,68),(13,96),(18,124)],'near',12)
    for x,y in((21,46),(35,41),(49,37)): spar(c,[(x,y),(x-1,y-6)],[1.6,1.2],hi=11); c.put(c.ellm(x-1,y-7,1.9,1.9),'near',10)
    spar(c,[(34,41),(31,26)],[1.3,1.],hi=10); c.put(c.ellm(31,21,5,5.8),'near',0); ball(c,31,21.4,3.8,4.4,'gold',[(.4,9),(.7,8),(1,6)]); c.line(31,17,31,26,'near',2); c.poly([(27,17),(31,13),(35,17)],'near',9)
    foam(c,10,126,4.); return c.p,((31,21,28,14,.30),)
def bow():
    """A bow that points to the sky, with its anchor still in place."""
    c=Canvas(128,124); X,Y=c.X+.5,c.Y+.5
    spar(c,[(72,82),(104,38)],[2.6,1.2],hi=8); spar(c,[(82,46),(114,68)],[1.4,1.1],hi=10); cloth(c,(84,50,111,66),[(80,78),(86,86),(90,78),(95,90),(100,82),(105,90),(111,82)],9,2,holes=[(97,70,2.4,3.4)],folds=3); 
    for a in((104,38,46,42),(104,38,30,24),(104,38,120,112)): rope(c,*a,i=3)
    spar(c,[(40,48),(14,14)],[2.8,1.],hi=11); rope(c,14,14,44,70,i=4)
    top=[(30,50),(36,42),(46,40),(66,62),(90,88),(112,112),(116,124)]; m=c.polym([(30,50),(36,41),(46,39),(66,60),(90,87),(112,112),(116,124),(40,124),(28,100),(24,74)])
    # planks run along the ship, up to the left
    a=.86; r=(X*np.sin(a)-Y*np.cos(a)); q=X*np.cos(a)+Y*np.sin(a); k=np.floor(r/5); v=9.6-np.clip((q-50)/90,0,1)*5+np.clip(r+2,-30,24)*-.10+np.sin(k*37.7+np.floor((q+k*13)/21)*91.3)*.8
    c.shade(m,'near',v); s=m&(r%5<1); c.put(s,'near',v-3.4); s=m&(r%5>=4)&((q*3+k*17)%29<20); c.put(s,'near',v+1.6); s=m&((q+k*13)%21<1); c.put(s,'near',v-3.4)
    for z,t in((13,4),(-1,3)): s=m&(r>z)&(r<z+t); c.put(s,'near',np.where(r>z+t-1,14,np.where(r>z+1,9,3))-np.clip((q-50)/20,0,5))
    c.path([(46,39),(66,60),(90,87),(112,112)],'near',12); c.path([(47,41),(66,62),(90,89)],'near',4); c.path([(36,41),(30,50),(24,74),(28,100),(40,124)],'near',13); c.path([(37,42),(31,51),(25,74),(29,100),(41,124)],'near',8)
    for x,y in((50,66),(60,78),(71,91)): lamp(c,x,y,4,4)
    h=c.polym([(74,104),(82,98),(90,102),(94,112),(86,118),(76,114)]); c.put(h,'near',0); 
    for x in(78,84,90): c.line(x,98,x-4,118,'near',7,h)
    # the lady at the bow
    spar(c,[(27,62),(19,52),(20,42)],[3.4,3,2],hi=12); c.put(c.ellm(20,38,3.4,3.8),'near',2); ball(c,20,38,2.7,3.1,'near',[(.3,14),(.6,11),(1,6)]); spar(c,[(21,48),(12,40),(9,30)],[1.5,1.2,.8],hi=13)
    # anchor on its chain
    c.path([(44,58),(42,64),(43,70)],'near',12); spar(c,[(43,70),(41,92)],[1.5,1.4],hi=13); spar(c,[(35,74),(50,76)],[1.3,1.1],hi=12); spar(c,[(31,84),(33,92),(41,96),(50,93),(54,86)],[.8,1.6,1.9,1.6,.8],hi=13)
    foam(c,22,122,5.); return c.p,()
def mast():
    """What is left of a ship on a reef: a mast, a torn sail and the crow's nest. It leaves room for the light at its left."""
    c=Canvas(128,124); 
    for a in((96,30,74,116),(96,30,82,116),(96,30,118,114),(96,30,111,114)): rope(c,*a,i=2)
    for y in range(60,112,9): c.line(96-(y-30)*.25,y,96-(y-30)*.16,y,'near',2)
    spar(c,[(100,120),(95,24)],[3,1.4],hi=11); spar(c,[(74,56),(118,47)],[1.6,1.3],hi=11); cloth(c,(76,58,116,50),[(72,78),(77,88),(81,80),(86,94),(90,83),(95,90),(99,79),(104,88),(108,77),(113,82),(117,70)],12,3,holes=[(86,70,2.6,4.6),(107,64,2,3)],folds=5)
    spar(c,[(82,34),(108,29)],[1.2,1.],hi=11); cloth(c,(84,36,107,31),[(81,43),(87,48),(92,42),(98,47),(103,40),(107,43)],11,3,folds=3)
    planks(c,[(90,20),(101,20)],[(91,27),(100,27)],11,3,w=3.); c.poly([(95,20),(95,15),(84,14),(88,17),(83,20)],'near',9); c.line(95,14,95,22,'near',8)
    rock(c,[([(70,124),(76,114),(86,112),(90,124)],9,4),([(86,112),(97,107),(106,111),(104,124),(90,124)],11,3),([(106,111),(114,109),(121,116),(124,124),(104,124)],7,2)]); foam(c,66,126,6.); return c.p,()
def arch():
    """An arch of rock that the sea has cut, with a boat caught on it."""
    c=Canvas(128,124)
    rock(c,[([(10,124),(14,100),(22,80),(30,72),(36,84),(33,104),(35,124)],10,4),([(30,72),(42,62),(54,64),(50,78),(44,88),(36,84)],12,6),([(54,64),(70,58),(84,62),(80,74),(66,76),(50,78)],10,5),([(84,62),(98,66),(108,78),(100,86),(90,82),(80,74)],8,3),([(108,78),(116,98),(120,124),(96,124),(98,104),(94,94),(100,86)],7,1),([(33,104),(36,84),(44,88),(41,104),(45,124),(35,124)],6,2),([(94,94),(98,104),(96,124),(88,124),(91,106)],4,1)])
    c.path([(22,80),(24,92),(20,104),(23,116)],'near',2); c.path([(62,60),(60,68),(64,75)],'near',2); c.path([(104,82),(107,96),(104,110)],'near',1); c.path([(42,64),(46,72),(43,82)],'near',4)
    planks(c,[(58,52),(74,59),(92,58)],[(60,58),(74,67),(88,65)],9,3,w=3.); spar(c,[(72,60),(80,36)],[1.4,.8],hi=9); cloth(c,(74,44,86,42),[(72,52),(76,56),(80,51),(85,53)],9,3,folds=2)
    rock(c,[([(2,124),(6,117),(12,116),(16,124)],8,3)]); foam(c,0,48,7.); foam(c,84,126,8.); return c.p,()
def far_ship(c,x,y,s=1,sails=3,flip=False,ram='far',hi=7,lo=2):
    """A ship in the haze: few steps, one clear outline. (x,y): where the bow meets the water."""
    d=-1 if flip else 1; P=lambda q:[(x+d*a*s,y-b*s) for a,b in q]
    hull=c.polym(P([(-3,11),(2,8.6),(14,7),(30,7),(36,8),(36.4,13),(45,14.4),(43,5),(40,0),(6,0),(1,4)])); 
    M=((9,31,1),(21,38,1),(34,30,.8))[:sails]
    for a,b,k in M:
        c.line(*P([(a,7)])[0],*P([(a+.6,b+2)])[0],ram,lo)
        for t0,t1,w in((.30,.62,8.2),(.66,.94,6)):
            y0,y1=b*t0+3,b*t1+1; q=P([(a-w*k-1,y0),(a-w*k*.8,y1),(a+w*k*.8,y1),(a+w*k*.7,y0+1),(a+w*k*.2,y0+3)]); m=c.polym(q); u=(c.X+.5-x)/s*d-a; c.shade(m,ram,(hi+lo)/2-(u if d>0 else -u)*.28)
    for q in([(-3,11),(-13,17)],[(-13,17),(9,32)],[(9,32),(21,39)],[(21,39),(35,31)],[(35,31),(45,14)]): a,b=P(q); c.line(*a,*b,ram,lo+1)
    c.put(hull,ram,lo); e=hull&~np.roll(hull,1,0); c.put(e,ram,hi-1)
    for k in range(5): a=P([(9+k*6,4.4)])[0]; c.dot(int(a[0]),int(a[1]),'gold',7)
def fleet(i):
    c=Canvas(128,124)
    if i==0: far_ship(c,20,122,1.05); far_ship(c,90,121,.62,flip=False); rock(c,[([(96,124),(101,116),(108,113),(114,118),(119,124)],8,2),([(108,113),(114,118),(119,124),(108,124)],5,1)]); foam(c,92,122,9.)
    elif i==1:
        rock(c,[([(5,124),(8,104),(7,97),(12,86),(16,83),(18,95),(22,124)],7,4),([(16,83),(20,89),(21,97),(25,103),(28,124),(22,124),(18,95)],4,3),([(30,124),(32,112),(37,105),(40,108),(44,124)],6,4)],'far'); far_ship(c,62,122,.9,sails=2); far_ship(c,122,121,.5,flip=True,sails=3)
        rock(c,[([(34,124),(40,117),(50,113),(58,117),(62,124)],10,3),([(50,113),(58,117),(62,124),(72,124),(66,119)],6,1)]); foam(c,30,74,10.)
    else:
        rock(c,[([(76,124),(80,104),(79,95),(85,82),(90,79),(93,96),(96,124)],7,4),([(90,79),(95,84),(97,95),(103,104),(107,124),(96,124),(93,96)],4,3),([(109,124),(112,108),(117,101),(120,106),(124,124)],6,4)],'far'); far_ship(c,18,122,.8,flip=False); 
        rock(c,[([(44,124),(50,119),(57,118),(63,124)],9,3)]); foam(c,40,66,11.)
    return c.p,()
def crossing():
    """A ship before the light, black against it."""
    c=Canvas(128,124); far_ship(c,46,123,1.06,ram='near',hi=5,lo=0); return c.p,()
def drift(): 
    c=Canvas(128,124); planks(c,[(84,104),(92,110),(112,113)],[(86,112),(94,124),(114,124)],9,2,w=4.); spar(c,[(98,112),(106,88)],[1.6,.9],hi=9); rope(c,106,88,85,104,i=3); foam(c,80,120,12.); return c.p,()
# Three pictures for each of the four places of the sky: galleon and light, moon beams, wrecks.
SET=[[galleon,lambda:fleet(0),ribs],[lighthouse,lambda:fleet(1),stern],[crossing,mast,drift],[bow,arch,lambda:fleet(2)]]
