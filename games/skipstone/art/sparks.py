"""Explosions and power-ups."""
from pixels import *
ICONS=dict(SKIP='blue',FAN='fire2',LANCE='green',HOMING='pink',SHIELD='glass',POD='gold',SPEED='teal')
# The same signets are used in flight and in the instrument panel.
# Seven columns give the shield a cutout and the fan three distinct rays.
_G = {
    'SKIP':   ['......#', '#.....#', '.#...#.', '..#.#..', '...#...'],
    'FAN':    ['....##.', '..##...', '.......', '#######', '.......', '..##...', '....##.'],
    'LANCE':  ['....#..', '.....#.', '#######', '.....#.', '....#..'],
    'HOMING': ['...#...', '..###..', '.#####.', '..###..', '..#.#..', '.#...#.'],
    'SHIELD': ['.#####.', '.##..#.', '.##..#.', '.##..#.', '..###..', '...#...'],
    'POD':    ['..###..', '.##.##.', '##...##', '#..#..#', '##...##', '.##.##.', '..###..'],
    'SPEED':  ['##.##..', '.##.##.', '..##.##', '.##.##.', '##.##..'],
}


def speed_meter(level, number):
    """Two swept fins and the speed digit share one compiled HUD sprite."""
    hue = 'teal' if level <= 3 else 'gold' if level == 4 else 'fire2'
    fins = stamp([
        '.........',
        'xxx.xxx..',
        'xhhxhhx..',
        '.xmmxmmx.',
        '..xllxllx',
        '.xmmxmmx.',
        'xhhxhhx..',
        'xxx.xxx..',
        '.........',
    ], dict(x=('steel',0), h=(hue,9), m=(hue,8), l=('ivory',11)))
    return np.hstack((fins, number))


def gem(name):
    from shrine import Cel, I, G, INK
    c = Cel(14, 14)
    base, steps = FIRST[ICONS[name]], SIZES[ICONS[name]]
    lo, mid, hi = (base + int(f*(steps-1)) for f in (.22,.48,.74))
    c.poly([(4,1),(9,1),(12,4),(12,9),(9,12),(4,12),(1,9),(1,4)], lo)
    c.line([(1,8),(1,4),(4,1),(9,1),(12,4),(12,9),(9,12),(4,12),(1,9)], G+5)
    c.line([(1,6),(1,4),(4,1),(9,1)], G+9)
    c.line([(2,7),(2,4),(4,2),(9,2),(11,4)], hi)
    c.line([(2,9),(4,11),(9,11),(11,9),(11,5)], mid)
    c.line((5,12,8,12), G+7)
    c.line((3,4,5,3), I+11)
    rows = _G[name]
    for v, color in [(1,INK),(0,I+11)]:
        for y, row in enumerate(rows):
            for x, dot in enumerate(row):
                if dot == '#':
                    c.dot((3+x, (14-len(rows))//2+y+v), color)
    return c.finish()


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
