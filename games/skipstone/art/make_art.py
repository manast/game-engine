"""Generates all artwork of Skipstone: python3 games/skipstone/art/make_art.py games/skipstone

Everything is computed. Needs numpy and Pillow, and the DejaVu fonts for the titles.
"""
import glob, multiprocessing as mp, os, pickle, sys
os.environ.setdefault('OMP_NUM_THREADS','1')
import numpy as np
from PIL import Image
import scenery as S
from fx import *
OUT=sys.argv[1]; RM=S.RM; RGB=S.palette(0).astype(int)*255//63
def index(o):
    h,w=o.shape[:2]; r=np.zeros((h,w),np.uint8); m=o[...,3]>0; f=RM['ivory'][0]
    if m.any(): d=((o[m][:,None,:3].astype(int)-RGB[None,f:])**2*np.array([3,4,2])).sum(-1); r[m]=d.argmin(1)+f
    return r
def rot(ram,a,w=20,h=6):
    c,s=np.cos(a),np.sin(a); return glow(20,20,lambda x,y:np.clip(1.25-abs(-x*s+y*c)/(h*.5)*1.1-np.clip(-(x*c+y*s)/(w*.5),0,1)**1.5*.9-np.clip((x*c+y*s)/(w*.5)-.55,0,1)*2.2,0,1),ram)
