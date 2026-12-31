"""Models of the player, the enemies and the bosses."""
from r3 import *
from ramps import ramp, color
from fxnoise import fbm
X=lambda f:(lambda p:f(np.stack([abs(p[...,0]),p[...,1],p[...,2]],-1)))
def slab(profile,y0,th,z0,z1,dy=0.,sx=0.):
    """A fin: a convex outline profile(z)->(back,front) with thickness, tilted by dy and swept by sx."""
    def d(p):
        z=p[...,2]-z0; b,f=profile(np.clip(z,0,z1)); x=p[...,0]+z*sx; y=p[...,1]-(y0+z*dy)
        return np.maximum(np.maximum(np.maximum(b-x,x-f),abs(y)-th*(1.2-.7*np.clip(z/z1,0,1))),np.maximum(-z,z-z1))*.55
    return d
def groove(v,t,freq,w=.10,dark=.5,lift=.12):
    q=(t*freq)%1; v=np.where(q<w,v*dark,v); return np.where((q>=w)&(q<2*w),v+lift,v)
def hero(flap=0.,gun=0.):
    spine=tube([(-1.55,.16,0),(-.9,.20,0),(.05,.10,0),(1.05,-.06,0),(1.75,-.16,0)],[.13,.33,.42,.29,.07],.14)
    hull=join(.10,spine,ell((-.2,-.10,0),(1.15,.30,.44)))
    chin=join(.08,ell((.85,-.24,0),(.75,.15,.20)),ell((-.2,-.32,0),(1.0,.16,.30)))
    bill=tube([(1.6,-.15,0),(2.35,-.24,0)],[.075,.018]); canopy=ell((.60,.24,0),(.44,.20,.20),rz(-.17)); frame=both(ell((.60,.24,0),(.47,.225,.225),rz(-.17)),box((.52,.3,0),(.035,1,1)))
    fin=slab(lambda z:(-.95-z*.42,.42-z*.62),.0,.075,.30,1.62,.20+flap,0.); tip=both(slab(lambda z:(-1.02-z*.42,.48-z*.62),.0,.10,.30,1.70,.20+flap),lambda p:-(p[...,2]-1.62))
    edge=both(slab(lambda z:(-.95-z*.42,.50-z*.62),.0,.10,.30,1.62,.20+flap),lambda p:-(p[...,0]-(.36-(p[...,2]-.30)*.62)))
    dors=lambda p:np.maximum(np.maximum(abs(p[...,0]+.85+(p[...,1]-.2)*.95)-(.62-(p[...,1]-.2)*.52),abs(p[...,2])-.05),np.maximum(.1-p[...,1],p[...,1]-1.12))*.6
    dedge=lambda p:np.maximum(np.maximum(abs(p[...,0]+.85+(p[...,1]-.2)*.95-(.62-(p[...,1]-.2)*.52))-.07,abs(p[...,2])-.085),np.maximum(.2-p[...,1],p[...,1]-1.16))*.6
    tail=X(lambda p:p[...,0]*0+9); tailf=[lambda p,s=s:np.maximum(np.maximum(abs(p[...,1]-.14-s*(-1.35-p[...,0])*.75)-.12,abs(p[...,2])-.05),np.maximum(-2.05-p[...,0],p[...,0]+1.35))*.6 for s in(1,-1)]
    pod=join(.03,cap((-1.15,-.12,.50),(.10,-.16,.56),.21,.17),ell((.15,-.16,.56),(.28,.12,.12))); noz=torus((-1.28,-.12,.50),.17,.07,0); glow=ell((-1.33,-.12,.50),(.12,.14,.14))
    barrel=cap((.2,-.34,.52),(1.15+gun,-.36,.44),.075,.055); muzz=cap((1.08+gun,-.36,.44),(1.25+gun,-.36,.43),.09,.08); gill=mirror(ell((.98,.02,.22),(.13,.06,.08)))
    return [(hull,'ivory'),(chin,'steel'),(bill,'gold'),(canopy,'glass'),(frame,'gold'),(mirror(fin),'teal'),(mirror(tip),'gold'),(mirror(edge),'gold'),(dors,'teal'),(dedge,'gold'),(tailf[0],'teal'),(tailf[1],'teal'),
            (mirror(pod),'crimson'),(mirror(noz),'gold'),(mirror(glow),'fire'),(mirror(barrel),'steel'),(mirror(muzz),'gold'),(gill,'fire')]
