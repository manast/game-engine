"""The enemies on the terrace. They face left. The last row of every picture is where the feet stand."""
from pixels import *
def leg(c,pts,rs,ram,hi,lo,dim=0):
    """A round leg, lit from the left."""
    m,u=c.limb(pts,rs); c.put(m,ram,steps((u+1)/2,[(.36,hi),(.68,(hi+lo)/2),(1,lo)],1.8)-dim); return m
def tortoise(i):
    """Bronze tortoise with a mortar in its shell. 0 to 2 walk, 3 fires."""
    c=Canvas(38,31); fire=i==3; b=(0,1,0,1)[i]+2; y=11+b                # b: how low the body hangs
    step=((-2,0,2,0),(0,-1,0,1),(2,0,-2,0),(-1,0,1,0))[i]; lift=((0,2,0,0),(1,0,0,2),(0,0,2,0),(0,0,0,0))[i]
    def foot(x,k,far):
        d=2 if far else 0; s,l=step[k],lift[k]; leg(c,[(x,20+b),(x+s*.6-.6,25.4-l*.5),(x+s-1,28.6-l)],[3.2,2.7,2.5],'teal',7,3,d)
        c.put((c.Y>=29-l)&(c.Y<=30-l)&(np.abs(c.X+.5-(x+s-1.4))<3.6),'gold',(6-d) if not far else 3)
        if not far: c.line(x+s-4,29-l,x+s-2,29-l,'gold',9)
    foot(16,1,1); foot(32,3,1)
    # tail and head
    c.poly([(33,20+b),(38,23+b),(33,23+b)],'teal',4); h=(0,-1,0,1)[i]+b
    m,u=c.limb([(13,19+b),(9,17+h),(6,15+h)],[3.6,3,2.8]); c.put(m,'teal',steps((u+1)/2,[(.3,7),(.6,5),(1,2)])); 
    for x in(9,11): c.line(x,14+h,x+1,20+h,'teal',2,m)
    ball(c,5.6,14.4+h,4.6,3.9,'teal',[(.24,8),(.46,7),(.72,5),(1,3)]); c.poly([(0,14+h),(3,13+h),(4,17+h),(1,18.6+h)],'gold',7); c.line(0,14+h,2,13+h,'gold',9); c.line(1,16+h,6,17+h,'teal',1)
    c.put(c.ellm(5.4,13.6+h,1.5,1.3),'steel',0); c.dot(5,13+h,'fire2',14); c.dot(4,13+h,'fire2',11); c.line(3,11+h,8,11+h,'gold',6)
    # mortar behind the rim of the shell: a wide barrel to the upper left
    a=(1.05,1.05,1.05,1.3)[i]; r=2 if fire else 0; co,si=np.cos(a),np.sin(a); ox,oy=24.5+co*r,y+3+si*r; X=c.X+.5-ox; Y=c.Y+.5-oy; L=-X*co-Y*si; V=X*si-Y*co      # L along the barrel, V across it
    m=(L>0)&(L<13)&(np.abs(V)<3.5); c.put(m,'steel',steps((V+3.5)/7,[(.22,5),(.42,7),(.6,5),(.8,3),(1,1)],1.6)); 
    for p in(7.4,): c.put(m&(np.abs(L-p)<.6),'steel',1)
    q=(L>=10.6)&(L<13.6)&(np.abs(V)<4.4); c.put(q,'gold',steps((V+4.4)/8.8,[(.3,8),(.6,6),(1,3)])); k=(L>=12.6)&(L<14)&(np.abs(V)<3); c.put(k,'fire2',14 if fire else 7)
    foot(12,0,0); foot(28,2,0)
    # shell: a dome of bronze plates
    m=c.ellm(22,y+9.6,14.4,11)&(c.Y+.5<y+9.6); x,v=(c.X+.5-22)/14.4,(c.Y+.5-y-9.6)/11; c.shade(m,'gold',8.6-np.clip(np.hypot(x+.45,v+.75)/1.5,0,1)*7)
    lines=[[(14,y-1),(16.5,y+4),(12,y+9)],[(16,y+4),(27,y+4)],[(29,y-1),(26.5,y+4),(31,y+9)],[(20,y+4),(21,y+9)],[(9,y+4),(16,y+4)],[(27,y+4),(35,y+4)]]
    for p in lines:
        s=np.zeros_like(m)
        for e,f in zip(p,p[1:]): s|=c.linem(*e,*f)
        c.put(np.roll(s,1,0)&m,'gold',np.where(c.X<22,8,5)); c.put(s&m,'gold',1)
    for q in((22,y+1.8),(12.8,y+6.6),(30.6,y+6.6)): c.put(c.ellm(q[0],q[1],1.7,1.2)&m,'teal',7); c.dot(q[0]-1,q[1]-1,'teal',9)
    n=(c.Y>=y+9)&(c.Y<=y+11)&(np.abs(c.X+.5-22)<15.4-(c.Y-y-9)*.9); c.put(n,'gold',np.where(c.Y==y+9,8.4,np.where(c.Y==y+10,5,2))-np.clip((c.X-22)/16,0,1)*2)
    for q in range(10,36,4): c.dot(q,y+10,'gold',8 if q<24 else 6)
    c.crest(23,21,3,'crimson')
    c.outline(lit=4.5,dark=1,skip=('fire2',)); return c.p
