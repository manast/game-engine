"""Generates all artwork of Skipstone: python3 games/skipstone/art/make_art.py games/skipstone

Everything is computed. Needs NumPy and Pillow.
It writes data/shared and data/stage1, stage2 and so on, and then runs make_pack.py.
"""
import glob, multiprocessing as mp, os, pickle, struct, sys
os.environ.setdefault('OMP_NUM_THREADS','1')
import numpy as np
from PIL import Image
import scenery as S, scenery2, scenery3, scenery4, storm, furnace, shrine
from fx import *
from ramps import enamel
import ship, foes, ground, bosses, sparks, label, ending, rounds, reaches, arsenal
import wreck, wreck_fx
import bomb, bomb_fx
from letters import SMALL, SMALL_WIDTHS, small, logo, key, banner, banner_layout
OUT=sys.argv[1]; RM=S.RM; RGB=S.palette(0).astype(int)*255//63
def index(o):
    h,w=o.shape[:2]; r=np.zeros((h,w),np.uint8); m=o[...,3]>0; f=RM['ivory'][0]
    if m.any(): d=((o[m][:,None,:3].astype(int)-RGB[None,f:])**2*np.array([3,4,2])).sum(-1); r[m]=d.argmin(1)+f
    return r
def reflect(o,k=.5):
    s=Image.fromarray(o).transpose(Image.FLIP_TOP_BOTTOM); q=np.array(s.resize((s.width,int(s.height*k)),Image.NEAREST))
    q[...,:3]=(q[...,:3]*np.array([.60,.72,.78])+np.array([4,14,24])).astype(np.uint8); p=index(q); p[2::4]=np.roll(p[2::4],1,1); return p
FONT={'0':'01110100011001110101110011000101110','1':'00100011000010000100001000010001110','2':'01110100010000100010001000100011111','3':'11110000010000101110000010000111110','4':'00010001100101010010111110001000010','5':'11111100001111000001000011000101110','6':'00110010001000011110100011000101110','7':'11111000010001000100010000100001000','8':'01110100011000101110100011000101110','9':'01110100011000101111000010001001100'}
def digit(s):
    o=np.zeros((9,7,4),np.uint8); c=ramp('gold',10); b=np.array([int(q) for q in s]).reshape(7,5); g=np.pad(b,1)
    for y in range(9):
        for x in range(7):
            if g[y,x]: o[y,x,:3]=c[9 if y<5 else 7]; o[y,x,3]=255
            elif g[max(0,y-1):y+2,max(0,x-1):x+2].any(): o[y,x,:3]=(10,10,30); o[y,x,3]=255
    return o
def rgba(p):
    """A picture made of palette steps as colors, for the mirrors."""
    o=np.zeros(p.shape+(4,),np.uint8); o[...,:3]=RGB[p]; o[...,3]=(p>0)*255; return o