def hero_skin(v,p,m,w):
    m=np.array(m)[w]; x,y,z=p[...,0],p[...,1],abs(p[...,2])
    v=np.where(m=='ivory',groove(v,x+y*.55+z*.3,2.6,.10,.55,.08),v); v=np.where((m=='ivory')&(abs(y-.02-x*-.08)<.045)&(x<.9),.30,v)
    r=np.arctan2(z-.1,x+1.6)*13+0; v=np.where((m=='teal')&(z>.3),groove(v*.92,r/3.0,1,.17,.52,.16)+.10*(z-.8),v)
    v=np.where((m=='teal')&(z<=.3),groove(v*.95+.05,(x*.55+y),4.2,.2,.55,.14),v); return np.where(m=='crimson',groove(v,x,2.9,.12,.45,.10),v)
def beetle(t=0.):
    shell=cut(ell((.12,.05,0),(1.08,.80,.84)),box((0,-.78,0),(3,.72,3)),.05); split=both(ell((.12,.05,0),(1.12,.84,.88)),box((.35,.4,0),(1.2,.6,.04)))
    rim=both(ell((.12,.03,0),(1.14,.86,.90)),box((.1,-.045,0),(3,.055,3))); neck=both(ell((.1,.05,0),(1.12,.84,.88)),box((-.42,.4,0),(.055,.52,2)))
    belly=ell((.15,-.12,0),(.88,.42,.62)); belt=[(both(ell((.15,-.12,0),(.91,.45,.65)),box((x,-.4,0),(.05,.4,1))),'steel') for x in(-.25,.15,.55)]
    head=join(.08,ell((-.98,-.02,0),(.38,.34,.40)),ell((-1.18,-.12,0),(.24,.20,.28))); horn=tube([(-1.12,.18,0),(-1.62,.38,0),(-1.86,.80,0),(-1.80,1.05,0)],[.17,.13,.08,.02],.05)
    prong=tube([(-1.60,.42,0),(-1.98,.50,0)],[.08,.02]); jaw=tube([(-1.22,-.20,.18),(-1.66,-.30,.22),(-1.84,-.12,.08)],[.10,.08,.02],.03)
    a=.65*np.sin(t); w=slab(lambda z:(-.30-z*.1,.52+z*.28),.62,.035,.25,1.25,.55+a*.8)
    legs=[(mirror(tube([(x,-.30,.35),(x-.16,-.58,.62),(x+.08,-.92,.55)],[.10,.075,.025])),'steel') for x in(-.55,.05,.65)]
    return [(shell,'crimson'),(split,'gold'),(rim,'gold'),(neck,'gold'),(belly,'fire'),(head,'steel'),(horn,'gold'),(prong,'gold'),(mirror(jaw),'gold'),(mirror(ell((-1.20,.08,.26),(.13,.12,.10))),'fire'),(mirror(w),'glass')]+belt+legs
def beetle_skin(v,p,m,w):
    m=np.array(m)[w]; x,y,z=p[...,0],p[...,1],abs(p[...,2]); dots=((x*3.1+.3)%1-.5)**2+((np.arctan2(z,y+.1)*2.6)%1-.5)**2
    v=np.where((m=='crimson')&(x>-.36),np.where(dots<.05,v*.45,v),v); return np.where(m=='glass',groove(v+.1,np.arctan2(z-.2,x+.6)*2.6,1,.2,.6,.1),v)
