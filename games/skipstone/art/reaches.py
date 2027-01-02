"""Beyond the four midbosses. One continuous 1024-pixel skyline per crossing.

The inks are the same ones the water tables and lightning use in each stage.
Only the offline painter knows about the architecture, all the player loads
is a fresh set of row and strip sources for the ordinary scroll.
"""
from math import cos, sin, pi
from pathlib import Path
from random import Random

import numpy as np
from PIL import Image, ImageDraw

W, H = 1024, 124
SKY, FAR, NEAR = 1, 41, 57


def atmosphere(stage, sun, radius):
    rng = Random(501 + stage)
    y, x = np.mgrid[:H, :W]
    d = np.hypot(x - sun, y - 54)
    z = 1 + .26*y + 12*np.exp(-np.maximum(d-radius, 0)/17)
    if stage == 3:
        z = 2 + .22*y + 7*np.sin(x*pi/128)**8 * (y/128)
    z += np.array([[0, .6], [.85, .3]])[y % 2, x % 2]
    frame = Image.fromarray(z.astype(np.uint8))
    p = ImageDraw.Draw(frame)
    for _ in range(165):
        a,b = rng.randrange(W),rng.randrange(68)
        p.point((a,b), rng.randrange(15,32))
    if stage != 3:
        for i,k in enumerate([32,36,38,39,40]):
            r = radius-i
            p.ellipse((sun-r,54-r,sun+r,54+r),k)
        for _ in range(43):
            a,b = rng.randrange(-radius,radius),rng.randrange(-radius,radius)
            if a*a+b*b < (radius-5)**2:
                p.line((sun+a,54+b,sun+a+3,54+b),38)
    # Tapering cloud shelves, fading into the lower haze.
    for _ in range(54):
        a,b = rng.randrange(65,W-70),rng.randrange(9,99)
        hue = round(b*.26) + rng.randrange(4,8)
        for _ in range(rng.randrange(4,12)):
            u,v = a+rng.randrange(-30,20), b+rng.randrange(-4,3)
            w = rng.randrange(9,44)
            p.line((u,v,u+w,v),hue)
            p.line((u+3,v-1,u+w//2,v-1),hue-1)
        p.line((a-30,b+3,a+18,b+3),hue+3)
    # Mountain profiles meet exactly at the wrap. Slivers on the sun side
    # keep the ridges legible through dusk and the palette flashes.
    for layer in range(2):
        k = FAR+5-3*layer
        peaks = [(a,rng.randrange(64,100)+14*layer) for a in range(0,W,16)]
        peaks += [(W,peaks[0][1])]
        for (a,b),(c,e) in zip(peaks,peaks[1:]):
            p.polygon([(a,H),(a,b),(c,e),(c,H)],k)
            if (e-b)*(sun-a)>0:
                p.polygon([(a,b),(c,e),(c-5,e+5)],k+2)
        for i in range(90):
            a,b = rng.randrange(0,W-26),rng.randrange(90+13*layer,124)
            p.line((a,b,a+rng.randrange(6,27),b),k+1)
    return frame, p, rng


def drum(p, x, top, base, r, k=NEAR):
    """Turned stone or sheet metal with a hard rim and reflected edge."""
    for x0,j in [(-10,1),(-9,6),(-8,9),(-6,7),(-3,6),(1,5),(4,3),(7,1),(9,4),(10,0)]:
        u = x + round(x0*r/10)
        p.rectangle((u,top,x+r,base),k+j)
    for y in (top,base-3):
        for i,j in enumerate((9,5,2,0)):
            p.line((x-r-2,y+i,x+r+2,y+i),k+j)
        p.line((x-r-1,y,x-r+4,y),k+12)
        p.point((x+r,y+1),k+8)


def wheel(p, x, y, r, clock=False):
    """Pierced wheel with mortised spokes, bolts and a toothed crown."""
    def xy(i, length):
        return x+round(cos(i*pi/12)*length), y+round(sin(i*pi/12)*length)
    for i in range(24):
        p.polygon([xy(i+u,r+v) for u,v in
                   [(-.36,-2),(-.32,3),(.32,3),(.36,-2)]],60,57)
        p.line([xy(i-.25,r+3),xy(i+.25,r+3)],66)
    for i in range(0,24,3):
        for j,k in [(7,57),(5,63),(2,59)]:
            p.line([(x,y),xy(i,r-3)],k,j)
        p.line([xy(i-.25,9),xy(i-.14,r-4)],67)
    for n,k in [(0,57),(1,67),(2,62),(4,60),(5,65),(6,57)]:
        v = r-n
        box = (x-v,y-v,x+v,y+v)
        p.ellipse(box,outline=k)
        p.arc(box,184,290, min(k+3,72))
    for i in range(24):
        p.line([xy(i,r-2),xy(i,r-4)],68 if not i%2 else 58)
    if clock:
        v = r-7
        p.ellipse((x-v,y-v,x+v,y+v),60,69)
        for i in range(48):
            p.line([xy(i/2,v-2),xy(i/2,v-(6 if i%4==0 else 3))],70 if i%4==0 else 65)
        for i,l in [(14,v-10),(21,v-3)]:
            p.line([(x,y),xy(i,l)],57,5)
            p.line([(x,y),xy(i,l)],70,2)
    for n,k in [(9,57),(8,66),(7,62),(5,59),(3,68),(2,64)]:
        p.ellipse((x-n,y-n,x+n,y+n),k)


def sky_lock():
    im,p,rng = atmosphere(1,326,32)
    # Distant spires, aqueduct and lanterns.
    for a in range(9,W,17):
        b = rng.randrange(65,105)
        p.rectangle((a-6,b,a+6,H),44)
        p.polygon([(a-7,b),(a,b-15),(a+7,b)],43)
        p.line((a,b-19,a,b-5),46)
        for u in (-4,0,4):
            p.line((a+u,b+4,a+u,b+9),49)
    for x in range(0,W+1,64):
        for r,k in [(35,58),(33,63),(31,65),(30,60),(26,58),(24,68)]:
            p.arc((x-r,100-r,x+r,100+r),180,360,k)
            for u in (x-r,x+r):
                p.line((u,100,u,H),k)
        drum(p,x-32,89,124,8)
        for i in range(9):
            a = (i-4)*pi/10
            p.line([(x+round(t*sin(a)),100-round(t*cos(a))) for t in (25,31)],61)
    for i,k in enumerate([69,63,59,64,61,61,58,66,59]):
        p.line((0,60+i,W,60+i),k)
    for a in range(0,W,8):
        p.line((a,56,a,60),61)
        p.line((a,56,a+7,56),65)
        p.point((a,56),69)
    for x,r in [(28,23),(126,33),(202,19),(424,25),(547,32),(737,20),(918,38)]:
        wheel(p,x,110,r)
    for x,y,r in [(77,24,16),(222,43,11),(391,34,13),(488,22,18),
                  (615,51,10),(686,24,15),(813,27,17),(968,48,11)]:
        drum(p,x,y,124,r)
        p.polygon([(x-r-2,y),(x-4,y-10),(x,y-20),(x+3,y-10),(x+r+2,y)],60)
        p.line([(x-r,y-1),(x-3,y-10),(x,y-18)],67)
        p.line((x-2,y-9,x-4,y-1),64,2)
        p.line((x,y-24,x,y-15),69)
        for u in (-7,-2,3,8):
            p.rectangle((x+u-1,y+7,x+u+1,y+16),58)
            p.line((x+u,y+8,x+u,y+14),68 if u<4 else 65)
        drum(p,x,y+18,y+25,r+2)
        p.rectangle((x-r+4,y+29,x+r-4,124),58)
        # Split the stream into irregular ribbons, spray and plunging foam.
        for u in range(x-r+6,x+r-5):
            c = rng.choice([46,48,50,51,54])
            p.line((u,y+31,u,H),c)
            v = rng.randrange(y+32,107)
            p.line((u,v,u,v+rng.randrange(2,15)),c+2)
        for _ in range(36):
            u,v = rng.randrange(x-r,x+r),rng.randrange(116,125)
            p.ellipse((u-2,v-2,u+3,v+2),rng.randrange(49,56))
    for x,y,r in [(750,58,46),(148,72,35)]:
        wheel(p,x,y,r,True)
        # A sunburst of gilt and a turquoise enamel pivot.
        for i in range(12):
            u = x+round(cos(i*pi/6)*(r-4))
            v = y+round(sin(i*pi/6)*(r-4))
            p.rectangle((u-1,v-1,u+1,v+1),153)
            p.point((u,v-1),156)
        p.ellipse((x-8,y-8,x+8,y+8),outline=154)
        p.ellipse((x-4,y-4,x+4,y+4),142,146)
        p.point((x-1,y-2),72)
    for x in (4,46,262,362,517,641,843,979):
        for u in range(x,x+24):
            n = rng.randrange(2,7) + (u%5==1)*rng.randrange(3,14)
            p.line((u,60,u,60+n),59)
            for v in range(58,60+n,2):
                p.line((u,v,u+1,v-1),rng.choice((61,62,64,65)))
            if u%3:
                p.line((u,58,u+1,57),67)
    return im


def boneyard():
    im,p,rng = atmosphere(2,237,36)
    # The masts behind the bones list at different angles.
    for x,y,s in [(58,19,-1),(157,54,1),(307,41,1),(395,26,-1),(484,59,-1),
                  (611,22,1),(691,65,-1),(818,34,1),(925,16,-1),(984,62,1)]:
        def point(u,v):
            return x+u+s*(v-y)//6,v
        for u in (-37,31):
            p.line([point(0,y+7),point(u,115)],44)
        p.line([point(0,y),point(0,122)],41,3)
        p.line([point(-1,y),point(-1,115)],48)
        p.polygon([point(0,y+3),point(-21,y+8),point(-11,y+9),
                   point(-23,y+13),point(0,y+10)],43)
        for i in range(2):
            v = y+19+i*25
            p.line([point(-24,v-5*s),point(24,v+5*s)],42,3)
            p.line([point(-22,v-1-5*s),point(22,v-1+5*s)],48)
            for u in range(-19,20):
                h = v+s*u//5+2
                t = int(15*cos(u*.08))+rng.randrange(-3,6)
                if (u+v)%13 < 2: continue
                p.line([point(u,h),point(u-3,h+max(t,2))],45 if u%8 else 46)
        p.polygon([(x-37,101),(x,110),(x+50,99),(x+40,121),(x-25,124)],42)
        for u in range(x-22,x+34,8):
            p.rectangle((u,112,u+2,114),49)
    # Sea dragon spines and broken ribs. Vary the curvature and not just height.
    for start,length,flip in [(168,7,-1),(387,9,1),(881,6,-1)]:
        for i in range(length):
            x = start + flip*i*23
            y = int(46+1.9*(i-2)**2)+rng.randrange(10)
            def rib(pts):
                return [(x+u*flip,y+round(v*(124-y)/76)) for u,v in pts]
            p.polygon(rib([(-15,76),(-13,50),(-8,26),(0,9),(16,0),(7,12),
                           (0,25),(-2,43),(1,59),(8,76)]),61,57)
            p.polygon(rib([(-12,63),(-11,46),(-4,22),(1,10),(14,1),
                           (5,10),(-1,23),(-7,45),(-6,59)]),65)
            p.line(rib([(-12,44),(-6,24),(0,11),(13,2)]),69)
            p.line(rib([(-4,47),(-3,60),(4,76)]),63,2)
            for h in [42,60,67]:
                p.line(rib([(-11,h),(-8,h+1),(-7,h-1)]),60)
            if i>0:
                p.line(rib([(-7,46),(-18,50),(-30,43)]),59)
    def skull(x,y,s):
        def draw(pts,c,edge=None):
            p.polygon([(x+u*s,y+v) for u,v in pts],c,edge)
        # Horns and zygomatic arch.
        for u,v in [(8,-5),(19,5),(12,17)]:
            draw([(u,v+14),(u-26,v-2),(u-43,v-23),(u-34,v+1),
                  (u-12,v+20),(u,v+23)],62,57)
            draw([(u-41,v-20),(u-30,v-3),(u-5,v+11),(u-25,v+4)],67)
        draw([(-13,45),(-6,17),(5,5),(29,0),(44,7),(50,20),(90,34),(98,46),
              (91,58),(43,53),(20,69),(5,60),(-6,67)],64,57)
        draw([(-6,37),(1,16),(15,6),(32,3),(44,9),(53,24),(40,22),(22,18),
              (7,27)],67)
        draw([(-4,20),(5,6),(28,1),(40,6),(20,5),(3,13)],70)
        draw([(31,40),(50,22),(85,33),(96,45),(72,39),(48,41)],66)
        draw([(50,23),(87,34),(90,38),(77,33),(55,29)],69)
        draw([(-12,47),(-5,25),(-3,46),(11,51),(25,47),(42,49),(39,55),
              (22,68),(8,60),(-6,66)],60)
        draw([(1,36),(5,23),(16,16),(33,20),(38,27),(27,43),(12,45)],59,63)
        draw([(4,35),(8,23),(20,19),(34,24),(28,34),(16,41)],57)
        draw([(11,45),(25,42),(35,31),(30,42),(18,47)],68)
        draw([(68,42),(80,38),(90,43),(85,49),(74,48)],59,63)
        draw([(42,5),(32,14),(37,14),(30,20),(39,14),(35,13)],60)
        draw([(45,52),(96,56),(91,74),(37,76)],57)
        for u in range(46,96,7):
            v = 50 + (u-46)//9
            draw([(u,v),(u+6,v+1),(u+2,v+rng.randrange(7,17))],66,61)
        draw([(10,62),(35,61),(60,71),(96,67),(79,83),(15,80)],63,58)
        draw([(15,63),(35,62),(58,72),(40,69)],67)
        for _ in range(28):
            u,v = rng.randrange(39,70),rng.randrange(39,49)
            p.line((x+u*s,y+v,x+u*s+1,y+v),rng.choice((61,63,67)))
    skull(288,50,-1)
    skull(640,36,1)
    for x in range(0,W,7):
        y = rng.randrange(114,124)
        p.polygon([(x-9,124),(x,y),(x+12,124)],59)
        p.line((x-6,y+6,x,y),64)
    # One last fractured prow just where the panorama wraps.
    for x in (0,W):
        p.polygon([(x-48,123),(x-25,109),(x+18,95),(x+11,102),
                   (x+9,114),(x-4,124)],58)
        for v in range(3):
            p.line((x-32,112+v*4,x+12-v*2,97+v*4),63-v)
        for u in range(-23,9,7):
            y = 106-u//3
            p.rectangle((x+u,y,x+u+2,y+2),67 if u%2 else 57)
        p.line((x-15,108,x-23,58),57,3)
        p.line((x-16,108,x-24,59),64)
        p.line([(x-22,64),(x+6,91),(x+10,99)],59)
        p.line((x-21,75,x+1,67),60,2)
        p.line((x-21,75,x-38,81),60,2)
    return im


def heart():
    im,p,rng = atmosphere(3,350,28)
    for x in range(14,W,35):
        y = rng.randrange(40,91)
        p.rectangle((x,y,x+14,H),42)
        p.rectangle((x-2,y,x+16,y+6),45)
        for u in range(3,14,4):
            p.line((x+u,y+10,x+u,y+25),51)
        p.line((x+7,y-1,x+7,y-37),43,5)
    for x,y,r in [(8,92,28),(W+8,92,28),(91,44,32),(198,97,30),(214,29,39),(332,72,48),
                  (406,43,26),(495,108,31),(636,41,33),(748,85,32),
                  (842,38,50),(914,82,27),(987,41,31)]:
        wheel(p,x,y,r)
    # Glowing metal falls from spouts on the pressure pipes.
    for x,y,r in [(51,79,18),(157,49,22),(278,27,12),(389,92,18),(478,52,15),
                  (581,38,26),(704,60,16),(796,33,12),(945,57,20)]:
        drum(p,x,-6,y,r)
        for v in range(6,y-15,17):
            drum(p,x,v,v+5,r)
            for u in range(x-r+4,x+r,9):
                p.point((u,v+2),69)
        drum(p,x,y-10,y+3,r+3)
        for u in range(-r+4,r-3):
            c = 31 - round(8*(u/(r-3))**4) + rng.randrange(-2,1)
            p.line((x+u,y+4,x+u,H),c)
            v = rng.randrange(y+4,116)
            p.line((x+u,v,x+u,v+12),c+2)
        p.line((x-r+4,y+4,x+r-4,y+4),31)
        for _ in range(54):
            u,v = x+rng.randrange(-r*2,r*2),rng.randrange(109,127)
            p.ellipse((u-3,v-2,u+3,v+3),rng.randrange(24,36))
    # Chains descend from the travelling beam to the riveted crucibles.
    for x,y in [(106,98),(320,76),(539,106),(671,89),(866,73)]:
        for u in [x-22,x+22]:
            for v in range(y,-15,-9):
                p.ellipse((u-3,v-9,u+3,v+2),outline=57,width=2)
                p.line((u-2,v-7,u-2,v-2),64)
                p.line((u,v-1,u,v+3),61,2)
        p.polygon([(x-27,y),(x+27,y),(x+18,y+42),(x-18,y+42)],59,57)
        p.polygon([(x-22,y),(x-8,y),(x-6,y+40),(x-15,y+40)],64)
        p.polygon([(x+11,y),(x+22,y),(x+14,y+38)],62)
        drum(p,x,y+1,y+9,26)
        drum(p,x,y+32,y+39,19)
        p.ellipse((x-25,y-4,x+25,y+3),34,57)
        p.ellipse((x-23,y-2,x+23,y+2),39)
        for u in range(x-19,x+20,7):
            p.rectangle((u,y+5,u+1,y+6),57)
            p.point((u,y+5),68)
        for r,k in [(11,57),(10,67),(9,61),(6,58),(5,30),(3,38)]:
            p.polygon([(x,y+20-r),(x+r,y+20),(x,y+20+r),(x-r,y+20)],k)
        for _ in range(27):
            u,v = rng.randrange(x-20,x+21),rng.randrange(y-24,y-3)
            p.line((u,v,u+1,v+2),rng.randrange(28,40))
    return im


def starfall():
    im,p,rng = atmosphere(4,242,41)
    for x,y in [(91,14),(370,27),(456,8),(609,35),(750,25),(932,18)]:
        for i in range(34):
            p.line((x+i*2,y-i,x+i*2+2,y-i-1),max(10,38-i))
        p.line((x-3,y,x+3,y),37)
        p.line((x,y-3,x,y+3),39)
    for x in range(0,W,8):
        y = rng.randrange(91,118)
        p.polygon([(x-8,124),(x,y),(x+10,124)],42)
    # Rows of upswept eaves, bells catching the light below each corner.
    def palace(x,y,tiers):
        p.line((x,y-20,x,y),58)
        for v in range(y-14,y,4):
            p.ellipse((x-1,v-1,x+1,v+1),67)
        for i in range(tiers):
            v,r = y+i*21,19+4*i
            p.rectangle((x-r+6,v+3,x+r-6,124),59)
            for u in range(x-r+9,x+r-7,5):
                p.rectangle((u,v+7,u+2,v+13),64)
                p.line((u,v+8,u,v+11),34)
                p.line((u,v+10,u+2,v+10),62)
            p.line((x-r+5,v+15,x+r-5,v+15),66)
            p.line((x-r+5,v+16,x+r-5,v+16),57)
            for s in (-1,1):
                def roof(pts,k):
                    p.polygon([(x+s*u,v+t) for u,t in pts],k)
                roof([(0,-11),(9,-3),(r-6,0),(r+2,-4),(r-1,2),
                      (r-8,5),(0,5)],58)
                roof([(0,-10),(8,-3),(r-7,1),(r+1,-2),(r-5,3),(0,2)],62 if s<0 else 60)
                p.line([(x,v-11),(x+s*8,v-4),(x+s*(r-6),v),(x+s*(r+2),v-4)],67)
                u = x+s*(r-4)
                p.line((u,v+3,u,v+9),58)
                p.rectangle((u-1,v+7,u+1,v+8),29)
            p.line((x-r+7,v+4,x+r-7,v+4),65)
    for args in [(61,40,4),(370,63,3),(494,33,4),(777,55,3),(911,30,4)]:
        palace(*args)
    # Fox guardians face each other across the stair to the shrine.
    def guardian(x,y,s):
        def stone(pts,k):
            p.polygon([(x+s*u,y+v) for u,v in pts],k)
        # Curled tail, haunch, upright breast and tucked forelegs.
        stone([(-11,67),(-32,50),(-34,28),(-42,14),(-42,30),(-52,46),
               (-51,61),(-37,76),(-13,78)],58)
        stone([(-40,25),(-39,38),(-47,51),(-44,60),(-32,69),(-48,61),
               (-50,45)],64)
        stone([(-28,76),(-30,60),(-22,47),(-12,39),(-8,17),(14,27),(16,44),
               (12,55),(11,71),(22,74),(21,78)],58)
        stone([(-28,65),(-27,57),(-11,40),(-5,35),(4,52),(-8,47),(-22,56)],63)
        stone([(-8,35),(13,28),(14,44),(8,58),(-1,46),(4,48)],65)
        stone([(9,54),(7,73),(18,74),(14,71),(12,57)],63)
        stone([(-24,74),(-18,60),(-9,55),(-4,63),(-11,70),(-2,74)],61)
        stone([(-15,8),(-20,-14),(-4,-2),(5,0),(16,-14),(15,6),(20,13),
               (18,16),(29,19),(24,25),(15,25),(7,33),(-11,26),(-19,18)],58)
        stone([(-13,6),(-16,-9),(-4,1),(10,4),(17,12),(7,12),(-7,8)],64)
        stone([(12,5),(15,-9),(6,2)],66)
        stone([(-11,12),(2,9),(14,13),(17,18),(27,20),(22,24),(12,23),
               (4,29),(-6,21),(3,21)],65)
        stone([(-5,10),(3,18),(13,17),(9,14)],57)
        stone([(1,14),(9,16),(6,17)],35)
        stone([(16,18),(26,20),(19,21)],69)
        stone([(11,21),(24,23),(15,23)],60)
        stone([(-9,28),(8,33),(15,29),(15,35),(9,38),(-11,31)],46)
        for r,k in [(5,57),(4,30),(3,62),(1,39)]:
            p.ellipse((x+s*9-r,y+38-r,x+s*9+r,y+38+r),k)
        for v,w,k in [(77,36,65),(79,38,61),(82,34,58),(90,38,63)]:
            p.rectangle((x-w,y+v,x+w,124),k)
    guardian(157,32,1)
    guardian(645,26,-1)
    for x0,x1,y in [(68,155,56),(335,507,61),(696,902,58),(920,1030,65)]:
        for x in range(x0,x1):
            t = (x-x0)/(x1-x0)
            v = y+round(65*t*(1-t))
            p.point((x%W,v),58)
            if (x-x0)%23 == 11:
                p.line((x,v,x,v+12),58)
                p.ellipse((x-3,v+3,x+3,v+10),47,59)
                p.line((x-1,v+5,x-1,v+8),30)
                p.point((x,v+6),36)
    for x in (42,111,316,441,570,724,855,981):
        y = rng.randrange(44,78)
        p.line([(x,124),(x-4,y+29),(x+5,y+7)],58,6)
        for u,v in [(-29,21),(-12,13),(8,1),(29,13),(20,24),(-12,36)]:
            a,b = x+u,y+v
            p.line([(x-2,y+36),(a,b+5)],58,3)
            for _ in range(20):
                i,j = rng.randrange(-11,12),rng.randrange(-5,7)
                k = rng.randrange(2,5)
                p.ellipse((a+i-k,b+j-k,a+i+k+1,b+j+k),62+max(0,4-j//2))
                p.line((a+i-1,b+j-k,a+i+2,b+j-k),69 if j>0 else 72)
                if j<0:
                    p.point((a+i-1,b+j-k-1),31)
    for _ in range(60):
        x,y = rng.randrange(W),rng.randrange(25,112)
        p.line((x,y,x+1,y-1),rng.randrange(65,72))
    return im


def write(out):
    for i,paint in enumerate((sky_lock,boneyard,heart,starfall),1):
        chunks = np.asarray(paint()).reshape(H,W//128,128).transpose(1,0,2)
        (Path(out)/'data'/f'stage{i}'/'reach.bin').write_bytes(chunks.tobytes())


if __name__ == '__main__':
    write(Path(__file__).resolve().parents[1])