def cobra(i):
    """Stone serpent in a hatch of the terrace. 0 the slab opens, 1 half out, 2 up, 3 spits."""
    c=Canvas(28,36); base=30
    def hatch_back():
        c.poly([(3,base),(25,base),(23,base+3),(5,base+3)],'stone',0); c.line(3,base-1,24,base-1,'stone',7); c.line(4,base,23,base,'stone',2)
        q=[(20,base),(27,base),(27.6,base-3),(21,base-3)] if i==0 else [(23,base+1),(26,base+1),(28,base-9),(25,base-10)]      # the slab
        m=c.polym(q); c.shade(m,'stone',4+(base-c.Y)*.25); c.line(*q[3],*q[2],'stone',8); c.line(*q[0],*q[3],'gold',6)
        if i==0: c.put(c.ellm(13,base+1.6,6,1.6),'fire2',6); c.dot(9,base+1,'fire2',13); c.dot(10,base+1,'fire2',13); c.dot(13,base+1,'fire2',13); c.dot(14,base+1,'fire2',13)
    def hatch_front():
        m=(c.Y>=base+3)&(c.X>=1)&(c.X<27); c.shade(m,'stone',7.4-(c.Y-base-3)*1.3-np.clip((c.X-13)/14,0,1)*2); c.line(1,base+3,26,base+3,'stone',9); c.line(16,base+3,26,base+3,'stone',7)
        for x in(8,18): c.line(x,base+4,x,base+5,'stone',1)
        for x in(4,13,22): c.line(x-1,base+4,x+1,base+4,'gold',7); c.dot(x+1,base+4,'gold',4)
    hatch_back()
    if i:
        d=(0,14,0,1)[i]; lean=(0,0,0,-2)[i]; hx=(9,9,10.4,8.4)[i]; hy=(7,21,6,6.4)[i]
        pts=[(15,34),(18.5,27),(16.5,20),(12.5+lean*.4,14),(11+lean*.8,8)]; pts=[(x,yy+d) for x,yy in pts]
        # hood, spread behind the head
        if i==1: hood=[(9,17),(14,17),(17,22),(17,28),(13,31),(9,28),(8,22)]
        else: hood=[(13+lean,2),(17+lean,3),(21+lean,6),(25.6+lean*.8,10.5),(26+lean*.7,13.5),(23+lean*.5,18.4),(18.4+lean*.2,23.5),(14.6+lean*.2,23.5),(9.4+lean*.4,18.8),(6+lean*.6,14),(6.4+lean*.8,10.5),(11+lean,6)]
        m,u=c.limb(pts,[4,4,3.8,3.4,3.2]); c.put(m,'stone',steps((u+1)/2,[(.2,7),(.42,8),(.62,6),(.82,4),(1,2)]))
        for k in range(12,34,3): c.put(m&(np.abs(c.Y-(k+d)-(c.X-14)*.25)<.5)&(c.X<30),'stone',np.where(u<.1,4,1))
        h=c.polym(hood); cx=np.mean([p[0] for p in hood])+(.6 if i>1 else 0); c.shade(h,'stone',np.where(c.X<cx,(7.4 if i==1 else 6.2),(5.4 if i==1 else 4.8))-np.abs(c.X+.5-cx)*.22-np.clip((c.Y-d-8)/14,0,1)*1.6)
        # belly shield in the middle and the painted eyes of the hood
        b=h&(np.abs(c.X+.5-(cx-1.5))<2.6); c.put(b,'gold',np.where((c.Y-d)%3==0,2,np.where(c.X<cx-1.5,8,6)))
        if i>1:
            for s in(-1,1): e=c.ellm(cx-1.5+s*6+(1.4 if s>0 else .4),13,1.9,2.6)&h; c.put(e,'teal',7 if s<0 else 5); c.put(e&(c.Y==13),'teal',2)
        g=h&~np.roll(h,1,0)|h&~np.roll(h,1,1); c.put(g,'stone',9 if i==1 else 8)
        # head, a wedge to the left
        o=3 if i==3 else 0
        if o:
            k=c.p; c.p=np.zeros_like(k); c.poly([(hx-4,hy),(hx+3,hy),(hx+2,hy+4),(hx-5,hy+5)],'crimson',2); c.poly([(hx+3,hy+2),(hx-1,hy+3.5),(hx-6,hy+4.6),(hx-5,hy+6.4),(hx+1,hy+6),(hx+4,hy+3)],'stone',5); c.line(hx-6,hy+4,hx-2,hy+4,'stone',8); jaw=c.p; c.p=k
        ring=c.polym([(hx-6,hy),(hx-2,hy-4),(hx+2,hy-6),(hx+6.4,hy-4),(hx+6.4,hy+2.6),(hx+3,hy+(6.6 if o else 3.8)),(hx-3,hy+(7 if o else 3.4))]); c.put(ring&h,'stone',1)
        if o: c.over(jaw)
        m=c.poly([(hx-7,hy),(hx-3,hy-3.6),(hx+2,hy-5),(hx+5,hy-3),(hx+5,hy+1.6),(hx,hy+2.4),(hx-6,hy+2)],'stone',6); c.shade(m,'stone',8.6-(c.Y-hy+5)*.62-np.clip((c.X-hx)/6,0,1)*1.4)
        if o: 
            for x in(-5,-3): c.line(hx+x,hy+2,hx+x,hy+3,'ivory',11)
            c.put(c.ellm(hx-3,hy+3.4,1.7,1.1),'fire2',14)
        else: c.line(hx-6,hy+1,hx,hy+1,'stone',1)
        c.put(c.ellm(hx-.5,hy-1.6,1.7,1.2),'stone',0); c.dot(hx-1,hy-2,'fire2',15); c.dot(hx,hy-2,'fire2',11); c.line(hx-3,hy-4,hx+3,hy-5,'gold',8); c.line(hx+1,hy-4,hx+4,hy-3,'gold',5); c.put(c.ellm(hx+1.4,hy-5.6,1.5,1.5),'crimson',9)
    hatch_front(); c.outline(lit=5,dark=1,skip=('fire2','ivory')); return c.p
