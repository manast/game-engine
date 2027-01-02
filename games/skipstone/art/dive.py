"""Stained glass and arches above the water in the Bell chamber."""
from math import cos, sin, tau
from random import Random

from PIL import Image, ImageDraw


WIDTH = 512
SHORE = 150


def paint():
    rng = Random(134)
    pick = rng.randrange
    img = Image.new("P", (WIDTH, SHORE))
    pen = ImageDraw.Draw(img)
    box, oval, poly, line, dot = pen.rectangle, pen.ellipse, pen.polygon, pen.line, pen.point

    def diamond(x, y, w, h, ink, edge=None):
        poly([(x, y-h), (x+w, y), (x, y+h), (x-w, y)], ink, edge)

    # The two collapsed vaults let daylight down to the distant shore.
    for y in range(SHORE):
        for x in range(WIDTH):
            u = (x+y*.52) % WIDTH
            d = min(abs(u-67), abs(u-423), abs(u-579), abs(u+89))
            tint = 1.0 - min(1., d/91)
            v = 4 + y*.126 + tint*10
            if (12 < d < 23 or 29 < d < 32 or d < 5):
                v += 5.2*tint
            dot((x, y), int(v + .4*((x+y) & 1)))

    def steeple(x, y, r, k):
        box((x-r, y+22, x+r, SHORE), k)
        line((x, y-5, x, y+10), k)
        poly([(x-r-2, y+23), (x-2, y+9), (x, y), (x+2, y+9), (x+r+2, y+23)], k)
        line((x, y+4, x-r-2, y+23), k+4)
        line((x-r, y+23, x-r, SHORE), k+2)
        for t in (y+25, y+42):
            line((x-r-1, t, x+r+1, t), k-1)
            line((x-r-1, t-1, x+r+1, t-1), k+3)
        for u in range(x-r+2, x+r, 3):
            line((u, y+28, u, y+34), k+4)
            dot((u, y+28), k+7)

    for x, y, r in [(9, 54, 7), (22, 74, 5), (53, 78, 4), (70, 65, 6),
                    (91, 87, 5), (361, 57, 7), (392, 73, 4), (404, 45, 7),
                    (414, 64, 4), (447, 83, 7), (473, 93, 4), (494, 63, 6)]:
        steeple(x, y, r, 46)
    for x in range(-10, WIDTH+30, 20):
        line([(x-11, 146), (x-10, 124), (x-6, 117), (x, 113),
              (x+6, 117), (x+10, 124), (x+11, 146)], 45, 3)
        line((x-10, 112, x+10, 112), 45, 3)
        line((x-10, 110, x+10, 110), 49)

    def voussoir(x, y, r, bottom):
        # Pointed vault. Individual bands of recessed masonry, then the
        # short perpendicular seams of the arch stones.
        def rib(inset, side):
            s = (r-inset)*side
            return [(x, y+inset),
                    (x+round(.49*s), y+inset+round(.32*abs(s))),
                    (x+round(.8*s), y+inset+round(.67*abs(s))),
                    (x+s, y+inset+round(1.23*abs(s))),
                    (x+s, bottom)]
        poly(rib(0, -1) + rib(0, 1)[::-1], 42)
        for side in (-1, 1):
            for i, ink in enumerate((58, 61, 48, 45, 43, 46, 44, 43, 49, 45, 41)):
                line(rib(i, side), ink)
            outer, inner = rib(1, side), rib(8, side)
            for i in range(3):
                n = r//16
                for j in range(1, n+1):
                    edge = []
                    for outline in (outer, inner):
                        a, b = outline[i:i+2]
                        edge.append(tuple(round((p*j + q*(n-j))/n) for p, q in zip(a, b)))
                    line(edge, 42)
        diamond(x, y+6, 5, 6, 44, 41)
        line([(x-4, y+6), (x, y+1), (x+4, y+6)], 48)
        diamond(x, y+6, 1, 2, 52)

    def rose(x, y, r, petals):
        # Copper insets between the sea-glass panes. Point each petal and
        # split it on the radius so the glass catches different lights.
        for i, k in enumerate((41, 47, 45, 42, 48, 44, 41)):
            u = r-i
            oval((x-u, y-u, x+u, y+u), k)
        for j in range(petals):
            a = tau*j/petals
            def polar(radius, side=0):
                return (x+round(cos(a)*radius-sin(a)*side),
                        y+round(sin(a)*radius+cos(a)*side))
            p = r-7
            w = 5 if r > 20 else 2
            top, bottom = polar(p), polar(p*.28)
            left, right = polar(p*.69, -w), polar(p*.69, w)
            poly([bottom, right, top], 47 if j & 1 else 50)
            poly([bottom, left, top], 50 if j & 1 else 52)
            line([left, top, right], 52 if j & 1 else 25)
            dot(polar(r-3), 115 if j % 3 == 0 else 51)
            if r > 20:
                line((polar(p*.49), polar(p*.8)), 48)
                dot(polar(p*.8), 27)
                dot(polar(p*.88, -5), 113)
        for scale, ink in ((.33, 41), (.28, 50), (.24, 45)):
            u = round(scale*(r-5))
            oval((x-u, y-u, x+u, y+u), ink)
        u = 5 if r > 20 else 2
        diamond(x, y, u, u+2, 50)
        diamond(x, y, u-1, u, 24)
        line((x, y-u+1, x, y), 30)

    def lancet(x, y, r):
        line([(x-r-2, 143), (x-r-2, y+9), (x, y-2),
              (x+r+2, y+9), (x+r+2, 143)], 46)
        for i in range(5):
            cy = y+r+i*2*r
            if cy > 144:
                break
            if pick(16) > 2:
                diamond(x, cy, r, r+1, 48+i, 43)
                line([(x-r+1, cy), (x, cy-r), (x+2, cy-r+2)], 50+i)
                diamond(x, cy, 1, 2, 47+i)
            else:
                poly([(x-r+1, cy), (x+1, cy-r+3), (x, cy+4)], 48)
                dot((x+1, cy+4), 51)

    def capital(x, y, w):
        for i, (extra, ink) in enumerate(((2, 46), (2, 61), (1, 44), (0, 42),
                                          (0, 46), (1, 41), (0, 59))):
            line((x-w-extra, y+i, x+w+extra, y+i), ink)
        for j in range(-w, w, 4):
            line((x+j, y, x+j, y+3), 49)
            dot((x+j+1, y+1), 46)
        line((x-w-1, y, x-2, y), 51)

    def pillar(x, cap, base):
        for i, k in enumerate((58, 64, 66, 62, 59, 44, 45, 42, 42, 41, 59,
                               61, 62, 58, 45, 43, 58)):
            line((x-8+i, cap, x-8+i, base), k)
        for y in range(cap+21, base-12, 19):
            line((x-7, y, x+7, y), 58)
            dot((x-6, y+1), 49)
            line((x-2, y+1, x+3, y+1), 44)
        capital(x, cap, 10)
        capital(x, base-6, 9)
        for j in (-7, -5, -4, 2, 3, 5, 7):
            v = cap+pick(8, 24)
            line((x+j, cap+6, x+j, v), 45)
            dot((x+j, v), 50)
        diamond(x, cap+10, 4, 8, 61, 58)
        diamond(x, cap+10, 3, 6, 44, 46)
        diamond(x, cap+10, 1, 3, 50)

    # The main window is flanked by two truncated aisles. A smaller side
    # chapel peeks out beyond the ruined water organ to the west.
    for x, y in ((146, 22), (314, 32), (465, 13)):
        voussoir(x, y, 29, SHORE)
        rose(x, y+32, 16, 8)
        for off in (-7, 7):
            lancet(x+off, y+50, 5)
    voussoir(230, -2, 55, SHORE)
    rose(230, 57, 38, 12)
    for off in (-32, -16, 0, 16, 32):
        lancet(230+off, 97-abs(off)//2, 6)
    for x, y in ((117, 55), (175, 58), (285, 58), (343, 64), (436, 47), (494, 47)):
        pillar(x, y, 139)

    # Broken organ mouths carry the water down from the roof. Each spout
    # has a torn, darker streak through the bright middle of the fall.
    def spill(x, y, w):
        for off in range(-w, w+1):
            k = (47, 50, 52, 48, 49, 51, 52, 50)[off & 7]
            line((x+off, y, x+off, 148), k)
            for _ in range(4):
                v = pick(y+5, 142)
                line((x+off, v, x+off, v+pick(2, 13)), k+pick(-3, 3))
            if off % 5 == 0:
                for v in range(y+5+pick(6), 147, 6):
                    line((x+off, v, x+off, v+2), 97+((v//3) & 7))
        for off in range(-w-3, w+4):
            u = x+off
            line((u, 150-pick(1, 8), u, 150), pick(50, 55))
            dot((u, pick(139, 148)), 27)
        for _ in range(16):
            u, v = x+pick(-w-6, w+7), pick(y+8, 147)
            dot((u, v), pick(49, 55))

    for x, y, w in ((42, 25, 6), (65, 44, 4), (378, 31, 8)):
        for i in range(-w-1, w+2):
            col = (60, 63, 65, 67, 65, 63, 61, 59)[i & 7]
            line((x+i, 0, x+i, y), col)
        spill(x, y, w)
        capital(x, y-2, w+2)
        for v in (y-7, y-4, y):
            line((x-w, v, x+w, v), 111)
            line((x-w, v, x-2, v), 115)

    def crystal(x, y, height, pitch, light):
        w = max(2, height//6)
        a, b = x+pitch, y-height
        left, right, front = (a-w, b+w*2), (a+w, b+w), (a, b+w+1)
        poly([(x-w, y), left, (a, b), right, (x+w, y)], 59, 57)
        poly([(x-w+1, y), left, (a, b), front, (x, y)], 64)
        poly([left, (a, b), front], 68)
        poly([(a, b), right, front], 66)
        line([left, (a, b), right], light)
        line([front, (x+1, y-4)], 67)
        line([(a, b+1), front], 70)
        dot((a, b), light+1)
        dot((a, b+1), light)

    def shelf(x, y, r):
        pts = [(x-r, y+8), (x-r//2, y), (x+r//4, y-3), (x+r, y+9)]
        poly(pts+[(x+r, y+13), (x-r, y+13)], 59, 57)
        poly([pts[1], pts[2], (x+r//2, y+2), (x-3, y+3), (x-r+4, y+8)], 63)
        line(pts[:3], 66)
        line([pts[2], (x+r//2, y+2), (x+r//2+2, y+8)], 61)
        for _ in range(4):
            dot((x+pick(-r//2, r//4), y+pick(1, 5)), pick(61, 68))

    for x, n in ((0, 12), (91, 23), (156, 9), (267, 9), (329, 18), (423, 25), (491, 11), (512, 12)):
        for j in (-1, 1, 0):
            crystal(x+j*6, 144, n + (0 if j else 9), j*6+1, 70)
    for x in range(-8, WIDTH+32, 16):
        if not (24 < x < 78 or 357 < x < 399):
            shelf(x, 144-pick(1, 9), pick(12, 23))

    def lamp(x, y):
        for v in range(0, y-2, 4):
            line((x, v, x, v+2), 59)
            line((x+1, v+1, x+1, v+3), 64)
        diamond(x, y+2, 4, 7, 108, 58)
        diamond(x, y+2, 2, 5, 114, 110)
        line((x, y, x, y+4), 119)
        dot((x, y+2), 122)
        for v in (y-2, y+6):
            line((x-3, v, x+3, v), 110)
            dot((x-2, v), 116)

    for x, y in ((17, 73), (80, 47), (104, 85), (302, 47), (351, 78), (407, 65), (482, 68)):
        lamp(x, y)

    # Near roof in silhouette, chipped slate, glacial teeth and drips.
    for x in range(0, WIDTH, 8):
        v = round(7 + cos(x*tau/128)*6 + cos(x*tau/64)*4)
        h = v + pick(0, 12)
        poly([(x, 0), (x+8, 0), (x+8, v), (x+2, h), (x, v)], 58)
        line([(x+3, h-2), (x+7, v-1), (x+7, 0)], 60)
    for x, h in ((10, 48), (25, 33), (59, 22), (90, 43), (107, 62),
                 (120, 35), (185, 21), (278, 19), (320, 24), (336, 46),
                 (364, 39), (397, 20), (424, 44), (453, 24), (504, 31)):
        poly([(x-12, 0), (x-5, h//2), (x, h), (x+6, h//2), (x+12, 0)], 57)
        poly([(x+2, h-9), (x+5, 3), (x+11, 0)], 61)
        line([(x, h), (x+5, h//2), (x+10, 1)], 64)
        line((x-3, 5, x-1, h-12), 60)
        dot((x, h+4), 68)
    for _ in range(78):
        dot((pick(WIDTH), pick(24, 142)), pick(46, 54))

    # A trail of bubbles along the open shafts. No bright cores to
    # compete with the player's ammunition.
    for x in (74, 399):
        for j in range(14):
            y = 138-5*j
            u = x+round(6*sin(j*.64))+pick(-3, 4)
            r = pick(1, 3)
            oval((u-r, y-r, u+r, y+r), outline=48)
            dot((u-r+1, y-r), 55)

    return img