# Texts are put together from letters: whole pictures took 20 KB more.
TITLES=('STAGE 1','STAGE 2','STAGE 3','STAGE 4','STAGE 5','STAGE 6','STAGE 7','STAGE 8','WARNING','STAGE CLEAR','GAME OVER','PRESS FIRE','HOW TO PLAY','HIGH SCORES','NEW HIGH SCORE')
BIG=sorted(set(''.join(TITLES))-{' '})
# (name, pictures, origin). Origin None is the centre.
L=[('HERO',[lambda t=t:ship.ship(t) for t in ship.BANKS],ship.ORIGIN),
 ('HERO_MIRROR',[lambda t=t:reflect(rgba(ship.ship(t)),.5) for t in ship.BANKS],None),
 ('GUN',[lambda i=i:ship.gun(i) for i in range(3)],(0,2)),('FLAME',[lambda i=i:ship.flame(i) for i in range(6)],(14,3)),('FLASH',[lambda i=i:ship.muzzle(i) for i in(0,1)],(2,4)),
 ('BEETLE',[lambda i=i:foes.beetle(i) for i in range(3)],None),('JELLY',[lambda i=i:foes.jelly(i) for i in range(3)],None),('JELLY_MIRROR',[lambda:reflect(rgba(foes.jelly(0)))],None),
 ('DRAGONFLY',[lambda i=i:foes.dragonfly(i) for i in range(2)],None),('LEAPER',[lambda i=i:foes.leaper(i) for i in range(3)],None),('MASK',[lambda i=i:foes.mask(i) for i in range(2)],None),
 ('TORTOISE',[lambda i=i:ground.tortoise(i) for i in range(4)],(None,30)),('COBRA',[lambda i=i:ground.cobra(i) for i in range(4)],(None,35)),('LION',[lambda i=i:ground.lion(i) for i in range(4)],(None,28)),('SHELL',[lambda i=i:ground.shell(i) for i in range(2)],None),
 ('MISSILE',[lambda i=i:foes.missile(i) for i in range(12)],None),
 ('ORB',[lambda s=s:orb(s) for s in(9,7)],None),
 ('GEM',[lambda n=n:sparks.gem(n) for n in sparks.ICONS],None),('RING',[lambda i=i:sparks.ring(i) for i in range(6)],None),('GLINT',[lambda i=i:glint(i) for i in range(4)],None),
 ('BURST',[lambda i=i:burst(i) for i in range(6)],None),('BUBBLE',[lambda i=i:bubble(i) for i in range(4)],None),('POD',[lambda i=i:ship.pod(i) for i in range(4)],None),
 ('SPLASH',[lambda i=i:splash(i) for i in range(4)],(None,21)),('BOOM',lambda:sparks.boom(40),None),('POP',lambda:sparks.boom(26,7,4),None),('PUFF',[lambda i=i:sparks.puff(i) for i in (1,2)],None),
 ('DIGIT',[lambda c=c:digit(FONT[c]) for c in '0123456789'],(0,0)),('LIFE',[ship.life],None),('BAR',[lambda n=n:np.hstack([segment(1)]*n) for n in(8,4,2,1)],(0,0)),('BAR_DARK',[lambda n=n:np.hstack([segment(0)]*n) for n in(8,4,2,1)],(0,0)),('FRONT',[lambda i=i:front(i) for i in range(4)],None),
 ('BIG',[lambda c=c:banner(c) for c in BIG],(0,None)),('SMALL',[lambda c=c:small(c) for c in SMALL],(0,None)),
 ('LOGO',[logo],None),('KEYS',[lambda i=i:key(i) for i in range(3)],None)]
def strips(f,n):
    """The picture of f as n pictures side by side. Only the one at the border of the screen has to be clipped, which is slow."""
    def one(i): p=f().copy(); e=np.linspace(0,p.shape[1],n+1).astype(int); p[:,:e[i]]=0; p[:,e[i+1]:]=0; return p
    return [lambda i=i:one(i) for i in range(n)]
WIDE=dict(RAFT=4,HARPOONER=3,SLAB=4,GOLEM=3)
L+=[(n,[g for q in f for g in strips(q,WIDE[n])],o) if n in WIDE else (n,f,o) for n,f,o in storm.SPRITES+furnace.SPRITES+shrine.SPRITES]
def molten(p):
    """A splash of lava: the picture p with fire in place of water."""
    g,f=RM['glass'],RM['fire2']; q=index(p) if p.ndim==3 else p.copy(); m=q>0; b=np.zeros(q.shape); c=RGB[q].sum(-1); b[m]=np.clip((c[m]-c[m].min())/max(1,np.ptp(c[m])),0,1); q[m]=(f[0]+8+np.round(b[m]*(f[1]-9))).astype(np.uint8); return q
L=[(n,[f[1],f[3],f[2]],o) if n=='WORM_HEAD' else (n,f[3:],o) if n=='GOLEM' else (n,f,o) for n,f,o in L]       # up, level with an open mouth, down; and one golem that waits
L.append(('EMBER',[lambda i=i:molten(splash(i)) for i in range(4)],(None,21)))
L += arsenal.SPRITES
L.append(('SPEED', [lambda n=n: sparks.speed_meter(n, index(digit(FONT[str(n)])))
                    for n in range(1, 6)], None))
