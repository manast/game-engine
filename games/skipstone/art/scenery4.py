"""The Moon Gate. Draw at scanout size with palette indices, including the mist.
All three versions of each island leave the shores of their chunk untouched.
"""
import math
import random

import numpy as np
from PIL import Image, ImageDraw
import scenery as S

H, W, RM = S.H, S.W, S.RM
SKY, FAR, ROCK, FLOOR = [RM[k][0] for k in ('sky', 'far', 'near', 'ground')]
GOLD, RED = RM['gold'][0], RM['crimson'][0]

# Indigo evening, jade moonrise, plum blossom, blood moon.
LIGHT = [
    ('0b0c2e 1b2355 394889 687cbc b494cc eeb8a4 fff6d8',
     '202051 3a3975 6e6eac b39cc1', '080d25 151937 243459 44658a 79a5bc'),
    ('050e24 082749 116277 36a598 89d4ac d6e9a1 fffde0',
     '092948 13516a 488c95 8bcab2', '040a20 0a2133 134459 318089 9bd9ab'),
    ('110b2e 351451 783774 c35e8b f09894 ffd792 fffadc',
     '2b194d 652962 a85284 ec9296', '09091e 201333 412353 844876 db8591'),
    ('100620 290c31 631742 b13746 f47343 ffa449 fff5a9',
     '291034 511a45 913052 d75848', '08071b 1c102d 401837 82304b c36453')
]


def palette(t):
    sky, far, stone = [['#' + c for c in r.split()] for r in LIGHT[t]]
    return S.colors((sky, far, stone, stone[:4], stone))


