"""The drowned organ gallery. Eight 128-pixel bays using the nave's inks."""
from math import cos, sin, tau
from random import Random

from PIL import Image, ImageDraw


def paint():
    rng = Random(501)
    im = Image.new("P", (1024, 124))
    pen = ImageDraw.Draw(im)
    line, box, poly = pen.line, pen.rectangle, pen.polygon
    dot, oval = pen.point, pen.ellipse

    # Cool shafts of light behind a distant, partly collapsed cloister.
    for y in range(124):
        for x in range(1024):
            u = (x + y*.52) % 256
            d = min(abs(u-89), abs(u-183)*1.6)
            beam = max(0, 1-d/61)
            k = 6 + y*.132 + beam*9
            if d < 6 or 10 < d < 18 or 27 < d < 31:
                k += beam*6
            dot((x,y), int(k + .45*((x+y) & 1)))
    for x in range(-16, 1040, 32):
        h = rng.randrange(61, 93)
        poly([(x,h+12),(x+3,h),(x+6,h+12),(x+6,123),(x,123)], 11)
        line((x+3,h-6,x+3,h+8), 13)
        line((x+4,h+10,x+4,123), 18)
        for k in (10,12,15):
            pen.arc((x+1,88+k//2,x+35,130),180,360,k,2)

    def jewel(x, y, r):
        for i,k in enumerate((57,116,110,121,124)):
            t = r-i
            poly([(x,y-t-2),(x+t,y),(x,y+t+2),(x-t,y)], k)
        dot((x,y-2), 126)

    def pipes(x, height, count):
        # Each mouth has a bevel and a split reflected highlight.
        for n in range(-count, count+1):
            u = x+n*8
            y = height+abs(n)*8
            for j,k in enumerate((57,110,114,118,113,109,66,57)):
                line((u+j-4,y,u+j-4,123), k)
            for z in (y,y+4,y+16,107):
                line((u-5,z,u+3,z),58,2)
                line((u-4,z,u+1,z),115)
                line((u-3,z,u-2,z),120)
            poly([(u-3,y+8),(u+1,y+8),(u+1,y+13),(u-3,y+11)],57)
            line((u-3,y+12,u+1,y+14),119)
            for z in range(y+22,98,19):
                line((u-1,z,u-1,z+4),120)
        line((x-count*8-5,112,x+count*8+3,112),60,4)

    def wheel(x, y):
        # A copper astrolabe with twelve cells of drowned turquoise glass.
        def at(a,r):
            return x+round(r*cos(a*tau/24)), y+round(r*sin(a*tau/24))
        for i in range(24):
            poly([at(i-.3,59),at(i+.3,59),at(i+.42,51),at(i-.42,51)],64,57)
            line((at(i-.3,58),at(i+.3,58)),69)
        for r,k in ((54,57),(53,68),(52,64),(50,58),(49,115),(48,109),
                    (46,57),(45,119),(44,62),(42,41),(41,19)):
            oval((x-r,y-r,x+r,y+r),k)
        for i in range(0,24,2):
            line((at(i,46),at(i,52)),57)
            dot(at(i+1,47),123)
            poly([at(i,41),at(i+.93,28),at(i,10),at(i-.93,28)],45,57)
            poly([at(i,38),at(i+.71,28),at(i,12),at(i-.71,28)],24,48)
            poly([at(i,38),at(i+.66,28),at(i,14)],31)
            line((at(i,32),at(i,20)),16,2)
            line((at(i,30),at(i,23)),34)
            line((at(i+1,11),at(i+1,40)),61,3)
            line((at(i+1,14),at(i+1,40)),67)
        for r,k in ((15,58),(14,118),(13,110),(11,67),(10,57),(8,46)):
            oval((x-r,y-r,x+r,y+r),k)
        jewel(x,y,6)

    def pier(x):
        for side in (-1,1):
            for d,k in enumerate((59,61,65,58,66,62,57,60,65,68,57)):
                u = x+side*d
                line((u,0,u,123),k)
            # Mouldings that vanish into the flood.
            for y in (18,93,106,119):
                for i,k in enumerate((57,68,64,59,57)):
                    line((x,y+i,x+side*(15-i//2),y+i),k)
            for y in (14,102):
                line((x,y,x+14*side,y),114)
        for y in range(30,90,16):
            oval((x-3,y-5,x+3,y+5),60,67)
            line((x-2,y-2,x-2,y+2),71)
            line((x,y+3,x,y+12),58,3)
            line((x-1,y+3,x-1,y+12),66)
        jewel(x,18,6)

    for x in range(0,1024,128):
        # Curving ribs frame the distant architecture. The upper vault
        # drops out in alternate bays to leave open water behind the pipes.
        for side in (-1,1):
            for i,k in enumerate((57,64,67,62,59,66,61,57,44,48,42)):
                u = x+64
                line([(u, i-7),(u+side*32,7+i),(u+side*(48-i//2),26+i),
                      (u+side*(57-i),50+i),(u+side*(57-i),123)],k)
        if x in (256,768):
            wheel(x+64,69 if x==256 else 93)
        elif x in (0,512):
            pipes(x+64,22 if not x else 45,5)
        else:
            for d in (25,103):
                pipes(x+d,51+(d%17),1)
            for d,h in ((46,36),(82,22)):
                u=x+d
                for z in range(0,h,6):
                    oval((u-1,z,u+1,z+5),60,65)
                jewel(u,h+3,5)
                line((u,h+11,u,h+15),66)
        for _ in range(25):
            u,y=x+rng.randrange(21,107),rng.randrange(6,123)
            if rng.randrange(4):
                dot((u,y),rng.choice((25,28,30)))
            else:
                oval((u,y,u+2,y+3),outline=23)
                dot((u+1,y),34)
    # Two torn choir pennants survive in the lee of the piers.
    for x, y in ((171, -9), (702, 4)):
        poly([(x,y),(x+34,y),(x+33,y+46),(x+30,y+39),(x+29,y+55),
              (x+24,y+52),(x+20,y+65),(x+16,y+61),(x+13,y+70),
              (x+11,y+49),(x+7,y+54),(x+5,y+46),(x+3,y+49)],108,57)
        for dx,k,h in ((3,114,41),(5,112,44),(9,110,45),(12,109,48),
                       (16,106,56),(24,111,47),(29,114,36)):
            line((x+dx,y,x+dx+1,y+h),k,2)
        for j in (0,1,7,9):
            line((x-2,y+j,x+36,y+j),65 if j in (1,9) else 57)
        for side in (-1,1):
            line([(x+17,y+44),(x+17+side*11,y+29),(x+17,y+14)],115)
        jewel(x+17,y+29,6)
    for x in range(0,1025,128):
        pier(x)
    # Piles of shattered tracery and ribbons of weed at the waterline.
    for x in (11,119,259,381,420,627,655,773,882,984):
        for j in range(16):
            u=x+rng.randrange(-42,43)
            y=121-rng.randrange(2,7)-max(0,18-abs(u-x))//2
            r=rng.randrange(5,14)
            poly([(u-r,y+9),(u-r//2,y),(u+3,y-2),(u+r,y+5),
                  (u+r+1,124),(u-r,124)],59,57)
            line([(u-r,y+9),(u-r//2,y),(u+3,y-2),(u+r,y+5)],66)
            line((u+2,y,u+4,y+6),62)
        for j in range(6):
            u=x+rng.randrange(-13,14)
            h=rng.randrange(12,40)
            slant=rng.choice((-1,1))
            for z in range(h):
                a=u+round(slant*(z*.25+3*sin(z*.23+j)))
                line((a,122-z,a+2,122-z),41)
                dot((a+2,122-z),48 if z < h-4 else 52)
    for _ in range(210):
        x,y = rng.randrange(1024),rng.randrange(119,124)
        line((x,y,x+rng.randrange(2,15),y),rng.choice((12,17,23,26,30)))
    return im