for name, paint, frames in [('WRECK', wreck.hull, len(wreck.PITCH)), ('FIRE_TRAIL', wreck_fx.flame, 4),
                            ('SKID', wreck_fx.skid, 2),
                            ('WING_TIP', wreck_fx.wing_tip, 4),
                            ('SOOT', wreck_fx.smoke, 5), ('IMPACT', wreck_fx.impact, 5),
                            ('BOMB', bomb.shell, 4), ('BOMB_CORE', bomb_fx.core, 5)]:
    L.append((name, [lambda i=i, paint=paint: paint(i) for i in range(frames)], None))
L.extend([('BOMB_ICON', [bomb.icon], None), ('BOMB_WAVE', [bomb_fx.shock], None)])
BOSSES=dict(CRAB=(bosses.crab,46),ANGLER=(bosses.angler,70),GALLEON=(lambda i,_:storm.GALLEON[0](i),storm.GALLEON[1]),
 LADLE=(lambda i,_:furnace.LADLE[0](i),furnace.LADLE[1]),FOUNDER=(lambda i,_:furnace.FOUNDER[0](i),furnace.FOUNDER[1]),
 KOI=(lambda i,_:shrine.koi(i),64),FOX=(lambda i,_:shrine.fox(i),slice(24,97)))        # the picture of a pose, and the column between the front and the back
def moving(P,split):
    """Two masks, front and back, of what is not the same in all the poses P. Only that is stored once per pose. Gaps of a few pixels are filled, for longer runs."""
    d=(P[0]!=P[1])|(P[0]!=P[2]); g=d.copy()
    for k in range(1,5): g|=np.roll(d,k,1)
    e=g.copy()
    for k in range(1,5): e&=np.roll(g,-k,1)
    d|=e
    # The fox has a central eye flanked by two pendants.
    front=np.zeros_like(d)
    front[:,slice(split) if isinstance(split,int) else split]=True
    return d&front,d&~front
# One line per stage: the module with its scenery, and the enemies and bosses that it needs. An enemy may be in several stages.
# A scenery module has H, RM, _B, base(), chunk(k), ground() with 24 rows, or up to 32 if the foreground heaves, palette(t) for each of its PALETTES (4 if it does not say) and water_tables(), like scenery.py. RM and the sizes must be the same in all.
# The titles run on stage 1, so it has their pictures.
STAGES=[(S,'BEETLE JELLY JELLY_MIRROR DRAGONFLY LEAPER MASK TORTOISE COBRA LION SHELL LOGO KEYS CRAB ANGLER'.split()),
 (scenery2,'PETREL RAY BUOY SQUALL HARPOONER RAFT ANCHOR EEL_HEAD EEL_BODY EEL_TAIL GALLEON'.split()),
 (scenery3,'FIREBAT SKULL GOLEM SLAB BELLOWS WORM_HEAD WORM_BODY WORM_TAIL EMBER LADLE FOUNDER'.split()),
 (scenery4,'MOTH LANTERN DARTER LOTUS KOI FOX'.split())]
for name, (stages, _) in rounds.SHOTS.items():
    for stage in stages:
        if stage <= len(STAGES): STAGES[stage-1][1].append(name)
FOES=sorted({n for _,g in STAGES for n in g} | set(rounds.SHOTS)); L.sort(key=lambda e:e[0] in FOES)      # what all stages share comes first
SHAPED=dict(HERO=len(ship.BANKS),FRONT=4)       # sprites with a shape, beside the bosses
SHEET=20600                                     # bytes; see stage.c
TASKS=[('sky%d'%s,k) for s in range(len(STAGES)) for k in range(12)]+[(b,i) for b in BOSSES for i in range(3)]+[(n,i) for n,f,_ in L for i in(range(len(f)) if isinstance(f,list) else [-1])]
def job(t):
    """Renders one picture. With SKIP_ART_CACHE set to a directory, finished pictures are kept there."""
    c=os.environ.get('SKIP_ART_CACHE'); f=c and os.path.join(c,'%s.%d'%t)
    if c and os.path.exists(f): return pickle.load(open(f,'rb'))
    r=make(t)
    if c: pickle.dump(r,open(f,'wb'))
    return r