def jelly(t=0.):
    s=1+.09*np.sin(t); q=2-s
    dome=cut(ell((0,.25,0),(1.0*s,.86*q,1.0*s)),ell((0,-.32,0),(.88*s,.66,.88*s)),.06); rimt=torus((0,-.03,0),.93*s,.075); crown=both(ell((0,.25,0),(1.05*s,.91*q,1.05*s)),torus((0,.72,0),.56,.055))
    top=ell((0,1.14*q,0),(.13,.17,.13)); core=ell((0,-.02,0),(.42,.30,.42))
    P=[(dome,'violet'),(core,'fire'),(rimt,'gold'),(crown,'gold'),(top,'fire')]
    for i in range(8):
        a=i*np.pi/4+.2; x,z=.76*np.cos(a)*s,.76*np.sin(a)*s; w=lambda k:.17*np.sin(t+k*1.2+i*.8); L=1.25+.35*(i%2)
        P.append((tube([(x,-.05,z),(x*.95+w(1),-.35*L,z*.95),(x*.8+w(2),-.75*L,z*.8),(x*.75+w(3),-1.15*L,z*.7)],[.085,.075,.06,.025],.05),'violet' if i%2 else 'pink'))
    return P
def jelly_skin(v,p,m,w):
    m=np.array(m)[w]; a=np.arctan2(p[...,2],p[...,0]); u=np.where(m=='violet',groove(v*.95,a*1.9,1,.12,.62,.16),v); y=p[...,1]
    d=((a*1.9)%1-.55)**2+((y*2.6)%1-.5)**2; return np.where((m=='violet')&(d<.035)&(y>.05),1.0,u)
def dragonfly(t=0.):
    ab=tube([(-.35,.05,0),(.5,.10,0),(1.3,.02,0),(2.1,-.14,0)],[.20,.15,.115,.09],.05); th=ell((-.55,.08,0),(.44,.34,.34)); head=ell((-1.12,.0,0),(.27,.26,.34)); sting=tube([(2.05,-.14,0),(2.55,-.30,0)],[.10,.015])
    a=.75*np.sin(t); f=slab(lambda z:(-.92+z*.05,-.42+z*.16),.30,.03,.18,1.9,.38+a); b=slab(lambda z:(-.40+z*.2,.12+z*.34),.30,.03,.18,1.6,.30-a)
    gun=cap((-.35,-.30,.0),(-1.15,-.36,.0),.13,.08); legs=[(mirror(tube([(x,-.15,.2),(x-.15,-.5,.35),(x+.05,-.72,.3)],[.06,.045,.015])),'steel') for x in(-.65,-.2)]
    return [(ab,'green'),(th,'steel'),(head,'green'),(mirror(ell((-1.22,.08,.22),(.20,.21,.16))),'fire'),(sting,'gold'),(mirror(f),'glass'),(mirror(b),'glass'),(gun,'gold')]+legs
def fly_skin(v,p,m,w):
    m=np.array(m)[w]; x=p[...,0]; v=np.where((m=='green')&(x>-.3),groove(v,x,2.7,.20,.35,.12),v); return np.where(m=='glass',groove(v+.12,abs(p[...,2]),2.4,.16,.6,.1),v)
