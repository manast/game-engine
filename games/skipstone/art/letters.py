"""The logo, the small font and the keys of the start screen."""
from pixels import *
# Outlines of the letters of the logo: 24 rows high, stems 5 wide. (width, outside, holes)
_STEM=[(0,0),(7,0),(6,2),(6,22),(7,24),(0,24),(1,22),(1,2)]
CARVED=dict(
 S=(17,[[(4,0),(16,0),(16,7),(14,7),(12,4),(6,4),(5,5),(5,8),(7,9.6),(13,9.6),(17,13),(17,20),(13,24),(1,24),(1,17),(3,17),(5,20),(11,20),(12,19),(12,15.4),(10,14),(4,14),(0,10),(0,4)]],[]),
 K=(19,[_STEM,[(5.5,11),(12,3),(11,0),(18.6,0),(17,2.6),(11,11),(17,21),(19,24),(11.4,24),(5.5,14)]],[]),
 I=(7,[_STEM],[]),
 P=(17,[_STEM,[(5,0),(13,0),(17,4),(17,11),(13,15),(5,15)]],[[(6,4),(11,4),(12,5),(12,10),(11,11),(6,11)]]),
 T=(18,[[(0,0),(18,0),(18,7),(16,7),(14,4),(11.6,4),(11.6,22),(13,24),(5,24),(6.4,22),(6.4,4),(4,4),(2,7),(0,7)]],[]),
 O=(19,[[(5,0),(14,0),(19,5),(19,19),(14,24),(5,24),(0,19),(0,5)]],[[(7,4),(12,4),(14,6),(14,18),(12,20),(7,20),(5,18),(5,6)]]),
 N=(19,[[(0,0),(6,0),(13,14),(13,2),(12,0),(19,0),(18,2),(18,24),(13.4,24),(6,9),(6,22),(7,24),(0,24),(1,22),(1,2)]],[]),
 E=(17,[[(0,0),(16,0),(16,6),(14,6),(12.6,4),(6,4),(6,10),(10,10),(11,8.6),(12,8.6),(12,15.4),(11,15.4),(10,14),(6,14),(6,20),(13,20),(15,17),(17,17),(16,24),(0,24),(1,22),(1,2)]],[]))