def reflect(o):
    s=Image.fromarray(o).transpose(Image.FLIP_TOP_BOTTOM); q=np.array(s.resize((s.width,s.height*2//5),Image.NEAREST))
    q[...,:3]=(q[...,:3]*np.array([.42,.62,.70])+np.array([4,18,34])).astype(np.uint8); p=index(q); p[1::3]=np.roll(p[1::3],1,1); return p
FONT={'0':'01110100011001110101110011000101110','1':'00100011000010000100001000010001110','2':'01110100010000100010001000100011111','3':'11110000010000101110000010000111110','4':'00010001100101010010111110001000010','5':'11111100001111000001000011000101110','6':'00110010001000011110100011000101110','7':'11111000010001000100010000100001000','8':'01110100011000101110100011000101110','9':'01110100011000101111000010001001100'}
def digit(s):
    o=np.zeros((9,7,4),np.uint8); c=ramp('gold',10); b=np.array([int(q) for q in s]).reshape(7,5); g=np.pad(b,1)
    for y in range(9):
        for x in range(7):
            if g[y,x]: o[y,x,:3]=c[9-y//2]; o[y,x,3]=255
            elif g[max(0,y-1):y+2,max(0,x-1):x+2].any(): o[y,x,:3]=(10,10,30); o[y,x,3]=255
    return o
H=lambda f,g=0.:draw(hero(f,g),(64,40),hero_skin,unit=13.6,yaw=-.45,pitch=.36,center=(.12,.12))
BE=lambda t:draw(beetle(t),(42,36),beetle_skin,unit=11.6,yaw=.38,pitch=.22,center=(-.2,.05)); JE=lambda t:draw(jelly(t),(30,42),jelly_skin,unit=12,pitch=.16,center=(0,-.32))
DF=lambda t:draw(dragonfly(t),(50,34),fly_skin,unit=11.5,yaw=.42,pitch=.30,center=(.4,.0)); LE=lambda t,r:draw(leaper(t),(46,40),leap_skin,unit=11.5,yaw=.35,pitch=.12,roll=r,center=(.25,.1))
MA=lambda o:draw(mask(o),(34,40),mask_skin,unit=13,yaw=-.55,pitch=.05,center=(.0,.26))
CR=lambda t,c:draw(crab(t,c),(118,98),crab_skin,unit=21,yaw=.42,pitch=.2,center=(-.25,.35),over=3); AN=lambda o,s:draw(angler(o,s),(132,96),angler_skin,unit=22,yaw=.5,pitch=.14,center=(.40,.24),over=3)
MI=lambda i:color(*render(missile(),(22,22),unit=8.5,roll=i*np.pi/6,yaw=-.2,pitch=.2))
ICONS=(('blue','SKIP'),('fire2','FAN'),('green','LANCE'),('pink','HOMING'),('glass','SHIELD'),('gold','POD'))
# (name, pictures, origin). Origin None is the centre.
L=[('HERO',[lambda f=f:H(f) for f in(-.30,-.05,.20)],None),('HERO_MIRROR',[lambda:reflect(H(-.05))],None),
 ('FLAME',[lambda q=q:glow(16,9,lambda x,y:np.clip(1.35-abs(y)/3.4*(1.2-x*.06)-np.clip(-x/q,0,2)**1.3,0,1)*(x<7),'fire2') for q in(3.5,5.,7.)],(16,None)),
 ('FLASH',[lambda i=i:flash(i) for i in(0,1)],(2,None)),
 ('BEETLE',[lambda t=t:BE(t) for t in(-1.5,0,1.5)],None),('JELLY',[lambda t=t:JE(t) for t in(0,2.1,4.2)],None),('JELLY_MIRROR',[lambda:reflect(JE(0))],None),
 ('DRAGONFLY',[lambda t=t:DF(t) for t in(-1.5,1.5)],None),('LEAPER',[lambda r=r:LE(0,r) for r in(-.55,0,.55)],None),('MASK',[lambda o=o:MA(o) for o in(0,1)],None),
 ('MISSILE',[lambda i=i:MI(i) for i in range(12)],None),('BOLT',[lambda:bolt('fire2')],None),('BOLT_DOWN',[lambda:rot('blue',.5)],None),('BOLT_UP',[lambda:rot('blue',-.5)],None),
 ('BEAM',[lambda p=p:beam(32,9,'green',p) for p in(0,3.1)],(0,None)),('ORB',[lambda s=s:orb('pink',s) for s in(9,7)],None),
 ('GEM',[lambda a=a:gem(*a) for a in ICONS],None),('RING',[lambda i=i:gyro(i) for i in range(6)],None),('GLINT',[lambda i=i:glint(i) for i in range(4)],None),
 ('BURST',[lambda i=i:burst(i) for i in range(6)],None),('BUBBLE',[lambda i=i:bubble(i) for i in range(4)],None),('POD',[lambda i=i:pod(i) for i in range(4)],None),
 ('SPLASH',[lambda i=i:splash(i) for i in range(4)],(None,21)),('BOOM',lambda:boom(44),None),('POP',lambda:boom(26,7,4),None),
 ('DIGIT',[lambda c=c:digit(FONT[c]) for c in '0123456789'],(0,0)),('LIFE',[lambda:draw(hero(-.05),(24,16),unit=4.9,yaw=-.45,pitch=.36,center=(.12,.12))],None),('BAR',[lambda n=n:np.hstack([segment(1)]*n) for n in(8,4,2,1)],(0,0)),('BAR_DARK',[lambda n=n:np.hstack([segment(0)]*n) for n in(8,4,2,1)],(0,0)),('FRONT',[lambda i=i:front(i) for i in range(4)],None),
 ('TITLE',[lambda t=t:words(t,15) for t in('STAGE 1','WARNING','STAGE CLEAR','GAME OVER')],None),
 ('NAME',[lambda t=t:words(t,8,'gold',False) for t in('SKIP SHOT','FAN SHOT','LANCE','HOMING','SHIELD','POD','POWER UP')],None)]
def boss(name):
    """Moving parts are cut out as rectangles, so that a pose is three pictures instead of a full one per pose."""
    fn,size,rects=dict(CRAB=(CR,(118,98),((0,34,46,84),(46,46,118,98))),ANGLER=(AN,(132,96),((7,24,63,78),(93,8,132,92))))[name]
    poses=[(0,0.),(2.1,.14),(4.2,.30)] if name=='CRAB' else [(.0,-.32),(.5,0.),(1.,.32)]
    return [fn,size,rects,poses]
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
    if n in('CRAB','ANGLER'): fn,_,_,p=boss(n); return index(fn(*p[i]))
    f=dict((a,b) for a,b,_ in L)[n]; r=f() if i<0 else f[i](); ix=lambda o:index(o) if o.ndim==3 else o; return [ix(o) for o in r] if i<0 else ix(r)
SP=[]; ENDS=[]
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
        _,(w,h),rects,_=boss(n); P=[R[(n,i)] for i in range(3)]; body=P[0].copy()
        for x0,y0,x1,y1 in rects: body[y0:y1,x0:x1]=0
        first=n
        for q in pieces(body): add(first,q); first=None
        # A moving part has its three poses one after the other.
        for part,(x0,y0,x1,y1) in zip(('_FRONT','_BACK'),rects):
            poses=[]
            for i in range(3): q=np.zeros_like(body); q[y0:y1,x0:x1]=P[i][y0:y1,x0:x1]; poses.append(q)
            for i,q in enumerate(poses): add(None if i else n+part,q,box=sum((q>0).astype(int) for q in poses))
        ENDS.append((n+'_END',len(SP)))
    D=OUT+'/data/'; [os.remove(f) for f in glob.glob(D+'*.bin')]; w=lambda n,b:open(D+n+'.bin','wb').write(b)
    planar=lambda row,ex:b''.join(np.concatenate([row,np.tile(row,3)])[p::4][:len(row)//4+ex].tobytes() for p in range(4))
    # Chunks of the same place share every row that is equal, mostly the sky above the ruins.
    pool={}; rows=[[pool.setdefault((k%4,R[('sky',k)][y].tobytes()),len(pool)) for y in range(S.H)] for k in range(12)]; data=[planar(np.frombuffer(b,np.uint8),0) for _,b in pool]
    nsky=0
    while data[nsky*500:]: w(f'sky{nsky}',b''.join(data[nsky*500:nsky*500+500])); nsky+=1
    G=S.ground(); w('ground',b''.join(planar(r,85) for r in G)); val,tex,mirror=S.water_tables(); w('water',val.tobytes()+tex.tobytes()); w('palette',b''.join(S.palette(t).tobytes() for t in range(4)))
    seg=[b''];tab=[];names=[];shapes=[0]
    of=[0]*len(SP); at=dict((n,k) for k,(n,*_) in enumerate(SP) if n); at.update(ENDS)
    for first,end,poses in[(at['HERO'],at['HERO']+3,1),(at['FRONT'],at['FRONT']+4,1)]+[r for n in('CRAB','ANGLER') for r in((at[n],at[n+'_FRONT'],1),(at[n+'_FRONT'],at[n+'_END'],3))]:
        for k in range(first,end,poses):
            words,saved=shape([SP[k+i][1] for i in range(poses)])
            if saved>=4: of[k:k+poses]=[len(shapes)]*poses; shapes+=words
    for k,(n,p,ox,oy) in enumerate(SP):
        b=b''.join(r[q::4].tobytes() for r in p for q in range(4))
        if len(seg[-1])+len(b)>40000: seg.append(b'')
        tab.append((len(seg)-1,len(seg[-1]),p.shape[1],p.shape[0],ox,oy,of[k])); seg[-1]+=b
        if n: names.append((n,k))
    w('sprites',b''.join(seg))
    li=lambda v:','.join(map(str,v)); ex=[f'art_sky{i}' for i in range(nsky)]
    d=lambda n,v:f'#define ART_{n} {v}\n'
    h='/* Generated by make_art.py */\n#ifndef ART_H\n#define ART_H\n#include <stdint.h>\n'+''.join(d(a,b) for a,b in dict(SKY_ROWS=124,WATER_ROWS=52,GROUND_ROWS=24,CHUNKS=12,PLACES=4,CHUNK_BYTES=32,LINE_EXTRA=85,PALETTES=4,WATER_FIRST=RM['water'][0],SPRITE_COUNT=len(SP),SHEETS=len(seg)).items())
    h+=''.join(f'#define SPR_{n} {k}\n' for n,k in names+ENDS)+f'static const int8_t art_sine[256] = {{{li(int(round(127*np.sin(i*np.pi/128))) for i in range(256))}}};\n#ifdef ART_TABLES\n'
    h+=''.join(f'extern const uint8_t __far {e}[];\n' for e in ex)+f'static const uint8_t __far * const art_skies[] = {{{li(ex[:nsky])}}};\nstatic const uint16_t art_sheet_bytes[ART_SHEETS] = {{{li(map(len,seg))}}};\n'
    h+='typedef struct { uint8_t sheet; uint16_t offset; uint8_t width, height; int8_t origin_x, origin_y; uint16_t shape; } art_sprite_t;\nstatic const art_sprite_t art_sprites[ART_SPRITE_COUNT] = {\n'+''.join('  {%d,%d,%d,%d,%d,%d,%d},\n'%t for t in tab)+'};\n'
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