def make(t):
    n,i=t
    if n[:3]=='sky': return STAGES[int(n[3:])][0].chunk(i)
    if n in BOSSES: return BOSSES[n][0](i,i)
    f=dict((a,b) for a,b,_ in L)[n]; r=f() if i<0 else f[i](); ix=lambda o:index(o) if o.ndim==3 else o; return [ix(o) for o in r] if i<0 else ix(r)
SP=[]; ENDS=[]; WHOLE=[]
def add(name,p,ox=None,oy=None,box=None):
    """Cuts the empty border off, or keeps what is in the mask `box`, which the poses of one part share."""
    h,w=p.shape; ox=w//2 if ox is None else ox; oy=h//2 if oy is None else oy
    q=p if box is None else box; y=np.nonzero(q.any(1))[0]; x=np.nonzero(q.any(0))[0]; p=p[y[0]:y[-1]+1,x[0]:x[-1]+1]; ox-=x[0]; oy-=y[0]; p=np.pad(p,((0,0),(0,-p.shape[1]%4))); SP.append((name,p,int(ox),int(oy)))
def pieces(p):
    """Splits a picture with large holes into its connected parts: fewer background cells to clean."""
    left=p>0; out=[]
    while left.any():
        q=np.zeros_like(left); q[tuple(np.argwhere(left)[0])]=True
        while True:
            g=np.pad(q,1); g=(g[1:-1,1:-1]|g[:-2,1:-1]|g[2:,1:-1]|g[1:-1,:-2]|g[1:-1,2:]|g[:-2,:-2]|g[2:,2:]|g[:-2,2:]|g[2:,:-2])&left
            if (g==q).all(): break
            q=g
        left&=~q
        if q.sum()>3: out.append(np.where(q,p,0).astype(np.uint8))
    return out
# A shape takes about 1 KB, so only what is on the screen when there is most to draw has one.
def shape(P):
    """The cells that all the pictures P, the poses of one part, touch or hide at 16 offsets (see retro_ring_add_shaped), and how many cells that saves on average."""
    h,w=P[0].shape; n=(h+6)//4; m=(w+15+15)//16; out=[n]; saved=0
    for x in range(0,16,4):
        for y in range(4):
            touch=np.zeros((n,m),bool); hide=np.ones((n,m),bool); box=np.zeros((n,m),bool)
            for s in range(4):
                for p in P: a=np.zeros((n*4,m*16),bool); a[y:y+h,x+s:x+s+w]=p>0; c=a.reshape(n,4,m,16); touch|=c.any((1,3)); hide&=c.all((1,3))
                a[y:y+h,x+s:x+s+w]=True; box|=a.reshape(n,4,m,16).any((1,3))
            saved+=int(box.sum()-touch.sum()+hide.sum()); bits=(1<<np.arange(m)).astype(int)
            for t,o in zip(touch,hide): out+=[int((bits*t).sum()),int((bits*o).sum())]
    return out,saved/16