def leaper(t=0.):
    b=join(.12,tube([(-1.25,-.04,0),(-.4,.06,0),(.6,.05,0),(1.35,.02,0)],[.13,.42,.33,.12],.12),ell((-.55,0,0),(.75,.42,.34))); mouth=ell((-1.35,-.16,0),(.55,.11,.5),rz(.12))
    tl=lambda p:np.maximum(np.maximum(abs(abs(p[...,1])-(p[...,0]-1.25)*.62)-.17,abs(p[...,2])-.05),np.maximum(1.2-p[...,0],p[...,0]-2.05))*.6
    df=lambda p:np.maximum(np.maximum(abs(p[...,0]-.10-(p[...,1]-.3)*.8)-(.62-(p[...,1]-.3)*.55),abs(p[...,2])-.045),np.maximum(.25-p[...,1],p[...,1]-1.05))*.6
    pf=slab(lambda z:(-.35+z*.35,.28+z*.62),-.08,.04,.22,1.05,-.35+.25*np.sin(t)); 
    T=[(cap((-1.42+k*.17,-.02-.02*k,z),(-1.46+k*.17,-.22-.02*k,z),.055,.01),'ivory') for k in range(4) for z in(.12,-.12)]
    return [(cut(b,mouth,.03),'blue'),(both(ell((-.9,-.14,0),(.4,.13,.26)),b),'crimson'),(tl,'gold'),(df,'gold'),(mirror(pf),'gold'),(mirror(ell((-.88,.17,.30),(.13,.13,.09))),'fire'),(both(join(0,ell((-.42,0,0),(.13,.50,.44))),box((-.42,0,0),(.05,1,1))),'gold')]+T
def leap_skin(v,p,m,w):
    m=np.array(m)[w]; x,y=p[...,0],p[...,1]; q=((x*3.2+np.floor(y*5.2)%2*.5)%1-.5)**2+((y*5.2)%1-.1)**2; v=np.where(m=='blue',v*1.0+.30*np.clip(-y-.05,0,1),v)
    v=np.where((m=='blue')&(x>-.4)&(abs(q-.22)<.06),v*.55,v); return np.where(m=='gold',groove(v,np.arctan2(y,x-.3)*2.8,1,.2,.5,.1),v)
def mask(op=0.):
    f=join(.10,ell((0,.12,0),(.82,.98,.52)),ell((0,-.62,.10),(.50,.42,.40))); eye=X(ell((.32,.16,.50),(.21,.13+.04*op,.25),rz(.18))); mo=ell((0,-.60-.05*op,.50),(.30,.07+.17*op,.30))
    nose=tube([(0,.36,.46),(0,-.18,.72)],[.075,.13]); br=X(tube([(.06,.38,.54),(.36,.52,.46),(.66,.36,.28)],[.09,.11,.07],.04)); horn=X(tube([(.52,.78,0),(.92,1.12,.05),(1.02,1.58,.10)],[.21,.15,.03],.06))
    crest=both(ell((0,.12,0),(.90,1.07,.60)),box((0,.84,0),(2,.085,2))); gem=ell((0,.84,.44),(.14,.18,.12)); ring=X(lambda p:torus((.86,-.30,.02),.17,.055,2)(p))
    return [(cut(f,join(0,eye,mo),.03),'stone'),(ell((0,-.1,.02),(.62,.80,.34)),'fire'),(nose,'stone'),(br,'gold'),(horn,'gold'),(crest,'gold'),(gem,'fire'),(ring,'gold')]
def mask_skin(v,p,m,w):
    m=np.array(m)[w]; c=abs(fbm(p*2.3+11)-.5); y=p[...,1]; v=np.where((m=='stone')&(c<.025),v*.45,v); return np.where((m=='stone')&(y<-.05)&(y>-.38)&(abs(p[...,0])>.3),groove(v,y,7,.35,.6,0),v)
def missile():
    return [(tube([(-.8,0,0),(.55,0,0),(1.0,0,0)],[.24,.24,.03]),'ivory'),(both(tube([(-.8,0,0),(.55,0,0),(1.0,0,0)],[.26,.26,.05]),box((.45,0,0),(.16,1,1))),'crimson'),
    (box((-.7,0,0),(.26,.55,.05),.01),'steel'),(box((-.7,0,0),(.26,.05,.55),.01),'steel'),(ell((-1.05,0,0),(.22,.16,.16)),'fire')]
