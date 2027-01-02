"""Homecoming. A 512-pixel panorama of the city at first light.
All coordinates and ink ramps are native VGA pixels. The sprite half of
the palette stays constant as the two skyline palettes crossfade.
"""
import math
import random
import struct
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from ramps import enamel

W, H, SEA = 512, 200, 125
SUN = 339
INK = [
    # Night sky to the eastern horizon
    '100f30 252052 393071 523e87 765396 995d98 c36d91 e57a86',
    'fc8e7a ffa06e ffb76c ffc979 ffdd90 ffeba9 fff3ba ffffdd',
    # Clouds and the light on their edges
    '452966 683476 8d4382 b45186 da6183 ef7074 fa8577 ff9985',
    'ffab88 ffc185 ffd28d ffdf9e ffeab3 fffff5 ffffff ffffff',
    # Headlands in the haze
    '362958 573660 703f6a 884971 a75574 c46878 df827b ffaf81',
    # Water
    '111634 14244b 1c3561 264675 385c86 557391 79849e 9d93a7',
    '534974 795479 a66378 d67472 f98768 ffa463 ffce6f fff0a6',
    # Stone and slate
    '0b1026 141936 23224a 38335a 504567 705971 977079 c58a7f',
    'e49e7a f5ba85 ffd78d fff1b6 352036 56253d 8a333e be483d',
    # Vermilion tiles, copper and brass
    'eb5f37 ff8c45 ffb652 ffe07c 0a2134 123750 155164 246672',
    '36807e 58a18e 91c398 cceaaf 171d34 1e3741 285245 397048',
    # Pine, cliff flowers and sailcloth
    '659647 aabb4c f5d958 fff792 6c2e55 b44462 eb6670 ffa175',
    '49304e 664163 825478 9b6587 ae798c d38d8c eca88b ffc58c',
    '1c3561 264675 385c86 557391 79849e 557391 385c86 264675',
    # Shimmer on the sun path and lamp glass
    'ffba61 ffd474 fffbaf ffd777 ffab62 ef8c61 d87d67 ff9f5e',
    'ff773a ff9b34 ffd552 fff594 ffffdd 82dacf d2fff0'
]


def palettes():
    day = np.frombuffer(bytes.fromhex(' '.join(INK)), np.uint8).reshape(-1, 3)
    assert len(day) == 127
    dusk = np.zeros((256, 3), np.uint8)
    dawn = dusk.copy()
    dawn[:127] = day >> 2
    # Keep the whites luminous and let the pink rim appear before the gold.
    dusk[:127] = np.minimum(63, day.astype(float) * [.105, .096, .20] + [0, 0, 3])
    dusk[11:16] = [[40, 20, 32], [48, 23, 31], [55, 33, 37],
                   [63, 47, 42], [63, 58, 51]]
    dusk[120:127] = dawn[120:127]
    return enamel(dusk).tobytes() + enamel(dawn).tobytes()


