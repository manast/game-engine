"""Generates all artwork of Skipstone: python3 games/skipstone/art/make_art.py games/skipstone

Everything is computed. Needs numpy and Pillow, and the DejaVu fonts for the titles.
"""
import glob, multiprocessing as mp, os, pickle, sys
os.environ.setdefault('OMP_NUM_THREADS','1')
import numpy as np
from PIL import Image
import scenery as S
from fx import *
import ship, foes, ground, bosses, sparks
from letters import SMALL, SMALL_WIDTHS, small, logo, key
OUT=sys.argv[1]; RM=S.RM; RGB=S.palette(0).astype(int)*255//63
def index(o):
    h,w=o.shape[:2]; r=np.zeros((h,w),np.uint8); m=o[...,3]>0; f=RM['ivory'][0]
    if m.any(): d=((o[m][:,None,:3].astype(int)-RGB[None,f:])**2*np.array([3,4,2])).sum(-1); r[m]=d.argmin(1)+f
    return r
def rot(ram,a,w=16,h=5):
    c,s=np.cos(a),np.sin(a); return glow(20,20,lambda x,y:np.clip(1.25-abs(-x*s+y*c)/(h*.5)*1.1-np.clip(-(x*c+y*s)/(w*.5),0,1)**1.5*.9-np.clip((x*c+y*s)/(w*.5)-.55,0,1)*2.2,0,1),ram)
def reflect(o,k=.5):
    s=Image.fromarray(o).transpose(Image.FLIP_TOP_BOTTOM); q=np.array(s.resize((s.width,int(s.height*k)),Image.NEAREST))
    q[...,:3]=(q[...,:3]*np.array([.60,.72,.78])+np.array([4,14,24])).astype(np.uint8); p=index(q); p[2::4]=np.roll(p[2::4],1,1); return p
