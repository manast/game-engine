"""The drowned bell. 512 x 252 indexed camera study."""
import math, random, re, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
game = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(game/'art'))
from ramps import enamel


rng=random.Random(137)
r=rng.randint
W,H=512,252
X=np.arange(W)
A=2*np.pi*X/W
course=127-50*np.cos(A)-7*np.sin(A*3)
cam=26-26*np.cos(A)
bank=4+3.1*np.sin(A)-1.0*np.cos(3*A)
center=np.roll(course,96)
def b(a):return np.rint(a).astype('uint8').tobytes()
P=np.zeros((256,3),'uint8')
def inks(i,c):
    a=np.frombuffer(bytes.fromhex(c),'uint8').reshape(-1,3)
    P[i:i+len(a)]=a>>2

# Water, sky, distant architecture, close rock, mineral inclusions.
inks(0,'050518 0b0c23 121031 151947 192457 1b326a 19457b 165985 166e90 1c8195 2b99a0 45b3ad 6cd0b9 96e5c4 cffad2 fdfed6')
inks(16,'0a0a24 10102d 15153b 1c1c47 1e2555 1d335f 1b456c 23587c 296588 307a93 388e9d 3ca5a3 5cb8aa 7ac8ae 9ad9b7 ccf3c9')
inks(32,'07051a 100b25 1b1234 251847 35255d 403778 4d4c90 526ca1 6190b1 6d959e 96bab5 c9d5bd')
inks(44,'09071c 120e2a 201537 362044 502851 70305d 9b3769 c14e76 ed788a ffaf84 ffe2b0 fffff4')
inks(56,'090821 191231 351843 5f2774 8038a0 a54bbc d563d1 ffa0e4 fff3f7')
inks(65,'07091f 0a1736 112949 133c55 0f5768 147880 269c95 44c8ab 81e9c5 d3ffdd')
inks(75,'160a24 351531 582644 793148 a24c40 c67334 ef9938 f5c45c ffe999 fffcd0')
inks(85,'19688a 197190 218998 279298 3ca8a3 2c9ca3 238999 1e7999')
inks(93,'278e99 349ea0 45b4af 67c9bd 45b4af 349ea0 278e99 218998')
P=enamel(P)

# wrap whole shapes at the seam
Y,X=np.mgrid[0:H,0:W]
j=((X+Y)&1)*.38+((Y&1)*.17)-.28
def distance(x):return ((X-x+256)%512)-256
fog=1.6+7.7*np.exp(-((Y-160)/88)**2)+3.6*np.exp(-((Y-75)/62)**2-(distance(95)/80)**2)
fog+=1.4*np.sin((X+Y*.29)*np.pi/64)
img=Image.fromarray(np.uint8(np.clip(fog+j,1,13)))
d=ImageDraw.Draw(img)
def poly(pts,c):
    for t in [-512,0,512]:
        d.polygon([(x+t,y) for x,y in pts],int(c))
def line(x,y,a,h,c):
    for t in [-512,0,512]:d.line((x+t,y,a+t,h),int(c))
def rect(x,y,a,h,c):
    for t in [-512,0,512]:d.rectangle((min(x,a)+t,min(y,h),max(x,a)+t,max(y,h)),int(c))
def dot(x,y,c):d.point((x%512,y),int(c))
def ellipse(x,y,a,h,c,o=None):
    for t in [-512,0,512]:d.ellipse((x+t-a,y-h,x+t+a,y+h),int(c),o)
def star(x,y,c):
    line(x-1,y,x+1,y,c-2);line(x,y-2,x,y+2,c-2);dot(x,y,c)

# behind the reservoir
for t in range(2):
    for x in range(0,512,3):
        h=r(2,27)+int(15+13*math.cos(x*math.pi/64))
        y=114+t*32
        c=r(4,6)-t
        poly([(x-7,y+24),(x-3,y-h+12),(x,y-h),(x+3,y-h+5),(x+8,y+24)],c)
        line(x,y-h+3,x,y-h+15,c+1)
    for x in range(512):
        y=r(12,86)+t*35
        if not r(0,7): dot(x,y,r(9,12))

# carved city and high bridge