def harbour():
    r = random.Random(147)
    a = np.zeros((H, W), np.uint8)
    for y in range(SEA):
        for x in range(W):
            dist = math.hypot(x - SUN, y - 93)
            light = 3.8 * math.exp(-max(0, dist-26) / 23)
            z = .5 + y * .108 + light
            if (x + y) % 2 == 0 and z % 1 > .76:
                z += .25
            a[y, x] = min(13, int(z))
    im = Image.fromarray(a)
    d = ImageDraw.Draw(im)
    line, box, poly, dot = d.line, d.rectangle, d.polygon, d.point
    for _ in range(138):
        x, y = r.randrange(W), r.randrange(50)
        dot((x,y), r.choice([5,6,9,23]))
    for x,y in [(30,17),(232,28),(456,16),(143,46),(317,18),(375,47)]:
        line((x-1,y,x+1,y), 9)
        line((x,y-2,x,y+2), 8)
        dot((x,y), 15)
    for radius, ink in [(30,12),(29,13),(27,14),(26,15)]:
        d.ellipse((SUN-radius,93-radius,SUN+radius,93+radius), ink)
    for y in (95,102,105,106,111):
        line((SUN-23,y,SUN+23,y),14)

    # Narrow apricot undersides and stacked violet anvil clouds.
    for x,y,w in [(35,24,49),(102,49,72),(193,37,48),(250,54,49),
                  (303,78,35),(400,61,44),(483,32,63),(431,90,69),
                  (278,98,52),(78,78,110),(151,96,79)]:
        color = 16 + y//13
        for j in range(14):
            u = x + r.randint(-w,w)
            v = y - r.randrange(6)
            span = r.randrange(8,w//2+2)
            h = r.randint(1,6)
            poly([(u-span,v),(u-7,v-2),(u,v-h),(u+8,v-1),(u+span,v)],color+j%3)
        for j in range(7):
            u = x+r.randrange(-w,w)
            line((u,y+j,u+r.randrange(6,w),y+j),color+3+j//2)
        line((x-w,y+1,x+w,y+1),color+3)
        line((x-w//2,y+2,x+w,y+2),color+5)
    for k in range(3):
        q = 0
        for x in range(W):
            q = .82*q + r.uniform(-1.7,1.7)
            y = int(97+k*8+9*math.sin(x*.038+4*k)+4*math.sin(x*.11+k)+q)
            y += max(0, 20-abs(x-SUN)//3)
            if y < SEA:
                line((x,y,x,SEA),37-2*k)
                if x%4 and y < 112:
                    line((x,y,x,y+r.randrange(1,4)),38-2*k)

    def spire(x, ground, h, w, shade):
        y = ground-h
        box((x-w,y,x+w,ground),shade)
        line((x+w,y,x+w,ground),shade+3)
        box((x-w-1,y+1,x+w+1,y+3),shade-1)
        poly([(x-w-1,y),(x,y-w*2-3),(x+w+1,y)],shade-1)
        line((x,y-w*2-7,x,y-1),shade)
        for j in range(y+6,ground-1,5):
            line((x,j,x,j+1),66)

    # Domes, campaniles, cranes and copper roofs of the first crossing.
    for x in range(20,310,5):
        h = int(34*math.exp(-((x-209)/58)**2))
        top = 120-r.randrange(3,10)-r.randint(0,h)
        box((x,top,x+5,SEA),34)
        line((x+4,top,x+4,SEA),36)
        if r.random()<.14:
            spire(x,SEA,SEA-top+4,2,34)
    for x,h,w in [(96,48,5),(132,38,3),(178,49,4),(193,56,4),(226,54,5),
                  (239,43,3),(268,31,3),(286,26,2),(396,28,2)]:
        spire(x,SEA,h,w,59)
    for x,y,w in [(118,84,12),(209,77,13),(253,97,8)]:
        box((x-w,y,x+w,SEA),59)
        d.ellipse((x-w,y-w,x+w,y+w),78)
        d.arc((x-w,y-w,x+w,y+w),273,355,82)
        line((x,y-w-9,x,y),64)
        dot((x,y-w-10),67)
        for u in (-w//2,0,w//2):
            line((x+u,y-1,x+u//2,y-w+2),77)
        for u in range(-w,w+1):
            h = int(math.sqrt(max(0,w*w-u*u)))
            if h:
                c = [77,78,79,80,81,79,78,77][min(7,4+(u*4)//w)]
                line((x+u,y-h,x+u,y),c)
                dot((x+u,y-h),82 if u>=0 else 79)
        for u in (-w*2//3,-w//3,0,w//3,w*2//3):
            line((x+u,y,x+u//2,y-w+2),77)
            dot((x+u,y-1),65)
        box((x-2,y-w-4,x+2,y-w-1),58)
        line((x+1,y-w-4,x+1,y-w-1),66)
        box((x-w-2,y,x+w+2,y+3),58)
        line((x-w,y,x+w,y),64)
        for u in range(x-w+2,x+w,4):
            line((u,y+5,u,y+12),57)
            line((u+1,y+6,u+1,y+10),65)

    def houses(left, right, base):
        x = left
        while x < right:
            w = r.randint(5,12)
            y = base-r.randint(6,19)
            c = r.choice((60,61,62,63))
            box((x,y,x+w,base),c)
            box((x+w-2,y,x+w,base),c+2)
            poly([(x-2,y),(x+2,y-4),(x+w-2,y-4),(x+w+1,y)],r.choice((69,70,78)))
            line((x+2,y-4,x+w-2,y-4),73)
            line((x,y,x+w-1,y),58)
            dot((x+1,y-2),72)
            if w > 7:
                line((x+2,y-6,x+2,y-4),59)
                line((x+w-1,y+1,x+w-1,base),65)
            for u in range(x+1,x+w-2,3):
                for v in range(y+2,base-1,4):
                    line((u,v,u,v+1),r.choice((57,58,66)))
            x += w+1
    houses(73,275,116)
    houses(149,298,124)
    houses(383,482,124)
    # Sea wall, pierced by stone arches with warm keystones.
    for left,right in ((0,287),(394,512)):
        line((left,116,right,116),64)
        box((left,117,right,119),58)
        for x in range(left,right-12,13):
            box((x,118,x+12,124),59)
            d.pieslice((x+2,119,x+11,131),180,360,56)
            d.arc((x+2,119,x+11,131),177,341,63)
            line((x,119,x,124),61)
    for x,y in [(311,122),(362,125),(91,123),(378,120)]:
        line((x,y-13,x,y),57)
        poly([(x-1,y-12),(x-7,y-3),(x-1,y-3)],67)
        poly([(x+1,y-8),(x+5,y-3),(x+1,y-3)],64)
        poly([(x-9,y-2),(x+7,y-2),(x+4,y),(x-6,y)],57)

        # Slivers of light between the gaff, the two sails and the hull.
        line((x-2,y-9,x-5,y-4),65)
        line((x+1,y-6,x+1,y-4),66)
        line((x-7,y-2,x+5,y-2),70)
        dot((x,y-13),74)
        line((x+1,y-12,x+3,y-12),71)

    # Break the shoreline and sunlight into uneven bands on the water.
    for y in range(SEA,H):
        j = y-SEA
        c = max(40,47-j//10)
        line((0,y,W-1,y),c)
        for x in range(0,W,3):
            u = min(W-1,max(0,x+r.randint(-2-j//8,2+j//8)))
            ink = im.getpixel((u,124-j//2))
            if ink >= 56 and j < 31 and r.randrange(40)>j:
                line((x,y,x+r.randint(1,7),y),r.choice((42,43,48,49)))
        for _ in range(30):
            x = r.randrange(W)
            line((x,y,x+r.randrange(2,18),y),max(40,c+r.choice([-2,-1,1])))
        for _ in range(6):
            x = r.randrange(W)
            line((x,y,x+r.randint(2,7),y),104+r.randrange(8))
        for _ in range(9):
            x = SUN+r.randint(-31-j//3, 31+j//3)
            if j<60 and r.randrange(75)>j:
                line((x,y,x+r.randrange(2,11),y),r.randint(49,54))
        if j<52:
            for _ in range(5):
                x = SUN+r.randint(-18,18)
                line((x,y,x+r.randrange(2,10),y),112+r.randrange(8))

    # The stone headland and the red-banded harbour light.
    def pine(x,y,h):
        line((x,y,x+2,y-h),56)
        for n in range(3,h-2,3):
            v = y-h+n
            for sign in (-1,1):
                w = int((2+n*.26)*r.uniform(.6,1.15))
                a,b = x+sign*w,v+r.randint(0,4)
                poly([(x+1,v-5),(a,b),(x+1,v+2)],84)
                for k in range(w):
                    u = x+sign*k
                    q = int(v-4+(b-v+4)*k/w)
                    line((u,q,u+sign,q+r.randint(1,4)),r.choice((76,84,85,86)))
                    if (k+n)%3 and sign<0: dot((u,q),r.choice((86,87,88)))
    for x in (4,21,30,43,461,475,484,501,509):
        pine(x,134,r.randint(32,59))
    for x,side in [(0,1),(511,-1)]:
        poly([(x,111),(x+43*side,108),(x+79*side,122),(x+94*side,135),
              (x+117*side,142),(x+92*side,152),(x,161)],57)
        for _ in range(82):
            t = r.randrange(94)
            u = x+t*side
            y = 110+t//3+r.randrange(0,11)
            w = r.randrange(5,15)
            poly([(u,y),(u+w,y-2),(u+w+2,y+2),(u+w-7,y+11),(u-3,y+10)],r.choice((56,58,59,60)))
            line((u,y,u+w,y-2),r.choice((61,62,63)))
        for _ in range(28):
            u = x+side*r.randint(0,104)
            y = r.randint(148,162)
            line((u,y,u+r.randrange(3,22),y),r.choice((40,41,43)))

    # The beacon seen at close range. Stone courses follow the curvature
    # of the tower, picked out in peach on the side facing the sun.
    def lighthouse(x, y):
        def wall(u, v, w):
            return x+u, y+v - int(2.5 * (u/w)**2)
        for i in range(65):
            w = 8 + (i*i)//680
            stripe = 11 <= i < 22 or 36 <= i < 48
            ramp = [56,68,69,70,71,72,73,74] if stripe else [56,58,59,60,61,62,64,66]
            for u in range(-w, w+1):
                f = (u+w)*16//(2*w)
                z = [6,7,6,6,5,5,4,4,4,3,3,2,2,2,1,1,0][f]
                if i < 5: z -= 2
                if i%5==4 and f<12: z -= 1
                if (u+(i//5%2)*4)%8==0 and i%5<4 and 2<f<14: z -= 1
                dot(wall(u,i,w),ramp[max(0,z)])
            if i in (0,10,22,35,48,58,63):
                for u in range(-w-1,w+2):
                    dot(wall(u,i,w),[64,62,59,56][min(3,(u+w+1)*4//(2*w+2))])
        for j in (5,25,40,52):
            v = y+j
            box((x-5,v,x-1,v+6),58)
            line((x-4,v-1,x-2,v-1),61)
            line((x-5,v+1,x-5,v+5),64)
            line((x-2,v,x-2,v+6),56)
            line((x-3,v+1,x-3,v+4),120)
            dot((x-3,v+3),67)
            line((x-6,v+6,x,v+6),65)
            line((x-6,v+7,x,v+7),57)
        # Cast iron gallery with brackets, Fresnel lens and verdigris roof.
        for u in (-12,-8,-4,0,4,8,12):
            line((x+u,y-3,x+u//2,y+5),56,2)
            line((x+u-1,y-2,x+u//2-1,y+3),62)
        box((x-9,y-16,x+9,y-3),56)
        for u,c in enumerate((79,120,121,122,123,124,124,124,124,123,123,122,121,120,71,69,77)):
            line((x-8+u,y-15,x-8+u,y-5),c)
        for u in (-8,-5,3,7):
            line((x+u,y-15,x+u,y-5),68)
            dot((x+u,y-14),74)
        for v in (-14,-7):
            line((x-8,y+v,x+8,y+v),71)
            line((x-4,y+v,x+2,y+v),122)
        for u in range(-15,16,5):
            line((x+u,y-8,x+u,y-2),56)
            dot((x+u,y-8),66)
        for j,w,c in [(-8,15,57),(-6,15,58),(-3,16,56),(-2,16,80),
                      (-1,15,77),(0,14,56),(1,12,57)]:
            line((x-w,y+j,x+w,y+j),c)
            line((x-w,y+j,x-w//2,y+j),c+3)
        for u in range(-15,15,4):
            dot((x+u,y-2),65)
        poly([(x-13,y-16),(x-7,y-20),(x,y-27),(x+8,y-20),(x+13,y-16)],56)
        for u,c in zip((-10,-7,-3,1,4,8),(80,82,80,78,77,76)):
            poly([(x+u,y-18),(x,y-25),(x+u+3,y-18)],c)
            line((x+u,y-18,x,y-25),77)
        line((x-11,y-17,x+11,y-17),79)
        line((x-11,y-17,x-2,y-17),83)
        line((x,y-37,x,y-25),56)
        dot((x,y-37),74)
        poly([(x+1,y-35),(x+6,y-36),(x+11,y-34),(x+17,y-35),
              (x+13,y-32),(x+16,y-30),(x+10,y-29),(x+5,y-31),(x+1,y-30)],70)
        line([(x+1,y-35),(x+6,y-36),(x+10,y-34),(x+15,y-35)],73)
        line((x+4,y-34,x+4,y-31),75)
        box((x-19,y+60,x+17,y+64),57)
        line((x-19,y+60,x+16,y+60),64)
    lighthouse(443,64)
    # The keeper's cottage, roof slates and a flight of stairs to the sea.
    box((454,112,478,130),58)
    box((454,113,463,128),62)
    poly([(450,115),(457,105),(473,105),(481,115)],57)
    for k in range(8):
        line((458-k//2,106+k,472+k,106+k),[71,69,70,68][k%4])
    poly([(452,114),(458,107),(463,114)],63)
    line((451,114,458,105),66)
    line((458,105,474,105),73)
    for u in (457,465,470):
        box((u,117,u+3,122),56)
        line((u+1,118,u+1,120),122)
        dot((u+2,118),120)
    for i in range(12):
        u,v = 432-i*3,128+2*i
        line((u,v,u+7,v),62)
        line((u,v+1,u+7,v+1),58)
        line((u,v,u+2,v),65)
    for x,y,h in [(476,134,60),(496,138,39),(417,135,28),(402,140,21),(56,138,44),(67,138,24)]:
        pine(x,y,h)

    # Framing branches. Build needles in overlapping tufts instead of
    # repeating a flat silhouette along the border.
    for x,sign in ((0,1),(511,-1)):
        for y,span in ((9,68),(26,45),(46,24),(62,14)):
            line((x,y,x+sign*span,y-21),56,4)
            for u in range(0,span,2):
                t,v = x+sign*u,y-u//3+r.randrange(-6,6)
                for k in range(6):
                    a = t+sign*r.randrange(-2,6)
                    h = r.randint(3,10)
                    line((t,v,a,v+h),r.choice((56,76,84,85)))
                    if k%2:
                        line((a,v+h,a+sign*2,v+h-1),r.choice((85,86,87)))
                    if r.random()<.14: dot((a,v+h),88)

    # Bronze mooring posts, hemp and quarter-sawn dock planks.
    box((0,181,511,199),56)
    for j in range(3):
        v = 182+j*6
        for x in range(-25+j*15,512,45):
            poly([(x,v),(x+43,v),(x+40,v+4),(x-3,v+4)],58)
            line((x,v,x+42,v),60 if j==0 else 59)
            for k in range(6):
                a, b = x+r.randint(0,30),v+r.randint(1,4)
                line((a,b,a+r.randint(3,10),b),r.choice((57,57,59)))
            dot((x+1,v+2),61)
            dot((x+38,v+2),56)
    for x,w in [(12,66),(78,120),(198,58),(430,72)]:
        for i in range(w):
            y = int(171+9*math.sin(math.pi*i/w))
            line((x+i,y,x+i,y+2),56)
            dot((x+i,y),62 if i%4 else 59)
            dot((x+i,y+1),58 if i%4 else 61)
    for x in (12,78,198,256,430,502):
        box((x-6,165,x+6,195),56)
        for i,c in enumerate((59,61,60,59,58,58,57,57,57,58,56)):
            line((x+i-5,167,x+i-5,192),c)
        for j in (165,170,174,189):
            box((x-7,j,x+7,j+3),56)
            line((x-6,j+1,x+6,j+1),61)
            line((x-4,j+1,x+1,j+1),65)
            dot((x-3,j+1),67)
        d.ellipse((x-6,163,x+6,166),61,56)
        line((x-3,164,x+2,164),64)
        for k in range(3):
            line((x-5,173+2*k,x+5,171+2*k),60)
            dot((x-3,173+2*k),64)
    # Emerald leaves and distinct five-petal flowers in the foreground.
    for x0,y0,spread in [(10,186,37),(50,202,36),(204,198,25),(481,193,36),(510,180,17)]:
        for j in range(95):
            x = x0+r.randint(-spread,spread)
            y = y0+r.randint(-10,16)+abs(x-x0)//3
            a = r.choice((-1,1))*r.randint(3,10)
            v = y-r.randint(4,16)
            poly([(x,y),(x+a//2-2,v+3),(x+a,v),(x+a//2+2,v+4)],r.choice((84,85,86,76)))
            line((x,y,x+a,v),r.choice((86,87,88)))
            if j%5==0:
                c = r.choice((92,92,88))
                for u,b in [(0,-2),(-2,-1),(2,-1),(1,1),(-1,1)]:
                    dot((x+a+u,v+b+1),c+1)
                    dot((x+a+u,v+b),c+2)
                    dot((x+a+u-1,v+b),c+3)
                dot((x+a,v),67)
    return im.tobytes()


def title():
    """Inlaid gold lettering flanked by enamel kingfisher wings."""
    art = Image.new('L', (216, 36))
    d = ImageDraw.Draw(art)
    for sign, start in ((1,0),(-1,215)):
        def wings(pts, c):
            d.polygon([(start+sign*x,y) for x,y in pts],c)
        for k in range(3,-1,-1):
            x,y = 1+7*k, 3+6*k
            wings([(x-1,y-1),(47,y),(46,y+8),(x+8,y+7)],56)
            wings([(x+2,y),(45,y+1),(45,y+5),(x+8,y+5)],78)
            wings([(x+3,y),(43,y+1),(x+7,y+2)],83)
            wings([(x+7,y+3),(43,y+2),(36,y+4)],80)
            wings([(x+9,y+5),(43,y+5),(x+12,y+6)],73)
            # Cut an enamel feather into each blade and light its brass edge.
            wings([(x+6,y+1),(x+13,y+1),(x+10,y+2)],126)
            wings([(x+10,y+3),(x+14,y+3),(x+14,y+4)],81)
            wings([(x+14,y+4),(x+18,y+3),(40,y+3)],77)
            wings([(x+10,y+5),(x+18,y+5),(x+12,y+6)],75)
        for radius, ink in ((9,56),(7,72),(6,75),(5,69),(4,78),(3,81)):
            wings([(38-radius,17),(38,17-radius),(38+radius,17),(38,17+radius)],ink)
        # Two cut aquamarines in hammered gold settings.
        u = start+sign*38
        d.line([(u-6,17),(u,11),(u+3,14)],67)
        d.line([(u,23),(u+6,17)],71)
        d.polygon([(u-3,17),(u,14),(u,17)],125)
        d.polygon([(u,17),(u+3,17),(u,20)],79)
        d.line([(u-1,15),(u-2,16)],15)
        d.point((u+1,18),83)
    p = np.array(art)
    Y,X = np.indices(p.shape)
    # Draw at final size. A two-pixel chamfer on the outside corners lets
    # the light travel around the bowl of the D and the inside of the N.
    glyphs = {
        'T': [(2,0),(17,0),(17,5),(12,5),(12,21),(6,21),(6,5),(0,5),(0,2)],
        'H': [(0,1),(1,0),(5,0),(5,8),(11,8),(11,0),(16,0),(16,20),
              (15,21),(11,21),(11,13),(5,13),(5,21),(0,21)],
        'E': [(2,0),(16,0),(16,4),(5,4),(5,8),(14,8),(14,12),(5,12),
              (5,17),(16,17),(16,19),(14,21),(0,21),(0,2)],
        'N': [(0,0),(5,0),(12,11),(12,0),(17,0),(17,21),(12,21),
              (5,10),(5,21),(0,21)],
        'D': [(0,0),(12,0),(17,5),(17,16),(12,21),(0,21)]
    }
    for key, x in zip('THEEND', (49,69,88,111,130,150)):
        letter = Image.new('L', art.size)
        pen = ImageDraw.Draw(letter)
        def face(pts,c):
            pen.polygon([(x+u+3-v//4,5+v) for u,v in pts],c)
        face(glyphs[key],1)
        if key=='D':
            face([(6,5),(10,5),(11,7),(11,14),(9,16),(6,16)],0)
        m = np.asarray(letter).astype(bool)
        for j in range(-2,6):
            for i in range(-2,3):
                p[np.roll(m,(j,i),axis=(0,1))] = 56
        for j,ink in ((4,68),(3,70),(2,72),(1,69)):
            p[np.roll(m,j,axis=0)] = ink
        up,down = np.roll(m,1,axis=0),np.roll(m,-1,axis=0)
        left,right = np.roll(m,1,axis=1),np.roll(m,-1,axis=1)
        face = (15,75,67,67,66,75,75,74,74,75,71,72,72,73,74,74,75,75,66,67,75,71)
        shine = ((X+Y//2-3) % 31) < 3
        for y,ink in enumerate(face,5):
            p[y,m[y]] = ink
            p[y,m[y] & shine[y]] = {67:15,66:67,75:67,74:75,73:74}.get(ink,ink)
        p[m & right & ~np.roll(right,-1,axis=1) & up & down] = 74
        p[m & ~right] = 71
        p[m & ~down] = 70
        p[m & ~left] = 67
        p[m & ~up] = 15
    return p


def gull(pose):
    # The near wing folds across the breast on the downstroke.
    images = (
        ('..kk...........k','...wwk......kkw.','....wwk...kwwk..','.....wwb.bwwk...',
         '....kwcwkwck....','..ywwwwwwwbbkk..','....bbbbb..kk...'),
        ('................','................','..kkwwwwk..kkk..','....bbccwkwcwkkk',
         '....kwwwwccbb...','..ywwwwwwwbbkk..','....bbbbb..kk...'),
        ('................','................','................','................',
         '....kwwwk.......','..ywwwwwwwwbkk..','....bbwwwckkk...','.....kwcb.bck...',
         '....kwbk...kk...','...kk...........'))
    p = np.zeros((10,16),np.uint8)
    for y,row in enumerate(images[pose//2]):
        for x,c in enumerate(row):
            p[y,x] = {'.':0,'k':57,'w':15,'b':60,'c':64,'y':74}[c]
    return p


def write(out, first_sprite):
    sheet = bytearray()
    for i, image in enumerate((title(),gull(0),gull(2),gull(4))):
        h,w = image.shape
        sheet.extend(struct.pack('<HBBbbH',first_sprite+i,w,h,w//2,h//2,0))
        sheet.extend(image.tobytes())
    (Path(out)/'data/ending.bin').write_bytes(palettes()+harbour()+sheet+b'\xff\xff')


if __name__ == '__main__':
    import re
    root = Path(__file__).resolve().parents[1]
    header = (root/'src/art.h').read_text()
    write(root, int(re.search(r'#define ART_SPRITE_COUNT (\d+)',header)[1]))
