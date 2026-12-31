"""Explosions and power-ups."""
from pixels import *
ICONS=dict(SKIP='blue',FAN='fire2',LANCE='green',HOMING='pink',SHIELD='glass',POD='gold')
_G=dict(SKIP=["#...#","#...#",".#.#.","..#.."],FAN=["..##",".#..","####",".#..","..##"],LANCE=["...#..","....#.","######","....#.","...#.."],HOMING=["..#..",".###.",".###.","#####","#.#.#"],
 SHIELD=["#####","#####","#####",".###.","..#.."],POD=[".###.","##.##","#...#","##.##",".###."])
def gem(name):
    """A glass ball in the color of its gift, with a white sign."""
    c=Canvas(14,14); r=ICONS[name]; n=SIZES[r]; c.put(c.ellm(7,7,7,7),r,0); k=lambda v:max(1,round(v*(n-1)))
    ball(c,7,7,6,6,r,[(.2,n-1),(.34,k(.72)),(.6,k(.52)),(.84,k(.34)),(1,k(.2))]); m=c.ellm(7,7,6,6)&~c.ellm(5.6,5.4,6.2,6.2); c.put(m,r,k(.6))
    g=np.array([[ch=='#' for ch in row] for row in _G[name]]); y,x=(14-g.shape[0]+1)//2,(14-g.shape[1])//2; s=np.zeros((14,14),bool); s[y:y+g.shape[0],x:x+g.shape[1]]=g; c.put(np.roll(np.roll(s,1,0),1,1),r,0); c.put(s,'ivory',11); return c.p
def puff(i):
    """Smoke behind a missile: thick at first, then darker and smaller."""
    n=(8,7,5)[i]; c=Canvas(n,n); r=n/2; m=c.ellm(r,r,r,r); q=np.hypot(c.X+.5-r*.7,c.Y+.5-r*.6)/n
    c.shade(m,'smoke',np.interp(q,[0,.8],[(6.5,4),(6,3),(5,2)][i]))
    return c.p
def ring(i):
    """A gold hoop that spins around the ball. The near side is brighter than the far one."""
    c=Canvas(26,26); a=i*np.pi/6; w=abs(np.cos(a)); t=.35 if np.cos(a)>=0 else -.35; x,y=c.X+.5-13,c.Y+.5-13; u,v=x*np.cos(t)+y*np.sin(t),y*np.cos(t)-x*np.sin(t); R=max(11.6*w,1.9); r=max(R-2.4,0) if w>.3 else max(R-2,0)
    m=((u/R)**2+(v/11.6)**2<=1)&~((u/max(r,.01))**2+(v/9.4)**2<1 if r>.5 else m0(c)); l=(x*-.45+y*-.75)/11.6; near=u<0 if np.sin(a)>=0 else u>0
    c.put(m,'gold',steps(-l,[(-.55,9),(-.2,7),(.25,6),(.6,4),(2,3)])-np.where(near|(w>.95),0,2)); return c.p
def m0(c): return np.zeros((c.h,c.w),bool)
# Heat of a puff from its lit side to its dark one, from the first flash to the last smoke
HEAT=[[15,15,15,15],[15,15,14,13],[15,14,12,10],[14,12,10,8],[12,10,8,6],[10,8,6,4],[8,6,4,2],[6,4,2,1]]
SMOKE=[6,5,3,2]
def boom(size,frames=9,seed=0):
    """Round puffs that fly apart. Each cools from white through orange to smoke, then breaks up."""
    r=np.random.default_rng(seed); R=size/2; out=[]; K=[(0,0,.36,0,.5)]
    n=13 if size>30 else 8
    for k in range(n): K.append((k*2.4+r.uniform(-.3,.3),r.uniform(.44,.68) if k%3 else r.uniform(.16,.34),r.uniform(.22,.34),r.uniform(0,.16),r.uniform(0,1)))
    S=[(r.uniform(0,6.28),r.uniform(.8,1.05)) for _ in range(9 if size>30 else 6)]
    for f in range(frames):
        t=f/(frames-1); c=Canvas(size,size); P=[]
        for a,d,s,late,z in K:
            u=(t-late)/(1-late)
            if u<0: continue
            e=1-(1-u)**2.6; g=s*(.42+.75*e)*(1 if u<.6 else 1-1.0*(u-.6)); P.append((z,R+np.cos(a)*d*R*e*1.0,R+np.sin(a)*d*R*e-t*R*.10,g*R,u+d*.12+z*.14))
        for _,x,y,g,u in sorted(P,reverse=True):
            q=np.hypot((c.X+.5-x)/g+.35,(c.Y+.5-y)/g+.5)/1.61; m=c.ellm(x,y,g,g); h=int(np.clip(u*9,0,9)); e=c.ellm(x+.6,y+.8,g+.4,g+.4)&~m&(c.p>=FIRST['fire2'])&(c.p<FIRST['fire2']+16); c.put(e,'fire2',np.maximum(c.p.astype(int)-FIRST['fire2']-4,1)); b=[.30,.52,.74,2]
            if u>.72: hole=c.ellm(x+g*.35,y+g*.30,g*(u-.55)*1.55,g*(u-.55)*1.55); m&=~hole
            if h<8: c.put(m,'fire2',steps(q,list(zip(b,HEAT[h]))))
            else: c.put(m,'smoke',steps(q,list(zip(b,SMOKE))))
            if h in(5,6,7): c.put(m&(q>.80),'smoke',(3,2,2)[h-5])
        if 0<f<frames-2:                                                                       # sparks fly ahead
            for a,d in S:
                e=1-(1-t)**2; x,y=R+np.cos(a)*d*R*e,R+np.sin(a)*d*R*e; v=15-int(t*9); c.dot(np.floor(x),np.floor(y),'fire2',v); 
                if t<.5: c.dot(np.floor(x-np.cos(a)*1.5),np.floor(y-np.sin(a)*1.5),'fire2',v-3)
        out.append(c.p)
    return out