def sky():
    """The big moon and the ridges wrap at 512, independently of the islands."""
    rng = random.Random(61)
    y, x = np.mgrid[:H, :W]
    d = np.hypot(x - 173, y - 45)
    z = 1 + .249*y + 12*np.exp(-np.maximum(d-32, 0)/13)
    # A two by two screen, only in the feathered edges of the light.
    a = z + np.array([[0, .6], [.85, .3]])[y % 2, x % 2]
    p = Image.fromarray(np.minimum(31, a).astype('uint8'))
    b = ImageDraw.Draw(p)
    for i in range(168):
        u, v = rng.randrange(W), rng.randrange(72)
        if i % 17 == 0:
            b.line((u-1, v, u+1, v), 22)
            b.line((u, v-2, u, v+2), 20)
        b.point((u, v), rng.randrange(22, 39))
    b.ellipse((140, 12, 206, 78), 40)
    b.ellipse((141, 13, 205, 77), 37)
    for i in range(52):
        u, v = rng.randrange(-27, 28), rng.randrange(-27, 28)
        if u*u + v*v >= 650:
            continue
        r = rng.randrange(1, 6)
        b.ellipse((173+u-r, 45+v-r, 173+u+r, 45+v+r), rng.choice([34, 35, 36, 38]))
    # Long broken veils of cloud, with thin bright lower edges.
    for u, v, w in [(44, 27, 66), (212, 34, 48), (103, 56, 76),
                    (208, 68, 96), (436, 32, 62), (343, 51, 102)]:
        for i in range(10):
            a = u + rng.randrange(-w//2, w//2)
            h = rng.randrange(1, 6)
            c = 5 + v//4 + i//3
            b.polygon([(a-w//2, v), (a-6, v-h), (a+8, v-h),
                       (a+w//2, v), (a, v+1)], c)
            b.line((a-14, v+2, a+12, v+2), c+4)
    # The snow line breaks up into long gullies down the far volcano.
    b.polygon([(258,97),(310,74),(343,51),(361,31),(379,31),(400,53),
               (429,73),(486,98)], FAR+5)
    b.polygon([(370,34),(379,31),(400,53),(429,73),(486,98),(391,90)], FAR+2)
    for i in range(37):
        u = rng.randrange(359,382)
        slope = (u-370)*3 + rng.randrange(-8,9)
        b.line([(u,36),(u+slope//2,58),(u+slope,74),(u+slope*2,96)],
               FAR+rng.choice([3,5,6,7]), rng.choice([1,1,2]))
    b.polygon([(327,63),(345,49),(361,31),(379,31),(404,56),(383,43),
               (393,61),(376,42),(379,54),(371,41),(363,55),(367,38),
               (343,65),(353,46)], 28)
    b.line([(337,56),(361,31),(378,31)], 34)
    b.line([(357,43),(366,34),(372,34)], 32)
    b.line([(374,36),(379,36),(394,53)], 22)
    for layer, (base, height) in enumerate(((101, 43), (113, 34), (125, 24))):
        peaks = [rng.random() for _ in range(16)]
        vals = np.interp(np.arange(W), np.arange(17)*32, peaks+peaks[:1])
        edge = base-height*vals + 3*np.sin(np.arange(W)*.15)
        for u in range(W):
            top = int(edge[u]) + rng.randrange(-1, 2)
            c = FAR+8-layer*3
            # Shade the slope facing the moon, leaving runs of clean pixels.
            slope = edge[(u+3)%W]-edge[u-3]
            lit = int((1 if u < 173 else -1)*slope > 0)
            b.line((u, top, u, 123), c+lit)
            b.line((u, top, u, top+rng.randrange(1, 4)+lit*3), c+lit+1)
            if layer and rng.randrange(4) == 0:
                v = top-rng.randrange(2, 8)
                b.line((u,v,u,top), c)
                b.line((u-1,v+3,u+1,v+3), c)
            for k in range(4):
                v = base-14+k*3+rng.randrange(3)
                b.line((u, v, u, 123), c+2+k)
    for i in range(48):
        u, v = rng.randrange(10,500), rng.randrange(88,121)
        b.line((u, v, u+rng.randrange(4,24), v), FAR+12-(v-88)//5)
    return p


_B = []


def base():
    return sky()


def pine(b, rng, x, y, h, flip, blossom=False):
    """Windswept branch, hanging fans of needles, rim light in small clusters."""
    def pt(i, j):
        return x + flip*i*h//32, y - j*h//32
    b.line([pt(0, 0), pt(-4, 10), pt(1, 19), pt(2, 27)], ROCK, 3)
    for i, j, w in [(-12, 14, 11), (8, 18, 10), (-5, 23, 9), (3, 29, 8)]:
        b.line([pt(-2, j-10), pt(i, j-3), pt(i+3, j-2)], ROCK, 2)
        for k in range(12):
            cx, cy = pt(i+rng.randint(-w, w), j+rng.randint(-2, 1))
            r = rng.randrange(2, 6)
            shade = RED+2 if blossom else ROCK+1
            b.ellipse((cx-r, cy-2, cx+r, cy+2), shade)
            b.line((cx-r+1, cy-2, cx+1, cy-2), shade+2)
            for dx in (-2, 0, 2):
                b.point((cx+dx, cy-rng.randint(1, 3)), shade+rng.randrange(2, 7))


def pagoda(b, x, y, tiers):
    for k in range(tiers):
        w = 26-3*k
        q = w//2
        b.rectangle((x-q, y-10, x+q, y), ROCK+1)
        for i in range(-q+2, q-1, 4):
            b.rectangle((x+i, y-7, x+i+1, y-3), RED+5)
            b.line((x+i, y-6, x+i, y-4), GOLD+7)
        for side in (-1, 1):
            def roof(offset):
                return [(x+side*u, y+offset+v) for u, v in
                        [(0,-19), (w//2,-13), (w-4,-11), (w,-14),
                         (w-3,-8), (w//2,-8), (0,-9)]]
            b.polygon(roof(2), ROCK)
            b.polygon(roof(0), ROCK+3)
            b.line(roof(0)[:4], ROCK+11)
            b.line(roof(0)[3:], RED+5)
            for i in range(2, w-3, 4):
                b.line((x+side*i, y-15+5*i//w, x+side*(i+2), y-10), ROCK+6)
            b.point((x+side*w, y-15), GOLD+8)
        y -= 13
    b.line((x, y-17, x, y-4), ROCK)
    for v in range(7, 16, 3):
        b.line((x-2, y-v, x+2, y-v), GOLD+4)
    b.point((x, y-18), GOLD+8)


def gate(b, x, y):
    for s in (-1, 1):
        u = x+22*s
        b.rectangle((u-3, y-50, u+3, y), ROCK)
        b.rectangle((u-2, y-49, u+1, y-5), RED+3)
        b.line((u-2, y-48, u-2, y-6), RED+7)
        b.line((u-4, y-6, u+4, y-6), GOLD+5)
        b.line((x, y-24, u, y-34), GOLD+4)
        for i in (5, 11, 16):
            j = y-24-i//2
            b.line([(x+s*i, j), (x+s*i-1, j+3), (x+s*i+1, j+4),
                    (x+s*i, j+6)], 35)
        b.line((x+31*s, y-47, x+31*s, y-41), ROCK)
        b.ellipse((x+31*s-2, y-42, x+31*s+2, y-35), RED+6)
        b.line((x+31*s, y-41, x+31*s, y-37), GOLD+8)
    for v in (-49, -36):
        b.rectangle((x-31, y+v, x+31, y+v+3), RED+3)
        b.line((x-31, y+v, x+31, y+v), RED+7)
    roof = [(x-39, y-56), (x-29, y-52), (x+29, y-52), (x+39, y-56)]
    b.line(roof, ROCK, 5)
    b.line([(u, v-2) for u,v in roof], ROCK+11)
    b.rectangle((x-4, y-47, x+4, y-33), ROCK+1, GOLD+5)
    b.line([(x-2,y-37),(x-1,y-39),(x-1,y-44),(x+2,y-44),(x+2,y-37)], GOLD+7)
    for j in (40,42):
        b.line((x,y-j,x+1,y-j), GOLD+6)


def island(b, rng, x, y, w, falls):
    for i in range(-w, w):
        edge = abs(i)/w
        u = x+i
        top = y + int(edge**4*9) + rng.randrange(3)
        depth = int((1-edge**2)*(16+w*.55) + rng.randrange(5))
        v = top+depth
        c = ROCK+int(3 + 2*math.cos(i*.55) + rng.randrange(3))
        b.line((u, top, u, v), ROCK)
        b.line((u, top, u, v-3), c)
        b.line((u, top, u, top+depth//3), ROCK+2)
        b.line((u, top, u, top+2), ROCK+rng.randint(5, 10))
        if i % 7 == 0:
            b.line((u, v, u, v+rng.randint(4, 13)), ROCK+2)
    # Broken ledges, small hanging roots and pockets of moss.
    for i in range(w):
        u = x+rng.randrange(-w+4, w-4)
        v = y+int((abs(u-x)/w)**4*9)+rng.randrange(2,6)
        b.line((u-2,v,u+2,v), ROCK+rng.choice([1,3,7,9]))
        if i%4 == 0:
            b.line((u,v+1,u,v+rng.randrange(4,12)), ROCK+1)
            b.point((u+1,v+1), ROCK+7)
    if falls:
        for i in range(-7, 8):
            u = x+i
            c = rng.choice([17, 21, 22, 24, 27, 29])
            b.line((u, y, u, 123), c)
            for j in range(4):
                v = rng.randrange(y, 124)
                b.line((u, v, u, v+rng.randrange(6)), c+4)
            b.line((u, y, u, y+rng.randrange(4)), 36)
            b.line((u, 123, u, rng.randint(119, 123)), 32)


def chunk(k):
    u = k%4*128
    p = (_B[0] if _B else base()).crop((u, 0, u+128, H))
    b = ImageDraw.Draw(p)
    r = random.Random(500+k)
    # Keep the space in front of the moon open. Tall silhouettes alternate
    # with low islets so that the eye has somewhere to rest.
    x, y, w, subject = [
        (66, 94, 43, 'tower'), (79, 117, 41, 'pink'),
        (63, 117, 54, 'gate'), (57, 69, 37, 'falls'),
        (72, 67, 33, 'falls'), (92, 113, 30, 'small'),
        (56, 112, 52, 'pink'), (69, 100, 45, 'tower'),
        (57, 118, 49, 'gate'), (70, 120, 35, 'falls'),
        (66, 80, 46, 'small'), (66, 117, 46, 'pink')][k]
    island(b, r, x, y, w, subject in ('tower', 'falls', 'small'))
    if subject in ('tower', 'small'):
        pagoda(b, x, y+1, 4 if subject == 'tower' else 2)
        pine(b, r, x-24, y+3, 24, -1)
    elif subject == 'gate':
        gate(b, x, y+1)
    else:
        pine(b, r, x-10, y+2, 36, -1, subject == 'pink')
        pine(b, r, x+17, y+1, 21, 1)
    if k in (3, 4, 10):                # the left-behind bells
        for a, length in ((-22,26), (18,29), (24,20)):
            u, v = x+a, y+length
            b.line((u,y+5,u,v), ROCK)
            b.line((u-2,v,u+2,v), GOLD+5)
            b.rectangle((u-1,v+1,u+1,v+5), RED+5)
            b.line((u,v+1,u,v+4), GOLD+7)
            b.line((u,v+6,u-2,v+10), RED+4)
    for i in range(7):
        a, v = r.randrange(6,122), r.randrange(46,114)
        b.rectangle((a, v, a+1, v+2), RED+6)
        b.point((a, v+1), GOLD+8)
        b.point((a, v+3), ROCK+5)
    return np.array(p)


def ground():
    """Glazed tiles edged in gold. Each line is a whole number of tiles."""
    rows = []
    for y in range(24):
        period = 204 + 4*(y*y//9)
        x = np.arange(period)
        u = (x*8/period + (y//10)*.5) % 1
        z = np.where(u < .07, 0, np.where(u < .12, 10, 4 + 3*np.cos(u*6.28)))
        z = np.where((y % 10 == 0) | (y % 10 == 9), 1, z)
        z = np.where(y % 10 == 1, 11, z)
        row = FLOOR + z.astype('uint8')
        if y < 5:
            row[:] = FLOOR + (14, 4, 1, 1, 0)[y]
            if y in (1, 2, 3):
                row[abs(u-.5) < (.19 if y == 2 else .09)] = GOLD + (7-y)
        rows.append(row)
    return rows


def water_tables():
    val, tex, rows = S.water_tables(palette)
    for ramp in ('gold', 'crimson'):
        start, size = RM[ramp]
        val[start:start+size] = np.linspace(144, 16, size)
    return val, tex, rows