def lion(i):
    """Temple guardian of stone and gold. 0 to 2 gallop, 3 leaps."""
    c=Canvas(44,29); leap=i==3
    # shoulder, hip, head; then the legs as knee and paw: near front, far front, near back, far back
    S,H,K=(((15,14),(31,15),(9,9)),((15,13),(31,13),(9,8)),((15,15),(30,13),(9,11)),((16,11),(32,16),(9.5,7)))[i]
    F=(([(9,20),(5,26)],[(14,20),(11,27)],[(34,20),(38,27)],[(30,21),(33,27)]),
       ([(13,20),(18,24)],[(17,19),(21,22)],[(29,20),(24,25)],[(31,20),(27,23)]),
       ([(14,21),(12,27)],[(18,21),(18,27)],[(27,19),(22,27)],[(30,20),(27,27)]),
       ([(9,16),(3,14)],[(11,18),(5,18)],[(37,20),(41,26)],[(34,21),(36,27)]))[i]
    def limb(a,q,far,back):
        d=2.4 if far else 0; m=leg(c,[a,q[0],q[1]],[4.6 if back else 3.8,2.3,1.7],'stone',8,4,d); x,y=q[1]; c.put(c.ellm(x-1,y+.6,2.9,1.7),'stone',7-d); 
        if not far: c.line(x-3,y,x-1,y-1,'stone',9); c.path([(x+1,y-2),(x-1,y-3)] if leap and not back else [(x-2,y-2),(x+1,y-2)],'gold',7)
        c.dot(x-3,y+1,'gold',5-d); c.dot(x-1,y+1,'gold',5-d)
    limb((S[0]+2,S[1]+2),F[1],1,0); limb((H[0]+1,H[1]+1),F[3],1,1)
    # tail with a flame of gold
    t=((40,11),(42,6)) if not leap else ((39,13),(42,8)); m,u=c.limb([(H[0]+3,H[1]-2),t[0],t[1]],[1.5,1.1,1]); c.put(m,'stone',6); c.poly([(t[1][0]-3,t[1][1]+1),(t[1][0]-1,t[1][1]-4),(t[1][0]+1.6,t[1][1]-1),(t[1][0]+1,t[1][1]+2)],'gold',7)
    # body
    m,u=c.limb([S,((S[0]+H[0])/2,(S[1]+H[1])/2+(-1.4 if i==1 else .3)),H],[6,4.8,5.2]); c.put(m,'stone',steps((u+1)/2,[(.14,9),(.32,8),(.52,6),(.74,4),(1,2)]))
    for k in(0,1,2): x=S[0]+7+k*2.6; c.line(x,S[1]+1,x-1,S[1]+4,'stone',3,m)
    c.path([(H[0]-4,H[1]-2),(H[0]-5,H[1]+2),(H[0]-3,H[1]+4)],'stone',3,m); c.path([(26,H[1]-6),(24,H[1]),(25,H[1]+6)],'gold',6,m); c.path([(27,H[1]-6),(25,H[1]),(26,H[1]+6)],'gold',3,m)
    limb((H[0],H[1]+1),F[2],0,1); limb((S[0],S[1]+2),F[0],0,0)
    # mane: locks around the head
    x,y=K; mx,my=x+4,y+1.4
    for k in range(9):
        a=-2.5+k*.62; u,v=np.cos(a),np.sin(a); r=8.2 if k%2 else 7.2; c.poly([(mx+u*3-v*3,my+v*3+u*3),(mx+u*r+.8,my+v*r),(mx+u*3+v*3,my+v*3-u*3)],'gold',[8,8,7,6,5,4,3,4,5][k])
    q=c.ellm(mx,my,5.6,5.8); X,Y=c.X+.5-mx,c.Y+.5-my; c.shade(q,'gold',7.4-np.hypot(X+2.5,Y+3.5)*.5)
    for k in range(7): a=-2.2+k*.66; c.line(mx+np.cos(a)*3.6,my+np.sin(a)*3.6,mx+np.cos(a)*6.4,my+np.sin(a)*6.4,'gold',2)
    # face
    m=c.polym([(x-2,y-4),(x+3,y-4.4),(x+5,y),(x+3.4,y+4),(x-1,y+4.4),(x-5.6,y+3.4),(x-6.4,y+.4),(x-3,y-1)]); c.shade(m,'stone',8.8-(c.Y+.5-y+4)*.4-np.clip((c.X-x)/5,0,1)*2); c.line(x-7,y,x-5,y,'stone',2); c.line(x-6,y+1,x-5,y+1,'stone',9)
    if leap or i==1: c.poly([(x-5.6,y+2),(x+1,y+2),(x,y+5.4),(x-4,y+5)],'crimson',2); c.dot(x-5,y+2,'ivory',11); c.dot(x-3,y+4,'ivory',10); c.dot(x-2,y+2,'ivory',10); c.line(x-4,y+5,x,y+6,'stone',7)
    else: c.line(x-5,y+3,x+1,y+2,'stone',1)
    c.line(x-3,y-2,x,y-2,'stone',1); c.dot(x-2,y-1,'fire2',15); c.dot(x-1,y-1,'fire2',11); c.poly([(x+2,y-3),(x+4,y-7),(x+6,y-3)],'stone',7)
    c.outline(lit=4.5,dark=1,skip=('fire2','ivory','crimson')); return c.p
def shell(i):
    """The ball of the mortar: iron with fire in the cracks."""
    c=Canvas(10,10); ball(c,5,5,4.9,4.9,'fire2',[(.2,12+i),(.5,8+i),(1,5+i)]); ball(c,5,5,3.6,3.6,'steel',[(.3,5),(.6,3),(1,1)])
    c.path([(3,2),(5,4),(4,6),(6,8)] if i else [(7,2),(5,4),(6,6),(3,7)],'fire2',14); c.path([(5,4),(8,5)] if i else [(5,4),(2,5)],'fire2',12); return c.p