def tower(x,y,w,h,tall):
    rect(x-w,y,x+w,h,19)
    rect(x-w,y,x-1,h,21)
    line(x-w,y,x-w,h,24)
    line(x-1,y,x-1,h,22)
    if tall:
        poly([(x-w-2,y),(x-2,y-14),(x,y-26),(x+3,y-11),(x+w+2,y)],18)
        line(x-w-1,y-1,x,y-19,23)
        line(x,y-23,x,y-30,20)
        dot(x,y-30,82)
    else:
        ellipse(x,y,w,w+2,21)
        line(x,y-w-6,x,y,18)
        line(x+3,y-w,x+4,y,19)
    for dy in [0,2,h-y-6]:line(x-w-1,y+dy,x+w+1,y+dy,17)
    for k in range(y+5,h-10,9):
        for dx in range(-w+2,w,4):
            line(x+dx,k,x+dx,k+3,rng.choice([17,17,17,24,80]))
for x,y,w in [(52,91,7),(68,86,8),(80,93,4),(118,87,6),(134,78,9),(146,91,5),(395,123,8),(420,98,9),(438,122,10),(477,91,8),(496,103,7),(230,91,6)]:
    tower(x,y,w,161,r(0,1))

def arch(x,y,w,h,c):
    rect(x-4,y,x+4,h,c)
    line(x-3,y,x-3,h,c+2)
    for sign in (-1,1):
        for dx in range(w):
            a=round(math.sqrt(max(0,(w-5)**2-(w-dx-1)**2)))
            u=x+sign*dx
            line(u,y,u,y+w+7-a,c)
            dot(u,y+w+7-a,c+2)
    rect(x-7,y+w-2,x+7,y+w+1,c-1)
    line(x-7,y+w-2,x+7,y+w-2,c+2)
    line(x-w,y,x+w,y,c+2)
    line(x-w,y+3,x+w,y+3,c-1)
    for i in range(-w,w,4):line(x+i,y-3,x+i,y-1,c)
for x in range(16,512,32):arch(x,110,16,215,19)
for x in range(4,512,64):arch(x,157,32,231,18)

