from r3 import *
def ray(t=0.):
    """The player's craft: a living glider, half manta ray, half racing ship. Faces right."""
    flap=.42*np.sin(t)
    body=join(.18,ell((0,0,0),(1.25,.33,.46)),ell((.75,-.02,0),(.75,.23,.34)),ell((-.75,.05,0),(.8,.2,.26)))
    head=ell((1.0,.02,0),(.62,.2,.3))
    wing=tube([(.55,.02,.25),(.1,.10+flap*.4,.95),(-.55,.05+flap,1.65),(-1.15,-.02+flap*1.3,2.05)],[.20,.17,.10,.03],.12)
    web=both(ell((-.15,.05+flap*.4,.7),(1.0,.13,1.0)),box((-.2,0,.8),(1.2,.6,.9)))
    horn=tube([(1.25,-.05,.22),(1.62,-.10,.30),(1.95,-.02,.24)],[.10,.075,.03],.05)
    fin=tube([(-.55,.2,0),(-.95,.62,0),(-1.35,.92,0)],[.16,.10,.02],.05)
    tail=tube([(-1.2,.08,0),(-1.7,.05-flap*.2,0),(-2.3,-.05-flap*.5,0)],[.12,.07,.025],.05)
    pod=cap((-.95,-.2,.42),(.15,-.24,.46),.15,.12)
    return [(body,'ivory'),(mirror(join(.15,wing,web)),'teal'),(mirror(horn),'gold'),(fin,'teal'),(tail,'ivory'),(mirror(pod),'steel'),
            (mirror(ell((-1.05,-.2,.42),(.2,.1,.1))),'fire'),(ell((.78,.17,0),(.36,.17,.2)),'glass'),(mirror(ell((1.18,.07,.24),(.1,.06,.06))),'fire'),
            (torus((-.2,0,0),.0,.0,0),'gold'),(both(ell((.28,0,0),(1.2,.35,.48)),box((.28,0,0),(.05,1,1))),'gold')]
def beetle(t=0.):
    """Armoured shell on top, soft glowing belly underneath: skip a shot into it. Faces left."""
    shell=cut(ell((.1,.05,0),(1.05,.72,.8)),box((0,-.75,0),(3,.7,3)),.05)
    seam=both(ell((.1,.05,0),(1.09,.76,.84)),box((.2,.4,0),(2,.45,.035)))
    band=both(ell((.1,.05,0),(1.08,.75,.83)),box((-.32,.4,0),(.05,.47,2)))
    belly=ell((.12,-.1,0),(.85,.34,.6)); head=ell((-.95,-.02,0),(.36,.3,.36))
    h1=tube([(-1.1,.15,.0),(-1.5,.42,0),(-1.62,.85,0)],[.14,.10,.03],.05)
    m=tube([(-1.2,-.12,.16),(-1.55,-.16,.2),(-1.72,-.02,.08)],[.08,.06,.02],.03)
    a=.5+.6*np.sin(t); wing=ell((.7,.55+.3*np.sin(a),.75),(.85,.04,.34),rz(a)@rx(.6))
    legs=[(mirror(tube([(x,-.25,.3),(x-.12,-.55,.5),(x+.1,-.78,.45)],[.07,.05,.025])),'steel') for x in(-.45,.1,.6)]
    return [(shell,'crimson'),(seam,'gold'),(band,'gold'),(belly,'fire'),(head,'steel'),(h1,'gold'),(mirror(m),'gold'),(mirror(ell((-1.2,.07,.2),(.09,.09,.09))),'fire'),(mirror(wing),'glass')]+legs
def jelly(t=0.):
    s=1+.08*np.sin(t)
    dome=cut(ell((0,.25,0),(.95*s,.8/s,.95*s)),ell((0,-.25,0),(.85*s,.62,.85*s)),.06)
    core=ell((0,.12,0),(.36,.32,.36)); rimt=torus((0,-.02,0),.88*s,.07)
    P=[(dome,'violet'),(core,'fire'),(rimt,'gold')]
    for i in range(6):
        a=i*np.pi/3+.3; x,z=.6*np.cos(a),.6*np.sin(a); w=lambda k:.16*np.sin(t+k*1.3+i)
        P.append((tube([(x,-.05,z),(x*.9+w(1),-.55,z*.9),(x*.8+w(2),-1.05,z*.8),(x*.7+w(3),-1.5-.1*(i%2),z*.7)],[.085,.07,.055,.025],.05),'violet'))
    return P