def logo():
    """The winged SKIPSTONE wordmark."""
    word='SKIPSTONE'; gap=3; H=21; W=sum(CARVED[k][0] for k in word)+gap*8+4; c=Canvas(W,H+3); m=np.zeros((H+3,W),bool); x=2; y=1
    for k in word:
        w,out,holes=CARVED[k]; g=np.zeros_like(m); sh=lambda p:c.polym([(a+x,b*H/24+y) for a,b in p])
        for p in out: g|=sh(p)
        for p in holes: g&=~sh(p)
        m|=g; x+=w+gap
    q=np.pad(m,1)
    up,dn,lf,rt=q[:-2,1:-1],q[2:,1:-1],q[1:-1,:-2],q[1:-1,2:]
    # The cut edges face the sky and sea at different angles. Carry a
    # narrow streak of reflected light across adjacent letters.
    face = np.array([0,9,7,8,9,9,9,8,8,7,8,4,5,5,6,6,7,8,8,9,7,5,0,0])[:,None]
    flare = (c.X + c.Y//2) % 29
    c.put(m, 'gold', face + (flare < 3) - (flare == 4))
    c.put(m & (flare < 2) & (face >= 7),'ivory',11)
    c.put(m & ~rt,'gold',np.where(c.Y < 10,5,3))
    c.put(m & ~dn,'crimson',3)
    c.put(m & ~lf,'gold',np.where(c.Y < 11,9,8))
    c.put(m & ~up,'ivory',11)
    c.put(m & dn & ~np.roll(dn,-1,axis=0) & up & rt & lf, 'gold', 7)
    c.put(m & rt & ~np.roll(rt,-1,axis=1) & up & dn, 'gold', face-1)
    c.put((up|dn|lf|rt)&~m,'steel',0)
    # Wing tips echo the kingfisher's bank. Keep the centre of the text fixed.
    frame = Canvas(W+74,H+11)
    frame.over(c.p,37,3)
    for sign,origin in ((1,1),(-1,frame.w-2)):
        def points(*pts):
            return [(origin+sign*x,y) for x,y in pts]
        for j in range(3):
            x,y = 7*j, 5+j*7
            a = points((x,y),(33,y+1),(35,y+7),(x+8,y+5))
            frame.poly(a,'steel',0)
            frame.poly(points((x+3,y+1),(32,y+2),(33,y+5),(x+8,y+4)), 'teal',5)
            frame.path(points((x+2,y+1),(x+10,y+2),(31,y+2)),'teal',8)
            frame.path(points((x+9,y+5),(31,y+6)),'gold',6)
            frame.path(points((x+8,y+3),(x+11,y+4),(30,y+4)),'teal',3,on=frame.p!=0)
            frame.path(points((x+8,y+2),(x+12,y+2)),'ivory',11,on=frame.p!=0)
            frame.path(points((x+10,y+5),(x+13,y+5)),'gold',8,on=frame.p!=0)
        frame.crest(origin+sign*30,15,6,'crimson')
        # Facet the ruby under a single light, independent of the wing.
        u=origin+sign*30
        frame.poly([(u,11),(u,15),(u-4,15)],'crimson',8)
        frame.poly([(u,15),(u+4,15),(u,19)],'crimson',5)
        frame.line(u-2,14,u,12,'crimson',10)
        frame.dot(u-1,13,'ivory',11)
        frame.dot(u+1,17,'crimson',8)
    return frame.p
SMALL='ABCDEFGHIJKLMNOPQRSTUVWXYZ.-!:>'
_F='''A 01110 11011 11011 11111 11011 11011 11011|B 11110 11011 11011 11110 11011 11011 11110|C 01111 11000 11000 11000 11000 11000 01111|D 11110 11011 11011 11011 11011 11011 11110|E 1111 1100 1100 1110 1100 1100 1111|F 1111 1100 1100 1110 1100 1100 1100
G 01111 11000 11000 11011 11011 11011 01111|H 11011 11011 11011 11111 11011 11011 11011|I 11 11 11 11 11 11 11|J 0011 0011 0011 0011 0011 0011 1110|K 11011 11011 11010 11100 11010 11011 11011|L 1100 1100 1100 1100 1100 1100 1111
M 1100011 1110111 1111111 1101011 1100011 1100011 1100011|N 110011 111011 111111 110111 110011 110011 110011|O 01110 11011 11011 11011 11011 11011 01110|P 11110 11011 11011 11110 11000 11000 11000|Q 01110 11011 11011 11011 11011 01110 00011|R 11110 11011 11011 11110 11010 11011 11011
S 01111 11000 11000 01110 00011 00011 11110|T 111111 001100 001100 001100 001100 001100 001100|U 11011 11011 11011 11011 11011 11011 01110|V 11011 11011 11011 11011 11011 01110 00100|W 1100011 1100011 1100011 1101011 1111111 1110111 1100011|X 11011 11011 01110 00100 01110 11011 11011
Y 110011 110011 011110 001100 001100 001100 001100|Z 11111 00011 00110 00100 01100 11000 11111
. 00 00 00 00 00 11 11|- 0000 0000 0000 1111 0000 0000 0000|! 11 11 11 11 11 00 11|: 00 11 11 00 11 11 00|> 1000 1100 1110 1111 1110 1100 1000'''
GLYPHS={g[0]:np.array([[int(b) for b in r] for r in g[2:].split()]) for g in _F.replace('\n','|').split('|')}
SMALL_WIDTHS=[GLYPHS[k].shape[1]+1 for k in SMALL]          # to the next character
def small(k):
    """There is no outline on the left: the one of the character before is there."""
    g=GLYPHS[k]>0; h,w=g.shape; c=Canvas(w+1,h+2); m=np.pad(g,((1,1),(0,1))); q=np.pad(m,1); near=q[:-2,1:-1]|q[2:,1:-1]|q[1:-1,:-2]
    c.put(near&~m,'stone',0); c.put(m,'gold',np.where(c.Y<4,9,np.where(c.Y<7,7,6))); return c.p
def cap(c,x,y,w,h):
    """A keycap seen from above: a lit top, and the side below it."""
    c.poly([(x+1,y),(x+w-1,y),(x+w,y+1),(x+w,y+h-1),(x+w-1,y+h),(x+1,y+h),(x,y+h-1),(x,y+1)],'steel',1); m=(c.X>x)&(c.X<x+w-1)&(c.Y>y)&(c.Y<y+h-3); c.put(m,'teal',np.where(c.Y-y<h//2,3,2))
    c.line(x+1,y+1,x+w-2,y+1,'ivory',11); c.line(x+1,y+h-3,x+w-2,y+h-3,'gold',6); c.line(x+1,y+h-2,x+w-2,y+h-2,'steel',4)
def key(i):
    """The keys Z and X, then the arrow keys."""
    if i<2:
        c=Canvas(15,15); cap(c,0,0,15,15); g=GLYPHS['ZX'[i]]>0; m=np.zeros_like(c.p,bool); m[3:10,5:10]=g; c.put(m,'ivory',11); return c.p
    c=Canvas(33,23)
    for x,y,d in((11,0,'u'),(0,12,'l'),(11,12,'d'),(22,12,'r')):
        cap(c,x,y,11,11); r=['..a..','.aaa.','aaaaa']; a=np.array([[q=='a' for q in s] for s in r]); a=dict(u=a,d=a[::-1],l=a.T,r=a.T[:,::-1])[d]; h,w=a.shape; m=np.zeros_like(c.p,bool); X,Y=x+(11-w)//2,y+(9-h)//2; m[Y:Y+h,X:X+w]=a; c.put(m,'ivory',11)
    return c.p


# Eight columns, twelve scanlines. The banner face uses a harder horizon
# than the small in-flight labels and leaves a pixel for the dark return.
BANNER = {
    '1': '18 38 78 78 38 38 38 38 38 38 7e 7e',
    '2': '7e ff e7 07 0f 1e 3c 78 f0 e0 ff ff',
    '3': 'fe ff 07 07 0f 3c 3e 07 07 07 ff fe',
    '4': '0e 1e 3e 7e ee ee ee ff ff 0e 0e 0e',
    '5': 'ff ff e0 e0 fe ff 07 07 07 e7 ff 7e',
    '6': '3e 7e e0 e0 fe ff e7 e7 e7 e7 ff 7e',
    '7': 'ff ff e7 07 0f 0e 1e 1c 3c 38 38 38',
    '8': '7e ff e7 e7 e7 7e ff e7 e7 e7 ff 7e',
    'A': '3c 7e e7 e7 e7 e7 ff ff e7 e7 e7 e7',
    'C': '3f 7f e0 e0 e0 e0 e0 e0 e0 e0 7f 3f',
    'E': 'ff ff e0 e0 e0 fc fc e0 e0 e0 ff ff',
    'F': 'ff ff e0 e0 e0 fe fe e0 e0 e0 e0 e0',
    'G': '3e 7f e7 e0 e0 ef ef e7 e7 e7 7f 3e',
    'H': 'e7 e7 e7 e7 e7 ff ff e7 e7 e7 e7 e7',
    'I': 'f8 f8 70 70 70 70 70 70 70 70 f8 f8',
    'L': 'e0 e0 e0 e0 e0 e0 e0 e0 e0 e0 ff ff',
    'M': 'c3 e7 ff ff db db c3 c3 c3 c3 c3 c3',
    'N': 'c3 e3 e3 f3 f3 db db cf cf c7 c7 c3',
    'O': '3c 7e e7 e7 e7 e7 e7 e7 e7 e7 7e 3c',
    'P': 'fe ff e7 e7 e7 e7 ff fe e0 e0 e0 e0',
    'R': 'fe ff e7 e7 e7 e7 fe fc ee e7 e7 e7',
    'S': '7f ff e0 e0 f0 7e 3f 07 07 07 ff fe',
    'T': 'ff ff ff 3c 3c 3c 3c 3c 3c 3c 3c 3c',
    'V': 'e7 e7 e7 e7 e7 e7 e7 66 66 3c 3c 18',
    'W': 'c3 c3 c3 c3 c3 c3 db db ff ff e7 c3',
    'Y': 'e7 e7 e7 e7 66 7e 3c 3c 3c 3c 3c 3c',
}


def banner(ch):
    face = np.zeros((16,13),bool)
    for y, row in enumerate(bytes.fromhex(BANNER[ch])):
        x = 1 + (11-y)//5
        face[y+1,x:x+8] = row & (128 >> np.arange(8))
    p = np.pad(face,1)
    up, left = p[:-2,1:-1],p[1:-1,:-2]
    down,right = p[2:,1:-1],p[1:-1,2:]
    rim = up | left | down | right
    out = Canvas(13,16)
    out.put(rim | np.roll(rim,1,axis=0),'steel',0)
    out.put(np.roll(face,1,axis=0),'crimson',3)
    # Two-pixel crossbars need a full highlight. Only cut a darker bevel
    # into the long strokes where the face is at least three pixels thick.
    shade = np.array([0,9,8,9,8,7,4,5,6,6,7,8,7,0,0,0])[:,None]
    out.put(face,'gold',shade)
    out.put(face & ~right & left & np.roll(left,1,axis=1),'gold',shade-2)
    out.put(face & ~left,'gold',np.where(out.Y==6,7,9))
    out.put(face & ~up,'ivory',11)
    return out.p


def banner_layout(text, letters):
    x, result = 0, []
    for c in text:
        if c != ' ':
            result.append((f'SPR_BIG + {letters.index(c)}', x))
        x += 5 if c == ' ' else 7 if c == 'I' else 10
    return [(sprite, u-x//2-1) for sprite,u in result]