FONT={'0':'01110100011001110101110011000101110','1':'00100011000010000100001000010001110','2':'01110100010000100010001000100011111','3':'11110000010000101110000010000111110','4':'00010001100101010010111110001000010','5':'11111100001111000001000011000101110','6':'00110010001000011110100011000101110','7':'11111000010001000100010000100001000','8':'01110100011000101110100011000101110','9':'01110100011000101111000010001001100'}
def digit(s):
    o=np.zeros((9,7,4),np.uint8); c=ramp('gold',10); b=np.array([int(q) for q in s]).reshape(7,5); g=np.pad(b,1)
    for y in range(9):
        for x in range(7):
            if g[y,x]: o[y,x,:3]=c[9-y//2]; o[y,x,3]=255
            elif g[max(0,y-1):y+2,max(0,x-1):x+2].any(): o[y,x,:3]=(10,10,30); o[y,x,3]=255
    return o
def rgba(p):
    """A picture made of palette steps as colors, for the mirrors."""
    o=np.zeros(p.shape+(4,),np.uint8); o[...,:3]=RGB[p]; o[...,3]=(p>0)*255; return o
# Texts are put together from letters: whole pictures took 20 KB more.
TITLES=('STAGE 1','WARNING','STAGE CLEAR','GAME OVER'); NAMES=('SKIP SHOT','FAN SHOT','LANCE','HOMING','SHIELD','POD','POWER UP')
letters=lambda T:sorted(set(''.join(T))-{' '}); BIG=letters(TITLES)
def layout(text,first,L,size,serif=True):
    """The sprite and the place of each letter, from the middle of the text on."""
    f=font(size,serif); mid=f.getlength(text)/2; return [(f'SPR_{first} + {L.index(c)}',round(f.getlength(text[:i])+f.getbbox(c)[0]-mid)-2) for i,c in enumerate(text) if c!=' ']
def layout_small(text,space=4):
    x=0; out=[]
    for c in text:
        if c!=' ': k=SMALL.index(c); out.append((f'SPR_SMALL + {k}',x))
        x+=space if c==' ' else SMALL_WIDTHS[k]
    return [(n,p-x//2) for n,p in out]
# (name, pictures, origin). Origin None is the centre.
L=[('HERO',[lambda t=t:ship.ship(t) for t in ship.BANKS],(23,15)),('HERO_MIRROR',[lambda:reflect(rgba(ship.ship(ship.BANKS[2])),.8)],None),
 ('GUN',[lambda i=i:ship.gun(i) for i in range(3)],(0,2)),('FLAME',[lambda i=i:ship.flame(i) for i in range(6)],(14,3)),('FLASH',[lambda i=i:ship.muzzle(i) for i in(0,1)],(2,4)),
 ('BEETLE',[lambda i=i:foes.beetle(i) for i in range(3)],None),('JELLY',[lambda i=i:foes.jelly(i) for i in range(3)],None),('JELLY_MIRROR',[lambda:reflect(rgba(foes.jelly(0)))],None),
 ('DRAGONFLY',[lambda i=i:foes.dragonfly(i) for i in range(2)],None),('LEAPER',[lambda i=i:foes.leaper(i) for i in range(3)],None),('MASK',[lambda i=i:foes.mask(i) for i in range(2)],None),
 ('TORTOISE',[lambda i=i:ground.tortoise(i) for i in range(4)],(None,30)),('COBRA',[lambda i=i:ground.cobra(i) for i in range(4)],(None,35)),('LION',[lambda i=i:ground.lion(i) for i in range(4)],(None,28)),('SHELL',[lambda i=i:ground.shell(i) for i in range(2)],None),
 ('MISSILE',[lambda i=i:foes.missile(i) for i in range(12)],None),('BOLT',[lambda:bolt('fire2')],None),('BOLT_DOWN',[lambda:rot('blue',.5)],None),('BOLT_UP',[lambda:rot('blue',-.5)],None),
 ('BEAM',[lambda p=p:beam(32,7,'green',p) for p in(0,3.1)],(0,None)),('ORB',[lambda s=s:orb('pink',s) for s in(9,7)],None),
 ('GEM',[lambda n=n:sparks.gem(n) for n in sparks.ICONS],None),('RING',[lambda i=i:sparks.ring(i) for i in range(6)],None),('GLINT',[lambda i=i:glint(i) for i in range(4)],None),
 ('BURST',[lambda i=i:burst(i) for i in range(6)],None),('BUBBLE',[lambda i=i:bubble(i) for i in range(4)],None),('POD',[lambda i=i:ship.pod(i) for i in range(4)],None),
 ('SPLASH',[lambda i=i:splash(i) for i in range(4)],(None,21)),('BOOM',lambda:sparks.boom(40),None),('POP',lambda:sparks.boom(26,7,4),None),
 ('DIGIT',[lambda c=c:digit(FONT[c]) for c in '0123456789'],(0,0)),('LIFE',[ship.life],None),('BAR',[lambda n=n:np.hstack([segment(1)]*n) for n in(8,4,2,1)],(0,0)),('BAR_DARK',[lambda n=n:np.hstack([segment(0)]*n) for n in(8,4,2,1)],(0,0)),('FRONT',[lambda i=i:front(i) for i in range(4)],None),
 ('BIG',[lambda c=c:letter(c,15) for c in BIG],(0,None)),('SMALL',[lambda c=c:small(c) for c in SMALL],(0,None)),
 ('LOGO',[logo],None),('KEYS',[lambda i=i:key(i) for i in range(3)],None)]
BOSSES=dict(CRAB=(bosses.crab,46),ANGLER=(bosses.angler,70))        # the picture of a pose, and the column between the front and the back
def moving(P,split):
    """The two rectangles, front and back, outside of which the poses P are equal. Only they are stored once per pose."""
    d=(P[0]!=P[1])|(P[0]!=P[2]); X=np.arange(d.shape[1]); out=[]
    for half in(X<split,X>=split): y=np.nonzero((d&half).any(1))[0]; x=np.nonzero((d&half).any(0))[0]; out.append((x[0],y[0],x[-1]+1,y[-1]+1))
    return out
TASKS=[('sky',k) for k in range(12)]+[(b,i) for b in('CRAB','ANGLER') for i in range(3)]+[(n,i) for n,f,_ in L for i in(range(len(f)) if isinstance(f,list) else [-1])]
def job(t):
    """Renders one picture. With SKIP_ART_CACHE set to a directory, finished pictures are kept there."""
    c=os.environ.get('SKIP_ART_CACHE'); f=c and os.path.join(c,'%s.%d'%t)
    if c and os.path.exists(f): return pickle.load(open(f,'rb'))
    r=make(t)
    if c: pickle.dump(r,open(f,'wb'))
    return r
def make(t):
    n,i=t
    if n=='sky': return S.chunk(i)
    if n in('CRAB','ANGLER'): return BOSSES[n][0](i,i)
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
    S._B.append(S.base()); order=sorted(range(len(TASKS)),key=lambda k:TASKS[k][0] not in('CRAB','ANGLER'))
    with mp.get_context('fork').Pool(4) as pool: R=dict(zip([TASKS[k] for k in order],pool.map(job,[TASKS[k] for k in order],1)))
    for n,f,o in L:
        P=R[(n,-1)] if not isinstance(f,list) else [R[(n,i)] for i in range(len(f))]
        for i,p in enumerate(P): add(n if i==0 else None,p,*(o or (None,None)))
    for n in('CRAB','ANGLER'):
        P=[R[(n,i)] for i in range(3)]; rects=moving(P,BOSSES[n][1]); body=P[0].copy()
        for x0,y0,x1,y1 in rects: body[y0:y1,x0:x1]=0
        first=n
        for q in pieces(body): add(first,q); first=None
        # A moving part has its three poses one after the other.
        for part,(x0,y0,x1,y1) in zip(('_FRONT','_BACK'),rects):
            poses=[]
            for i in range(3): q=np.zeros_like(body); q[y0:y1,x0:x1]=P[i][y0:y1,x0:x1]; poses.append(q)
            for i,q in enumerate(poses): add(None if i else n+part,q,box=sum((q>0).astype(int) for q in poses))
        ENDS.append((n+'_END',len(SP)))
        # All parts together hide more cells than each one by itself, so there is a shape for the whole boss too.
        any_=sum((p>0).astype(int) for p in P); y=np.nonzero(any_.any(1))[0]; x=np.nonzero(any_.any(0))[0]; WHOLE.append(([p[y[0]:y[-1]+1,x[0]:x[-1]+1] for p in P],any_.shape[1]//2-x[0],any_.shape[0]//2-y[0]))
    D=OUT+'/data/'; [os.remove(f) for f in glob.glob(D+'*.bin')]; w=lambda n,b:open(D+n+'.bin','wb').write(b)
    planar=lambda row,ex:b''.join(np.concatenate([row,np.tile(row,3)])[p::4][:len(row)//4+ex].tobytes() for p in range(4))
    # Chunks of the same place share every row that is equal, mostly the sky above the ruins.
    pool={}; rows=[[pool.setdefault((k%4,R[('sky',k)][y].tobytes()),len(pool)) for y in range(S.H)] for k in range(12)]; data=[planar(np.frombuffer(b,np.uint8),0) for _,b in pool]
    nsky=0
    while data[nsky*500:]: w(f'sky{nsky}',b''.join(data[nsky*500:nsky*500+500])); nsky+=1
    G=S.ground(); w('ground',b''.join(planar(r,85) for r in G)); val,tex,mirror=S.water_tables(); w('water',val.tobytes()+tex.tobytes()); w('palette',b''.join(S.palette(t).tobytes() for t in range(4)))
    seg=[b''];tab=[];names=[];shapes=[0]
    of=[0]*len(SP); at=dict((n,k) for k,(n,*_) in enumerate(SP) if n); at.update(ENDS)
    for first,end,poses in[(at['HERO'],at['HERO']+len(ship.BANKS),1),(at['FRONT'],at['FRONT']+4,1)]+[r for n in('CRAB','ANGLER') for r in((at[n],at[n+'_FRONT'],1),(at[n+'_FRONT'],at[n+'_END'],3))]:
        for k in range(first,end,poses):
            words,saved=shape([SP[k+i][1] for i in range(poses)])
            if saved>=4: of[k:k+poses]=[len(shapes)]*poses; shapes+=words
    covers=[]
    for P,ox,oy in WHOLE: covers.append((len(shapes),ox,oy,P[0].shape[1])); shapes+=shape(P)[0]
    for k,(n,p,ox,oy) in enumerate(SP):
        b=b''.join(r[q::4].tobytes() for r in p for q in range(4))
        if len(seg[-1])+len(b)>40000: seg.append(b'')
        tab.append((len(seg)-1,len(seg[-1]),p.shape[1],p.shape[0],ox,oy,of[k])); seg[-1]+=b
        if n: names.append((n,k))
    w('sprites',b''.join(seg))
    li=lambda v:','.join(map(str,v)); ex=[f'art_sky{i}' for i in range(nsky)]
    d=lambda n,v:f'#define ART_{n} {v}\n'
    h='/* Generated by make_art.py */\n#ifndef ART_H\n#define ART_H\n#include <stdint.h>\n'+''.join(d(a,b) for a,b in dict(SKY_ROWS=124,WATER_ROWS=52,GROUND_ROWS=24,CHUNKS=12,PLACES=4,CHUNK_BYTES=32,LINE_EXTRA=85,NAMES=len(TITLES),PALETTES=4,WATER_FIRST=RM['water'][0],SPRITE_COUNT=len(SP),SHEETS=len(seg)).items())
    h+=''.join(f'#define SPR_{n} {k}\n' for n,k in names+ENDS)+f'static const int8_t art_sine[256] = {{{li(int(round(127*np.sin(i*np.pi/128))) for i in range(256))}}};\n#ifdef ART_TABLES\n'
    h+=''.join(f'extern const uint8_t __far {e}[];\n' for e in ex)+f'static const uint8_t __far * const art_skies[] = {{{li(ex[:nsky])}}};\nstatic const uint16_t art_sheet_bytes[ART_SHEETS] = {{{li(map(len,seg))}}};\n'
    h+='typedef struct { uint8_t sheet; uint16_t offset; uint8_t width, height; int8_t origin_x, origin_y; uint16_t shape; } art_sprite_t;\nstatic const art_sprite_t art_sprites[ART_SPRITE_COUNT] = {\n'+''.join('  {%d,%d,%d,%d,%d,%d,%d},\n'%t for t in tab)+'};\n'
    h+='typedef struct { uint16_t shape; uint8_t origin_x, origin_y, width; } art_cover_t;\n/* the whole crab and the whole angler */\nstatic const art_cover_t art_covers[] = {'+','.join('{%d,%d,%d,%d}'%c for c in covers)+'};\n'
    T=[layout(t,'BIG',BIG,15) for t in TITLES]+[layout_small(t) for t in NAMES]
    h+='/* The letters of a text, then one with sprite 0. The titles, then the names. */\ntypedef struct { uint8_t sprite; int8_t x; } art_letter_t;\nstatic const art_letter_t art_texts[][%d] = {\n'%(max(map(len,T))+1)+''.join('  {%s,{0,0}},\n'%','.join('{%s,%d}'%q for q in t) for t in T)+'};\n'
    h+='static const uint16_t __far art_shapes[] = {%s};\n'%li(shapes); h+='static const uint16_t __far art_sky_rows[ART_CHUNKS][ART_SKY_ROWS] = {\n'+''.join('  {%s},\n'%li(r) for r in rows)+'};\n'
    h+=f'static const uint8_t art_mirror_rows[ART_WATER_ROWS] = {{{li(mirror)}}};\nstatic const uint16_t art_ground_rows[ART_GROUND_ROWS] = {{{li(len(r) for r in G)}}};\n#endif\n#endif\n'
    open(OUT+'/src/art.h','w').write(h)
    a='; Generated by make_art.py: artwork and sound, one far segment per file.\n\n%macro ART 2\nGLOBAL _art_%1\nSEGMENT %1_DATA PUBLIC ALIGN=16 CLASS=FAR_DATA USE16\n_art_%1: incbin %2\n%endmacro\n\n'
    open(OUT+'/src/data.asm','w').write(a+''.join('ART %s, "games/skipstone/data/%s"\n'%(n.split('.')[0],n) for n in[e[4:]+'.bin' for e in ex]+['ground.bin','water.bin','palette.bin','effects.pcm','tune.rad']))
    print(len(shapes)*2,'bytes of shapes',sum(t[-1]>0 for t in tab),'with one, of',len(SP),'sprites',[len(s) for s in seg],'opaque',sum(int((p>0).sum()) for _,p,_,_ in SP),'sky rows',len(data))
    by={}; cur=None
    for n,p,_,_ in SP: cur=n or cur; by[cur]=by.get(cur,0)+int((p>0).sum())
    print(by)
    # Contact sheet for a look at the result.
    sh=Image.new('P',(640,560),0); x=y=2; hh=0; sh.putpalette((RGB.astype(np.uint8)).tobytes()); 
    for _,p,_,_ in SP:
        if x+p.shape[1]>638: x=2; y+=hh+2; hh=0
        sh.paste(Image.fromarray(np.where(p==0,26,p).astype(np.uint8)),(x,y)); x+=p.shape[1]+2; hh=max(hh,p.shape[0])
    sh.convert('RGB').save(os.environ.get('SHEET','/tmp/sheet.png'))
