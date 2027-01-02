"""Sky details for the three crossings leading up to the Moon Gate.
All coordinates are native pixels. Scenery uses the cycling ranges below 127
so it recedes behind shots and actors even during the lightning flash.
"""
import random
import numpy as np
from PIL import Image, ImageDraw


def birds(b, x, y):
    for u,v in ((0,0),(10,-4),(18,1),(24,-6),(37,-2)):
        a, t = x+u, y+v
        b.line([(a-3,t-1),(a-1,t),(a,t+1),(a+2,t-1),(a+4,t-1)], 43)
        b.point((a-2,t-2), 34)


def sunrise():
    """Sun on a bank of terraced clouds. The skyline repeats every 512 px."""
    rng = random.Random(391)
    y,x = np.mgrid[:124,:512]
    d = np.hypot(x-196, y-44)
    v = 1 + .21*y + np.maximum(0, 1-d/94)**2*20
    a = np.rint(v).astype('uint8')
    a[d<=27] = 38
    a[d<=26] = np.where(y[d<=26]<48,40,39)
    im = Image.fromarray(a)
    b = ImageDraw.Draw(im)
    for _ in range(72):
        x,y = rng.randrange(512), rng.randrange(34)
        b.point((x,y), rng.randrange(10,21))
    # Three tapered bands crossing the sun. Paired light and shadow stripes.
    for x,y,w in [(26,35,100),(102,54,102),(158,63,125),(201,40,81),
                  (312,32,104),(404,49,94),(11,69,117),(345,55,80)]:
        b.polygon([(x,y),(x+w*2//5,y-3),(x+w*3//5,y-3),(x+w,y)], 10+y//5)
        b.line((x+7,y+1,x+w-21,y+1), 23+y//6)
        b.line((x+w-34,y+3,x+w+4,y+3), 15+y//5)
    # Backlit cumulus. Use several lobes per cluster with narrower light rims.
    for layer in range(2):
        for cx,h in [(0,46),(54,31),(122,52),(178,23),(230,32),(303,61),
                     (362,28),(420,48),(475,34)]:
            xs = np.arange(-66,67)
            top = np.full(xs.shape,124)
            for _ in range(39):
                u = rng.randrange(-51,52)
                r = rng.randrange(4,11)
                v = int(124 - (h-13*layer)*(1-(u/57)**2)*rng.uniform(.5,1.05))
                top = np.minimum(top, np.where(abs(xs-u)<=r,
                     v-np.sqrt(np.maximum(0,r*r-(xs-u)**2)),124))
            for u,t in zip(xs,top):
                i,j = int(cx+u+layer*23)%512,int(t)
                if j>=124:
                    continue
                b.line((i,j,i,123), 18+layer*3)
                thickness = int(4 + 3*np.sin(.18*u) + 2*np.cos(u*.3))
                for k,light in [(13+thickness,22),(5+thickness,25),(thickness,30),(1,34),(0,38)]:
                    b.line((i,j,i,j+max(0,k)),light-layer*3)
    for _ in range(96):
        x,y = rng.randrange(512),rng.randrange(80,124)
        b.line((x,y,x+rng.randrange(4,51),y),rng.choice((22,24,26)))
    birds(b, 127, 46)
    birds(b, 356, 65)
    # The long aqueducts stand in front of distant needles of rock.
    for x,h in [(1,9),(28,26),(81,16),(105,30),(145,14),(225,24),
                (241,18),(302,13),(390,20),(440,24),(488,13)]:
        y = 124-h
        b.polygon([(x-26,123),(x-7,y+8),(x-3,y+7),(x,y),(x+6,y+3),
                   (x+13,y+15),(x+26,123)],49)
        b.polygon([(x-15,123),(x-5,y+9),(x,y),(x+2,y+7),(x,123)],52)
        b.line([(x,y),(x+6,y+3),(x+11,y+12)],55)
        b.line([(x+3,y+3),(x+7,y+13),(x+7,123)],47)
        for i in range(3, h, 5):
            b.line((x-i//2,y+i,x+i//2,y+i),51)
            b.line((x-i//3,y+i+2,x+2,y+i+2),48)
    return np.array(im)


def storm(p,slot):
    """Cold wind streaks under the clouds, gulls silhouetted in the shafts."""
    im = Image.fromarray(p)
    b = ImageDraw.Draw(im)
    rng = random.Random(831+slot)
    for _ in range(13):
        x,y = rng.randrange(8,98),rng.randrange(62,115)
        b.line((x,y,x+rng.randrange(4,23),y),int(p[y,x])+2 if p[y,x]<35 else 37)
    if slot == 2:
        birds(b,48,75)
    for x,y in [[(28,78),(95,67)],[(81,79)],[(76,19),(23,33),(40,25)],[(35,60)]][slot]:
        b.line((x-2,y,x+2,y),21)
        b.line((x,y-2,x,y+2),21)
        b.point((x,y),35)
    return np.array(im)


def foundry(p,slot):
    """Rows of iron links, counterweights and sparks behind the machinery."""
    im = Image.fromarray(p)
    b = ImageDraw.Draw(im)
    for x,y in [[(9,65),(102,38)],[(27,57),(109,76)],[(15,48)],[(13,69),(90,49)]][slot]:
        for t in range(y%7-7,y,7):
            b.rectangle((x-2,t,x+2,t+5),outline=1)
            b.line((x+2,t+1,x+2,t+4),13)
            b.line((x,t+3,x,t+8),2)
        b.polygon([(x,y-2),(x+5,y+5),(x,y+16),(x-5,y+5)],2)
        b.line([(x,y-2),(x+5,y+5),(x,y+16)],17)
        b.line([(x-2,y+5),(x,y+1),(x+2,y+5),(x,y+10),(x-2,y+5)],21)
    rng = random.Random(42+slot)
    for _ in range(48):
        x,y = rng.randrange(2,126),rng.randrange(30,124)
        b.line((x,y,x,y+rng.choice((0,0,1,2))),rng.randrange(15,28))
    return np.array(im)