def crab(t=0.,big=False):
    """Boss: a hermit crab that carries a drowned shrine. Faces left."""
    P=[]
    sh=join(.12,ell((-.1,0,0),(1.25,.52,.95)),ell((-.85,-.05,0),(.6,.36,.7))); P.append((sh,'crimson'))
    P.append((both(ell((-.1,0,0),(1.29,.56,.99)),box((0,-.05,0),(3,.045,3))),'gold'))
    for s in(-.95,-.45,.1,.65): P.append((mirror(ell((s,.34,.55),(.13,.11,.13))),'gold'))
    for k,x in enumerate((-.35,.25,.85)):
        l=.12*np.sin(t+k*2.1); z=.75
        P.append((tube([(x,-.15,z),(x+.12+k*.12,.30+l,z+.55),(x+.22+k*.2,-.55,z+.95),(x+.12+k*.22,-1.45+max(l,0),z+1.0)],[.17,.15,.115,.03]),'crimson'))
        P.append((ell((x+.12+k*.12,.30+l,z+.55),(.19,.19,.19)),'gold')); P.append((ell((x+.22+k*.2,-.55,z+.95),(.15,.15,.15)),'gold'))
        P.append((tube([(x+.1,-.15,-z),(x+.3+k*.12,.35-l,-z-.5),(x+.5+k*.2,-.5,-z-.8),(x+.45+k*.22,-1.3,-z-.8)],[.16,.14,.11,.03]),'crimson'))
    c=.1*np.sin(t)
    P.append((tube([(-.95,-.1,.6),(-1.6,-.42,1.0),(-2.0,.12+c,1.05)],[.2,.19,.21]),'crimson')); P.append((ell((-1.6,-.42,1.0),(.24,.24,.24)),'gold'))
    claw=cut(ell((-2.35,.52+c,1.05),(.55,.36,.3),rz(-.55)),box((-2.72,.72+c,1.05),(.62,.055,1),0,rz(-.42)),.02); P.append((claw,'crimson'))
    P.append((tube([(-2.05,.35+c,1.33),(-2.4,.7+c,1.36),(-2.75,1.02+c,1.2)],[.05,.06,.02]),'gold'))
    P.append((tube([(-.9,-.1,-.6),(-1.5,-.3,-.9),(-1.95,0-c,-.9)],[.17,.16,.18]),'crimson')); P.append((cut(ell((-2.2,.25-c,-.9),(.42,.28,.25),rz(-.4)),box((-2.5,.38-c,-.9),(.5,.045,1),0,rz(-.3))),'crimson'))
    P.append((mirror(tube([(-1.2,.15,.22),(-1.42,.5,.26)],[.07,.05])),'crimson')); P.append((mirror(ell((-1.45,.58,.27),(.13,.13,.13))),'fire'))
    P.append((ell((-1.38,-.08,0),(.16,.1,.34)),'fire'))
    # shrine
    P.append((box((.12,.62,0),(.95,.10,.8),.02),'stone')); P.append((box((.12,.78,0),(.82,.08,.68),.02),'stone'))
    for x in(-.52,-.1,.34,.76):
        P.append((mirror(cap((x,.85,.52),(x,1.62,.52),.095,.08)),'stone')); P.append((mirror(box((x,1.64,.52),(.13,.05,.13),.01)),'stone'))
    P.append((box((.12,1.2,0),(.5,.42,.34)),'dark')); P.append((ell((.12,1.18,.3),(.2,.24,.12)),'fire'))
    P.append((box((.12,1.76,0),(.88,.08,.72),.02),'stone'))
    roof=lambda p:np.maximum(np.maximum((abs(p[...,2])*.62+(p[...,1]-2.28)*.8),abs(p[...,0]-.12)-.92),1.83-p[...,1])*.8
    P.append((roof,'teal')); P.append((cap((-.85,2.27,0),(1.09,2.27,0),.055,.055),'gold')); P.append((mirror(ell((-.85,2.36,0),(.09,.14,.09))),'gold')); P.append((mirror(ell((1.09,2.36,0),(.09,.14,.09))),'gold'))
    return P
def face():
    """Drowned colossus: a stone head, seen three quarters."""
    sk=join(.22,ell((0,.25,0),(.95,1.15,1.0)),ell((0,-.55,.22),(.66,.72,.66)),ell((0,-1.05,.42),(.3,.24,.26)))
    brow=mirror(lambda p:tube([(0,.36,1.0),(.38,.46,.92),(.75,.32,.62)],[.10,.12,.08],.05)(np.stack([abs(p[...,0]),p[...,1],p[...,2]],-1)))
    X=lambda f:(lambda p:f(np.stack([abs(p[...,0]),p[...,1],p[...,2]],-1)))
    sock=X(ell((.36,.14,1.0),(.25,.14,.2))); lid=X(ell((.35,.12,.80),(.21,.115,.14)))
    nose=join(.08,cap((0,.36,.98),(0,-.2,1.26),.085,.14),X(ell((.13,-.24,1.1),(.1,.08,.1))))
    lips=join(.03,X(tube([(0,-.52,1.05),(.16,-.52,1.0),(.3,-.57,.85)],[.075,.065,.03],.02)),X(tube([(0,-.66,1.03),(.15,-.67,.98),(.28,-.61,.85)],[.08,.07,.03],.02)))
    skull=join(.10,cut(sk,sock,.10),brow,nose); 
    crown=both(ell((0,.32,0),(1.05,1.22,1.1)),box((0,1.02,0),(2,.17,2))); band=X(lambda p:ell((.5,1.02,.92),(.1,.13,.1))(p))
    ear=X(ell((.95,.0,.0),(.13,.34,.2))); neck=cap((0,-1.0,-.2),(0,-2.4,-.3),.56,.75); sh=X(tube([(0,-2.1,-.3),(1.3,-2.4,-.3),(2.0,-3.2,-.3)],[.6,.6,.5],.3))
    return [(join(.05,skull,lid,lips),'stone'),(crown,'stone'),(band,'stone'),(ear,'stone'),(join(.2,neck,sh),'stone')]