def crab(t=0.,c=0.):
    """Boss: a hermit crab that carries a drowned shrine. Faces left."""
    P=[]; g=max(0.,c)*.9
    sh=join(.12,ell((-.1,0,0),(1.25,.52,.95)),ell((-.85,-.05,0),(.6,.36,.7))); P.append((sh,'crimson')); P.append((ell((-.15,-.30,0),(1.0,.34,.75)),'gold'))
    P.append((both(ell((-.1,0,0),(1.29,.56,.99)),box((0,-.05,0),(3,.045,3))),'gold'))
    for s in(-.95,-.45,.1,.65): P.append((mirror(ell((s,.34,.55),(.13,.11,.13))),'gold'))
    for k,x in enumerate((-.35,.25,.85)):
        l=.12*np.sin(t+k*2.1); z=.75
        P.append((tube([(x,-.15,z),(x+.12+k*.12,.30+l,z+.55),(x+.22+k*.2,-.55,z+.95),(x+.12+k*.22,-1.45+max(l,0),z+1.0)],[.17,.15,.115,.03]),'crimson'))
        P.append((ell((x+.12+k*.12,.30+l,z+.55),(.19,.19,.19)),'gold')); P.append((ell((x+.22+k*.2,-.55,z+.95),(.15,.15,.15)),'gold'))
        P.append((tube([(x+.1,-.15,-z),(x+.3+k*.12,.35-l,-z-.5),(x+.5+k*.2,-.5,-z-.8),(x+.45+k*.22,-1.3,-z-.8)],[.16,.14,.11,.03]),'crimson'))
    P.append((tube([(-.95,-.1,.6),(-1.6,-.42,1.0),(-2.0,.12+c,1.05)],[.2,.19,.21]),'crimson')); P.append((ell((-1.6,-.42,1.0),(.24,.24,.24)),'gold'))
    claw=join(0,both(ell((-2.35,.52+c,1.05),(.58,.38,.32),rz(-.55)),lambda p:-((p[...,1]-.60-c)+(p[...,0]+2.55)*.45)*.9+.03),both(ell((-2.30,.44+c-g,1.05),(.55,.34,.28),rz(-.55+g*1.6)),lambda p:((p[...,1]-.60-c+g)+(p[...,0]+2.55)*(.45+g*1.3))*.8+.05)); P.append((claw,'crimson'))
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
def crab_skin(v,p,m,w):
    m=np.array(m)[w]; x,y,z=p[...,0],p[...,1],p[...,2]; n=fbm(p*5+3)
    v=np.where(m=='crimson',v*(.80+.45*n),v); d=((x*4)%1-.5)**2+((abs(z)*4)%1-.5)**2; v=np.where((m=='crimson')&(d<.05)&(y>-.2),v+.25,v)
    v=np.where((m=='teal')&(y>1.85),groove(groove(v,x,5.5,.18,.62,.10),y,6.5,.16,.62,.06),v); c=abs(fbm(p*2.7+9)-.5)
    v=np.where(m=='stone',np.where(c<.03,v*.5,v)*(.8+.4*n),v); return np.where((m=='stone')&(y>.85)&(y<1.6),groove(v,np.arctan2(z,x)*9,1,.35,.7,0),v)