# Cloister cascades
for x,y,w in [(100,108,13),(158,110,5),(241,102,24),(289,156,6),(414,156,15),(9,102,8),(22,112,3)]:
    for dx in range(w):
        h=r(-3,4)
        c=r(6,9)
        line(x+dx,y+h,x+dx,231,c)
        for k in range(7):
            yy=r(y+1,225)
            hh=r(1,8)
            for py in range(yy,yy+hh):
                dot(x+dx,py,85+8*(dx%5==1)+((py//2+dx*3)&7))
        if dx%3==0:line(x+dx,y-1,x+dx,y+4,10)
    for j in range(31):
        a,bx=x+r(-3,w+4),r(221,227)
        ellipse(a,bx,r(1,6),r(1,4),r(6,9))

# Rippling lake at the bottom of the chamber.
a=np.array(img)
for y in range(225,H):
    a[y]=np.roll(a[449-y],r(-4,4))
    a[y]=np.where(a[y]>15,3,a[y]*.8)
img=Image.fromarray(a)
d=ImageDraw.Draw(img)
for k in range(530):
    x,y=r(0,511),r(225,251)
    line(x,y,x+r(0,15),y,rng.choice((2,3,4,5,7,9,10)))
for x in (255,415):
    for k in range(18):
        dx,y=r(-17,11),r(225,248)
        line(x+dx,y,x+dx+r(1,10),y,r(9,13))

# Violet needles and broken pillars in silhouette
for x in (16,163,197,288,459):
    u=int(center[x])
    w=r(16,26)
    for k in range(15):
        dx=r(-w,w)
        y=u+41+int(abs(dx)*1.5)+r(-10,22)
        poly([(x+dx-7,250),(x+dx-3,y+6),(x+dx,y),(x+dx+3,y+3),(x+dx+5,250)],r(17,19))
        line(x+dx,y+1,x+dx-3,y+11,21)

# painted layers of slate, with seams and inward highlights

def formation(up,layer):
    sign=1 if up else -1
    margin=51 if layer==0 else 69
    y0=center+sign*margin
    def wave(n,v):
        pts=[r(-v,v) for _ in range(n)]
        return np.interp(np.arange(W),np.linspace(0,W,n+1),pts+pts[:1])
    y0=y0+wave(24,12)+wave(90,6)+wave(195,2)
    shade=17 if layer==0 else 32
    for x in range(W):
        y=int(y0[x])
        edge=H if up else 0
        line(x,y,x,edge,shade+1)
        line(x,y,x,y+sign*r(2,8),shade+3)
    for k in range(4):
        x=0
        while x<512:
            w=r(4,20)
            y=int(y0[x])+sign*(k*10+r(0,6))
            v=y+sign*r(1,7)
            h=r(7,22)
            c=shade+(r(1,3) if layer==0 else max(0,r(3,5)-k))
            poly([(x-w,y+sign*h),(x-w+2,v),(x-2,y),(x+5,y+sign*3),(x+3,y+sign*h)],shade)
            poly([(x-w+1,y+sign*h),(x-w+3,v),(x-2,y),(x+4,y+sign*3),(x+1,y+sign*h)],c)
            poly([(x-2,y),(x+4,y+sign*3),(x+1,y+sign*h),(x-4,y+sign*h)],max(shade,c-2))
            line(x-w+3,v,x-2,y,c+(1 if not layer else 2))
            if w>9:
                line(x-w+3,v,x-w+2,v+sign*r(2,6),c+1)
                line(x-w+5,v+sign*2,x-3,y+sign*3,c-1)
            if k==0:
                if not up and r(0,2)==0:
                    bottom=y+r(8,28)
                    poly([(x-w,v),(x+2,y),(x-2,bottom-5),(x-4,bottom)],c-1)
                    line(x-w,v,x-4,bottom,c+1)
                if layer==1:
                    line(x-w+4,v-1,x-3,y-1,r(69,72))
                    for j in range(r(3,10)):
                        ax=x-r(1,w)
                        dot(ax,y+sign*r(-2,3),r(68,73))
                    if not up and not r(0,2):
                        for a in range(4):
                            h=r(5,27)
                            line(x+a,y,x+a,y+h,66)
                            for b in range(0,h,4):
                                dot(x+a-1,y+b,69)
                                dot(x+a+1,y+b+1,68)
                            dot(x+a,y+h,72)
            x+=w-2
for up in (0,1): formation(up,0)

# The bronze bell. A clapper and battered lip lit from below.
def bell(x,y):
    for yy in range(y,40,-8):
        ellipse(x,yy,4,6,36,32)
        ellipse(x,yy,2,4,32)
        line(x-3,yy-3,x-3,yy+1,39)
        line(x+1,yy-3,x+1,yy+4,35)
    ellipse(x,y,7,9,77,32)
    ellipse(x,y,4,6,32)
    ellipse(x,y+47,25,6,76,32)
    rect(x-2,y+41,x+2,y+53,75)
    ellipse(x,y+54,5,5,79,32)
    line(x-3,y+55,x-1,y+57,81)
    edge=[(0,7),(4,12),(12,17),(25,18),(36,20),(40,23),(42,26),(47,26)]
    for k in range(48):
        w=int(np.interp(k,*zip(*edge)))
        for dx in range(-w,w+1):
            t=dx/w
            h=y+4+k-int(4*t*t)
            tone=round(3.2-2.4*np.cos((t-.58)*np.pi)+1.4*np.cos((t+.6)*11))
            if t>.5:tone=1
            if t>.79:tone=3
            if k in (0,1,16,19,33,36,41,46):tone=min(8,tone+2)
            if k in (3,17,20,34,37,43,47):tone=max(0,tone-4)
            if abs(dx)==w:tone=0
            line(x+dx,h,x+dx,h+1,75+min(8,max(0,tone)))
    for dx in [-14,0,14]:
        y0=y+30-(dx!=0)*2
        w=7 if dx==0 else 3
        poly([(x+dx-w,y0),(x+dx,y0-7),(x+dx+w,y0),(x+dx,y0+7)],75)
        poly([(x+dx-w+2,y0),(x+dx,y0-4),(x+dx+w-2,y0),(x+dx,y0+4)],70 if not dx else 79)
        if not dx: star(x+dx,y0,74)

for up in (0,1): formation(up,1)

# Iron chains between the lamps.
for xa,ya,xb,yb,sag in [(12,15,146,8,22),(174,22,341,66,34),(342,67,483,14,24)]:
    for x in range(xa,xb):
        f=(x-xa)/(xb-xa)
        y=int(ya+(yb-ya)*f+4*sag*f*(1-f))
        line(x,y,x,y+2,32)
        dot(x,y,36 if x%4==0 else 35)
        if x%4==1:dot(x,y+1,39)
bell(341,77)

def shard(x,y,w,h,t,u):
    tip=x+t,y-h
    p=(x+t-w,y-h+h//4)
    q=(x+t+w,y-h+h//3)
    poly([(x-w,y),p,tip,q,(x+w,y)],u+1)
    poly([(x-w+1,y),p,tip,(x+t+1,p[1]),(x,y-4)],u+4)
    poly([tip,(x+t+1,p[1]),q],u+6)
    line(*p,*tip,u+7)
    line(*p,x-w+1,y-7,u+5)
    line(x+t+1,p[1],x,y-11,u+6)
    dot(*tip,u+8)
for x,y in [(33,167),(129,154),(228,210),(427,211),(489,189)]:
    for s in (-1,1):
        for v in range(3): shard(x+s*(13-5*v),y+3,r(2,5),r(15,35),s*r(4,11),56)
    shard(x,y,6,39,-4,56)
    for k in range(15):
        u,v=x+r(-19,19),y+r(-5,5)
        ellipse(u,v,r(2,6),r(1,4),r(32,36))
        line(u-1,v-2,u+2,v-2,r(58,62))
    star(x-5,y-33,64)
for x in [55,146,265,395,410,505]:
    y=int(center[x])-r(39,53)
    line(x,y-30,x,y,32)
    line(x+1,y-25,x+1,y,35)
    ellipse(x,y+3,4,6,77,33)
    ellipse(x,y+3,2,4,81,79)
    line(x,y+1,x,y+5,84)
    line(x-4,y-2,x+4,y-2,34)
    line(x-3,y+8,x+3,y+8,37)
    dot(x,y+10,81)

# Crops of tiny phosphorescent mushrooms in the near dark.
for x0,y0 in [(61,155),(104,169),(193,182),(267,232),(465,205),(378,246)]:
    for t in range(8):
        x=x0+r(-12,10)
        y=y0+r(-6,4)
        w=r(1,4)
        line(x,y,x-1,y+w+2,68)
        ellipse(x,y,w,w//2+1,70)
        line(x-w,y+1,x+w,y+1,66)
        dot(x-1,y-1,73)
a=np.asarray(img)

# Append a miniature sprite sheet using the same poses and sockets as the game.
ids = {k:int(v) for k,v in re.findall(r'#define SPR_(\w+) (\d+)', (game/'src/art.h').read_text())}
ship = set(range(ids['HERO'], ids['HERO']+9)) | {ids['GUN'], ids['FLAME']+4, ids['FLAME']+5}
assert max(ship) < 80

raw=P.tobytes()+b(cam)+b(course)+b(bank)+b(4+4*np.sin(A*3))
raw+=a.reshape(H,-1,4).transpose(0,2,1).copy().tobytes()
def add(id,pix,x,y):
    global raw
    h,w=pix.shape
    raw+=struct.pack('<BBBbb',id,w,h,x,y)+pix.reshape(h,-1,4).transpose(0,2,1).copy().tobytes()
for file in sorted((game/'data/shared').glob('sprites*.bin')):
    d=file.read_bytes()
    i=0
    while d[i:i+2]!=b'\xff\xff':
        n,w,h,x,y,_=struct.unpack_from('<HBBbbH',d,i)
        i+=8
        if n in ship:
            pix=np.frombuffer(d[i:i+w*h],np.uint8).reshape(h,w)
            add(n,pix,x,y)
        i+=w*h
for phase in range(4):
    p=np.zeros((5,4),'uint8')
    p[2,1]=[70,72,74,72][phase]
    if phase==2:p[1,1]=p[3,1]=p[2,0]=p[2,2]=70
    add(80+phase,p,1,2)
raw += bytes([255])
Path(sys.argv[1]).write_bytes(raw + struct.pack('<I', len(raw)))