if __name__=='__main__':
    [m._B.append(m.base()) for m,_ in STAGES if hasattr(m,"_B")]; order=sorted(range(len(TASKS)),key=lambda k:TASKS[k][0] not in BOSSES)
    with mp.get_context('fork').Pool(4) as pool: R=dict(zip([TASKS[k] for k in order],pool.map(job,[TASKS[k] for k in order],1)))
    for n,f,o in L:
        P=R[(n,-1)] if not isinstance(f,list) else [R[(n,i)] for i in range(len(f))]
        for i,p in enumerate(P): add(n if i==0 else None,p,*(o or (None,None)))
    for n in BOSSES:
        P=[R[(n,i)] for i in range(3)]; rects=moving(P,BOSSES[n][1]); body=P[0].copy()
        for m in rects: body[m]=0
        first=n
        for q in pieces(body): add(first,q); first=None
        # A moving part has its three poses one after the other.
        for part,m in zip(('_FRONT','_BACK'),rects):
            poses=[]
            for i in range(3): poses.append(np.where(m,P[i],0).astype(np.uint8))
            for i,q in enumerate(poses): add(None if i else n+part,q,box=sum((q>0).astype(int) for q in poses))
        ENDS.append((n+'_END',len(SP)))
        # All parts together hide more cells than each one by itself, so there is a shape for the whole boss too.
        any_=sum((p>0).astype(int) for p in P); y=np.nonzero(any_.any(1))[0]; x=np.nonzero(any_.any(0))[0]; WHOLE.append(([p[y[0]:y[-1]+1,x[0]:x[-1]+1] for p in P],any_.shape[1]//2-x[0],any_.shape[0]//2-y[0]))
    # Keep the shot families together at the end of the sprite sheets.
    extra_shots = set(rounds.SHOTS).union(n for n,_,_ in arsenal.SPRITES)
    rounds.add_shots(add)
    def w(name,b): f=os.path.join(OUT,'data',name); os.makedirs(os.path.dirname(f),exist_ok=True); open(f,'wb').write(b)
    [os.remove(f) for f in glob.glob(OUT+'/data/*/*.bin')]
    planar=lambda row,ex:b''.join(np.concatenate([row,np.tile(row,3)])[p::4][:len(row)//4+ex].tobytes() for p in range(4))
    li=lambda v:','.join(map(str,v)); d=lambda n,v:f'#define ART_{n} {v}\n'; words=lambda v:struct.pack('<%dH'%len(v),*v)
    names=[]; at={}; last=None; group=[]
    for k,(n,*_) in enumerate(SP):
        if n: names.append((n,k)); at[n]=k; last=n
        group.append(next((b for b in BOSSES if last.startswith(b)),last))      # which sprites belong together
    def picture(k,of):
        """One sprite in a sheet: stage.c compiles it. Pixels are row by row, which packs best."""
        n,p,ox,oy=SP[k]; return struct.pack('<HBBbbH',k,p.shape[1],p.shape[0],ox,oy,of)+p.astype(np.uint8).tobytes()
    def sprites(where,groups,base):
        """Writes the sheets and the shapes of some groups. Shapes count from `base`. Returns their words and the bosses' covers."""
        shapes=[]; of={}; covers={}
        for g in groups:
            # Multipart bosses use one composite mask. Each pixel has
            # exactly one owner even when the joints are out of phase.
            for k in range(at[g],at[g]+SHAPED.get(g,0)):
                t,saved=shape([SP[k][1]])
                if saved>=4:
                    of[k]=base+len(shapes)
                    shapes+=t
            if g in BOSSES: P,ox,oy=WHOLE[list(BOSSES).index(g)]; covers[g]=(base+len(shapes),ox,oy,P[0].shape[1]); shapes+=shape(P)[0]
        sheets=[b'']
        # Large ones first: near the end of the memory only small blocks are left.
        for k in sorted((k for k in range(len(SP)) if group[k] in groups),key=lambda k:(group[k] in extra_shots, -int((SP[k][1]>0).sum()))):
            b=picture(k,of.get(k,0))
            if len(sheets[-1])+len(b)+2>SHEET: sheets.append(b'')
            sheets[-1]+=b
        for i,b in enumerate(sheets): w(f'{where}/sprites{i}.bin',b+b'\xff\xff')
        w(where+'/shapes.bin',words(shapes)); return shapes,covers
    # Shape 0 means none.
    common=[g for g in dict.fromkeys(group) if g not in FOES]; shared,_=sprites('shared',common,1)
    for s,(m,groups) in enumerate(STAGES,1):
        # Chunks of the same place share every row that is equal, mostly the sky above the ruins.
        pool={}; rows=[pool.setdefault((k%4,R[('sky%d'%(s-1),k)][y].tobytes()),len(pool)) for k in range(12) for y in range(m.H)]; data=[b for _,b in pool]
        for i in range(0,len(data),500): w(f'stage{s}/sky{i//500}.bin',b''.join(data[i:i+500]))
        t,covers=sprites(f'stage{s}',groups,1+len(shared)); G=m.ground(); val,tex,mirror=m.water_tables()
        # scene_t in skip.h
        colors=getattr(m,'PALETTES',4)
        w(f'stage{s}/scene.bin',val.tobytes()+tex.tobytes()+words([len(r) for r in G]+[0]*(32-len(G)))+bytes(int(v) for v in mirror)+
          b''.join(struct.pack('<HBBB',*covers.get(b,(0,0,0,0))) for b in BOSSES)+bytes([len(G),colors])+b''.join(enamel(m.palette(t)).tobytes() for t in range(colors))+b''.join(planar(r,85) for r in G)+words(rows))
        print(f'stage {s}:',len(data),'sky rows,',2*len(t),'bytes of shapes,',sum(p.size+8 for k,(_,p,*_) in enumerate(SP) if group[k] in groups),'bytes of sprites')
    ending.write(OUT,len(SP))
    reaches.write(OUT)
    w('label.bin',bytes(c>>2 for c in(sum(label.PALETTE,())+(0,)*768)[:768])+label.draw().astype(np.uint8).tobytes())
    h='/* Generated by make_art.py */\n#ifndef ART_H\n#define ART_H\n#include <stdint.h>\n'+''.join(d(a,b) for a,b in dict(SKY_ROWS=124,WATER_ROWS=52,GROUND_ROWS=24,GROUND_MOST=32,CHUNKS=12,PLACES=4,CHUNK_BYTES=32,LINE_EXTRA=85,WATER_FIRST=RM['water'][0],WATER_BYTES=val.nbytes+tex.nbytes,SPRITE_COUNT=len(SP),SHEET_BYTES=SHEET,SHARED_SHAPES=1+len(shared)).items())
    h+=''.join(f'#define SPR_{n} {k}\n' for n,k in names+ENDS)+'enum { %s, BOSS_COUNT };\n'%', '.join('BOSS_'+b for b in BOSSES)+f'static const int8_t art_sine[256] = {{{li(int(round(127*np.sin(i*np.pi/128))) for i in range(256))}}};\n'
    h+=wreck.flight_table()
    h+='/* How far apart the small letters A to Z . - ! : > are. */\nstatic const uint8_t art_small_widths[] = {%s};\nenum { %s };\n#ifdef ART_TABLES\n'%(li(SMALL_WIDTHS),', '.join('TEXT_'+t.replace(' ','_') for t in TITLES))
    T=[banner_layout(t,BIG) for t in TITLES]
    h+='/* The letters of a text, then one with sprite 0. */\ntypedef struct { uint8_t sprite; int8_t x; } art_letter_t;\nstatic const art_letter_t art_texts[][%d] = {\n'%(max(map(len,T))+1)+''.join('  {%s,{0,0}},\n'%','.join('{%s,%d}'%q for q in t) for t in T)+'};\n#endif\n#endif\n'
    open(OUT+'/src/art.h','w').write(h)
    import passages, newart, shaft, attract
    passages.write(OUT)
    shaft.write(OUT)
    newart.write(OUT)
    attract.write(OUT)
    print(len(SP),'sprites, opaque',sum(int((p>0).sum()) for _,p,_,_ in SP))
    by={}; cur=None
    for n,p,_,_ in SP: cur=n or cur; by[cur]=by.get(cur,0)+int((p>0).sum())
    print(by)
    # Contact sheet for a look at the result.
    sh=Image.new('P',(640,840),0); x=y=2; hh=0; sh.putpalette((enamel(S.palette(0)).astype(int)*255//63).astype(np.uint8).tobytes());
    for _,p,_,_ in SP:
        if x+p.shape[1]>638: x=2; y+=hh+2; hh=0
        sh.paste(Image.fromarray(np.where(p==0,26,p).astype(np.uint8)),(x,y)); x+=p.shape[1]+2; hh=max(hh,p.shape[0])
    sh.convert('RGB').save(os.environ.get('SHEET','/tmp/sheet.png'))
    sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')); import make_pack; make_pack.main(OUT)