def angler(op=0.,sw=0.):
    """Boss: an angler airship. Faces left. op opens the mouth, sw swings the tail."""
    hull=lambda g:join(.25,ell((0,0,0),(1.5+g,1.05+g,.95+g)),ell((1.1,.05,0),(1.0+g,.6+g,.55+g)))
    q=-.28-.04*op; h=.22+.24*op; mouth=ell((-1.35,q,0),(1.12,h,1.2),rz(.12)); lm=ell((-1.35,q,0),(1.22,h+.10,1.3),rz(.12))
    P=[(cut(hull(0),mouth,.05),'violet'),(ell((-.25,-.36,0),(.42,.30,.5)),'fire'),(both(cut(hull(.055),mouth),lm),'gold')]
    for k in range(9):
        z=-.72+k*.18; x=-1.26+z*z*1.0
        for s in(1,-1): P.append((cap((x+.06,q+s*(h*.96),z),(x-.02,q+s*(h*.96-.25),z),.085,.012),'ivory'))
    P+=[(ell((-.52,.52,.64),(.33,.33,.25)),'gold'),(ell((-.60,.54,.75),(.24,.24,.21)),'fire'),(ell((-.70,.55,.93),(.07,.15,.06)),'dark')]
    P+=[(tube([(-.4,.95,0),(-.8,1.55,0),(-1.5,1.75,0),(-2.0,1.45,0)],[.10,.07,.055,.05],.1),'steel'),(ell((-2.05,1.25,0),(.27,.29,.27)),'fire'),(torus((-2.05,1.46,0),.14,.055),'gold'),(ell((-2.05,.93,0),(.09,.07,.09)),'gold')]
    for x,q in((-.15,.55),(.20,.66),(.55,.66),(.9,.55),(1.2,.42)): P.append((tube([(x,.75,0),(x+.36,.95+q,0)],[.12,.02]),'gold'))
    P.append((lambda p:np.maximum(np.maximum(abs(p[...,2])-.03,abs(p[...,0]-.65)-.75),np.maximum(p[...,1]-1.38+abs(p[...,0]-.5)*.3,.6-p[...,1]))*.7,'pink'))
    for u in(1,-1): P.append((lambda p,u=u:np.maximum(np.maximum(abs(p[...,1]-(.05+(p[...,0]-1.75)*u*.80))-(.10+.16*(p[...,0]-1.75)),abs(p[...,2]-sw*(p[...,0]-1.8))-.05),np.maximum(1.72-p[...,0],p[...,0]-2.75))*.55,'pink'))
    P.append((slab(lambda z:(.20+z*.35,.85+z*.55),-.25,.05,.80,.95,-.35),'pink')); P.append((both(slab(lambda z:(.12+z*.35,.95+z*.55),-.25,.08,.80,1.02,-.35),lambda p:-(p[...,2]-1.70)),'gold'))
    for x in(.35,.85,1.3): P.append((both(hull(.035),box((x,0,0),(.035,2,2))),'gold'))
    P.append((join(0,box((.35,-1.15,0),(.62,.17,.26),.08),cap((-.35,-1.2,.0),(-.75,-1.24,.0),.10,.08)),'steel')); P.append((both(box((.35,-1.10,0),(.64,.05,.29),.02),box((.35,-1.1,0),(3,3,3))),'fire'))
    return P
def angler_skin(v,p,m,w):
    m=np.array(m)[w]; x,y,z=p[...,0],p[...,1],p[...,2]; a=np.arctan2(y,abs(z)+.1)
    q=((x*2.9+np.floor(a*3.2)%2*.5)%1-.5)**2+((a*3.2)%1-.1)**2; v=np.where((m=='violet')&(abs(q-.24)<.055)&(x>-.55),v*.62,v); n=fbm(p*1.6+5)
    v=np.where((m=='violet')&(n>.60)&(y>0),v*.70,v); v=np.where((m=='violet')&(y<-.25),v+.13,v); return np.where(m=='pink',groove(v*.95,np.where(x>1.7,np.arctan2(y-.05,x-1.3)*4.4,x*3.4),1,.22,.5,.10),v)
def tone(om,ov,gain=1.12,gamma=1.12):
    s=om!=None
    for m in set(om[s]):
        q=(om==m)
        if m in('fire',) or q.sum()<6: continue
        hi=np.percentile(ov[q],97); ov[q]=np.clip(ov[q]/max(hi,.45)*.97,0,1)**gamma*gain
    return om,ov
def draw(parts,size,skin=None,k=14,**kw):
    kw.setdefault('amb',.20); kw.setdefault('rim',.65); kw.setdefault('spec',.75); return color(*tone(*render(parts,size,bump=skin,**kw)),k=k)
