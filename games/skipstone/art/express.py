"""Breakwater Express. Two loopable 1,024 pixel plates for the strip cache.

Ink numbers follow the night sky (1..40), snow (41..56) and iron (57..72)
ramps. The lake, the close track and the firing train are separate layers.
"""

from math import cos, exp, sin, tau
from random import Random

from PIL import Image, ImageDraw


WIDTH, HEIGHT = 1024, 124


def paint(second):
    img = Image.new("P", (WIDTH, HEIGHT), 1)
    pen = ImageDraw.Draw(img)
    rng = Random(7070+int(second))
    pick = rng.randrange

    # Every primitive may straddle the join, including the snow on a rail.
    def wrapped(points):
        left = min(x for x, _ in points)
        right = max(x for x, _ in points)
        yield points
        if left < 0:
            yield [(x+WIDTH, y) for x, y in points]
        if right >= WIDTH:
            yield [(x-WIDTH, y) for x, y in points]

    def dot(k, x, y):
        pen.point((x % WIDTH, y), k)

    def line(k, *points):
        for path in wrapped(points):
            pen.line(path, k)

    def poly(k, *points):
        for path in wrapped(points):
            pen.polygon(path, k)

    def box(k, x, y, x1, y1):
        for path in wrapped([(x, y), (x1, y1)]):
            pen.rectangle(path, k)

    def disc(k, x, y, r):
        for path in wrapped([(x-r, y-r), (x+r, y+r)]):
            pen.ellipse(path, k)

    # Narrow folds in a luminous curtain. The angles travel a whole number
    # of turns so the hem and every ray meet themselves on the next pass.
    for x in range(WIDTH):
        a = tau*x/WIDTH + second
        b = a + .034*sin(9*a) + .015*sin(17*a)
        bottom = round(31 + 13*cos(b*4) + 8*sin(a*7) + 3*cos(19*a))
        echo = round(24 + 14*sin(3*b-.6) - 5*sin(b*6+.4))
        h = 37 + 7*cos(a*7) + pick(9)
        value = 17 + 3.2*cos(b*14) + 1.8*cos(a*56) + pick(3)
        for y in range(HEIGHT):
            colour = 1+.17*y+7*exp(-((y-70)/16)**2)
            if 0 <= bottom-y < h:
                k = (1-(bottom-y)/h)**2
                colour += (value - 5*second) * k
                if bottom-y <= 1:
                    colour += 2
            if second and 0 <= echo-y < 29:
                colour += 10*(1-(echo-y)/29)**2
            dot(min(40, int(colour+.47*((x+y) & 1))), x, y)
    for _ in range(295):
        x, y = pick(WIDTH), pick(58)
        if img.getpixel((x, y)) < 22:
            dot(pick(18, 30), x, y)
    for x, y in ((27, 21), (119, 8), (282, 27), (361, 12), (497, 29),
                 (572, 11), (669, 29), (714, 20), (878, 12), (942, 26)):
        x += 53*second
        line(24, (x-2, y), (x+2, y))
        line(24, (x, y-2), (x, y+2))
        dot(38, x, y)

    if second:
        # The low moon only comes into view beyond the switch house.
        for r, k in ((20, 23), (19, 26), (18, 33), (17, 36)):
            disc(k, 199, 39, r)
        for x, y, r in ((192, 34, 3), (189, 36, 2), (209, 42, 4), (203, 47, 2)):
            disc(34, x, y, r)
        for x, y, w in ((142, 41, 52), (162, 46, 75), (192, 50, 67)):
            poly(22, (x, y), (x+w//2, y-2), (x+w, y), (x+w//3, y+1))
            line(26, (x+5, y), (x+w//2, y-2))

    # Ranges far beyond the fjord are cut from the same cool blue as its mist.
    for i in range(24):
        x, y = i*43+pick(-15, 15), pick(49 if second else 40, 79)
        s = pick(38, 67)
        poly(47, (x-s, y+52), (x-12, y+9), (x, y), (x+12, y+14),
             (x+s, y+50), (x+s, 124), (x-s, 124))
        poly(50, (x-s+5, y+48), (x-12, y+9), (x, y), (x-11, y+29),
             (x-15, y+24), (x-23, y+34), (x-20, y+25))
        line(52, (x-s+5, y+48), (x-12, y+9), (x, y))
        poly(49, (x, y), (x+10, y+12), (x+5, y+9), (x+3, y+14))

    def peak(x, y, w, h, lean):
        # A long snow cornice, a broken lip and an overhanging slate face.
        # Each shoulder has its own skyline. The dark gullies fork downward.
        def point(u, v):
            return x+round((u*w+v*lean)/64), y+round(v*h/64)

        ridge = [(-64, 64), (-51, 52), (-41, 49), (-30, 34), (-29, 29),
                 (-17, 21), (-14, 15), (-7, 11), (0, 0), (5, 6), (9, 17),
                 (16, 23), (20, 31), (32, 38), (36, 46), (41, 47), (64, 64)]

        def face(k, *path):
            poly(k, *(point(*p) for p in path))

        face(44, *ridge, (64, 100), (-64, 100))
        face(49, *ridge[:9], (-6, 18), (-10, 34), (-17, 36), (-21, 44),
             (-23, 40), (-39, 61), (-35, 51), (-52, 65))
        face(51, *ridge[2:9], (-7, 17), (-15, 25), (-14, 29), (-24, 35),
             (-26, 34), (-36, 46), (-32, 39))
        face(55, *ridge[3:9], (-3, 10), (-7, 14), (-9, 19), (-12, 18),
             (-16, 26), (-16, 22), (-25, 30), (-23, 25))
        face(41, *ridge[8:15], (41, 54), (25, 43), (18, 43), (9, 33),
             (5, 23), (8, 24), (2, 15))
        face(48, *ridge[8:13], (11, 24), (8, 19), (7, 21), (4, 11))
        face(51, *ridge[8:11], (5, 12), (4, 13))
        face(46, (-6, 18), (-10, 37), (-24, 51), (-16, 40))
        face(42, (-5, 23), (-2, 29), (-7, 43), (-8, 37), (-21, 60), (-8, 32))
        face(45, (17, 32), (28, 42), (23, 40), (19, 40))
        line(56, *(point(*p) for p in ridge[:9]))
        for _ in range(15):
            u = pick(-18, 14)
            v = pick(30, 49)
            side = -1 if u < 0 else 1
            line(pick(45, 50) if u < 0 else pick(42, 46),
                 point(u, v), point(u+side*2, v+4))

    if not second:
        for args in ((16, 66, 64, 52, 23), (106, 34, 86, 73, -18),
                     (179, 58, 60, 53, -7), (282, 46, 82, 71, 5),
                     (374, 68, 96, 48, -11), (485, 29, 76, 80, 14),
                     (532, 54, 74, 57, 8), (675, 35, 95, 78, -21),
                     (749, 49, 91, 63, 18), (852, 65, 92, 48, -15),
                     (947, 45, 81, 79, -8)):
            peak(*args)
    else:
        for args in ((54, 47, 93, 73, -12), (163, 71, 59, 49, 14),
                     (337, 60, 103, 63, 11), (429, 23, 83, 90, 8),
                     (550, 74, 98, 47, -13), (714, 59, 98, 58, -18),
                     (787, 37, 83, 73, -9), (940, 66, 107, 57, -18)):
            peak(*args)

    def ice(x, y, w, depth):
        ridge = [(x-w, y+depth), (x-w//2, y+7), (x-w//4, y+9),
                 (x+1, y), (x+w*2//3, y+3), (x+w, y+depth)]
        poly(44, *ridge, (x+w, 125), (x-w, 125))
        poly(49, *ridge[:4], (x-3, y+19), (x-9, y+22),
             (x-7, y+14), (x-w//2, y+26), (x-w//2, y+16))
        poly(51, ridge[3], ridge[4], (x+w//4, y+10), (x+2, y+8))
        line(55, *ridge[:-1])
        for u in range(-w//2, w//2, 3):
            v = y+pick(10, 20)
            line(pick(46, 50), (x+u, v), (x+u-2, v+pick(3, 19)))
        line(43, (x+1, y+1), (x-2, y+10), (x, y+13), (x-3, y+27))

    if second:
        for args in ((4, 80, 46, 36), (92, 62, 33, 40), (277, 73, 56, 38),
                     (338, 83, 43, 42), (534, 77, 42, 41), (619, 55, 55, 61),
                     (644, 72, 39, 29), (812, 81, 55, 31), (932, 57, 37, 55)):
            ice(*args)
    else:
        # The little black pines gather in uneven stands behind the line.
        for x in range(0, WIDTH, 3):
            y = round(99 + 7*cos(x*tau/256) + 5*sin(x*tau/128)) + pick(-5, 5)
            poly(63, (x-6, 124), (x, y), (x+7, 124))
            for v in range(y+5, 120, 4):
                line(66, (x, v-3), (x-3, v+2))

    def signal(x, y, lit):
        box(58, x-1, y-19, x+1, y)
        line(64, (x-1, y-18), (x-1, y-1))
        box(57, x-2, y-22, x+2, y-14)
        line(69, (x-2, y-22), (x+2, y-22))
        box(35 if lit else 62, x-1, y-20, x, y-19)
        box(62 if lit else 66, x-1, y-17, x, y-16)
        dy = -5 if lit else 2
        for v in (0, 1, 2):
            line((66, 60, 58)[v], (x+1, y-15+v), (x+10, y-15+v+dy))
        dot(71, x+9, y-14+dy)

    def post(x, y, bottom=124):
        box(58, x-4, y, x+4, bottom)
        box(62, x-3, y, x-1, bottom)
        line(65, (x-3, y), (x-3, bottom))
        line(60, (x+2, y), (x+2, bottom))
        for v in (y+3, y+12, bottom-5):
            box(58, x-5, v, x+5, v+2)
            line(65, (x-5, v), (x+5, v))
            dot(68, x-3, v+1)

    def span(x, y, slope=0):
        edge = x+64
        for side in (-1, 1):
            u, end = (x, edge) if side > 0 else (edge, x)
            v = y if side > 0 else y+slope
            for i, ink in enumerate((62, 58, 58)):
                line(ink, (u, v+5+i), (end, 121+i))
        if y+3 < HEIGHT:
            post(x, y+3)
        for v, k in enumerate((71, 65, 59, 61, 58, 57)):
            line(k, (x, y+v), (edge, y+slope+v))
        line(62, (x, y-4), (edge, y+slope-4))
        for i in range(0, 64, 8):
            v = y+round(slope*i/64)
            line(60, (x+i, v-4), (x+i, v-1))
            dot(66, x+i+3, v+2)
            if not pick(3):
                line(70, (x+i, v+1), (x+i, v+pick(2, 6)))

    def coach(x, y, tilt=0, cargo=False):
        # Hand-cut windows, iced gutters and uneven rivets. A sheared
        # underframe and loose rear axle mark the two buckled coaches.
        for i in range(48):
            u = x+i
            v = y+(i*tilt//48)
            lo = v-12 if cargo else v-16
            line(58, (u, lo+(i in (0, 47))), (u, v-4))
            line(63 if cargo else 61, (u, lo+2), (u, v-8))
            dot(69, u, lo)
            dot(65, u, v-7)
            if i % 6 == 2:
                dot(66, u, v-5)
                line(58, (u, lo+2), (u, v-8))
            elif i % 6 in (3, 4, 5) and i > 2 and not cargo:
                line(65 if tilt else 70, (u, lo+4), (u, lo+7))
                dot(67 if tilt else 25, u, lo+4)
        for i in (5, 12, 35, 42):
            v = y-3+i*tilt//48
            disc(57, x+i, v, 3)
            disc(62, x+i, v, 2)
            dot(67, x+i, v)
        if cargo:
            for i in range(4, 43, 6):
                line(60, (x+i, y-11+i*tilt//48), (x+i+5, y-8+(i+5)*tilt//48))

    def smoke(x, y, tail):
        for j in range(14, -1, -1):
            u = x+tail*(j*4+pick(-2, 3))
            v = y-round(12*(1-exp(-j/4)))+pick(-2, 3)
            r = 2+j//4
            disc(45, u, v, r)
            disc(48, u+1, v-1, r-1)
            line(50, (u-1, v-r+1), (u+1, v-r+1))
            dot(46, u, v+1)

    def locomotive(x, y):
        smoke(x+10, y-25, 1)
        poly(57, (x, y), (x+7, y-12), (x+55, y-12), (x+55, y-5), (x+7, y-5))
        box(59, x+4, y-17, x+40, y-8)
        line(66, (x+5, y-16), (x+39, y-16))
        line(64, (x+6, y-14), (x+39, y-14))
        line(65, (x+6, y-8), (x+39, y-8))
        box(58, x+7, y-26, x+13, y-17)
        box(58, x+5, y-26, x+15, y-24)
        line(68, (x+6, y-26), (x+15, y-26))
        for i in (19, 27):
            disc(60, x+i, y-17, 3)
            line(61, (x+i-1, y-17), (x+i-1, y-9))
        box(57, x+35, y-23, x+52, y-8)
        line(71, (x+33, y-24), (x+54, y-24))
        for i in (37, 44):
            box(69, x+i, y-21, x+i+4, y-15)
            line(23, (x+i, y-21), (x+i+3, y-21))
        for i in (14, 24, 34, 44):
            disc(57, x+i, y-5, 5)
            disc(64, x+i, y-5, 4)
            disc(59, x+i, y-5, 3)
            dot(66, x+i, y-5)
        line(67, (x+13, y-6), (x+43, y-6))
        box(30, x+3, y-16, x+5, y-14)

    def tank(x, y):
        for side in (-1, 1):
            line(59, (x+side*11, y), (x-side*11, y-25))
            for i in range(3):
                u = x+side*(10+i)
                line(60 if i else 65, (u, y), (u, y-24))
        box(58, x-15, y-45, x+15, y-23)
        for i in range(-13, 14, 3):
            k = 66-(i+13)//5
            line(k, (x+i, y-43), (x+i, y-24))
            line(k-1, (x+i+1, y-43), (x+i+1, y-24))
        for v in (y-42, y-28, y-25):
            line(58, (x-15, v), (x+15, v))
            line(64, (x-14, v-1), (x+10, v-1))
        poly(59, (x-18, y-45), (x, y-56), (x+18, y-45))
        line(70, (x-18, y-45), (x, y-56), (x+18, y-45))
        line(65, (x-12, y-46), (x, y-55), (x+4, y-51))
        line(58, (x, y-57), (x, y-61))
        for i in range(2):
            line(58, (x+10+i*4, y-44), (x+10+i*4, y))
        for v in range(y-43, y, 4):
            line(63, (x+10, v), (x+14, v))

    if not second:
        # Salt depot and its feed tower. The telegraph wire sags between
        # insulators and carries a string of snow down the lee side.
        tank(168, 96)
        tank(884, 96)
        box(59, 566, 78, 634, 96)
        poly(61, (560, 78), (575, 68), (629, 68), (640, 78))
        line(70, (560, 78), (575, 68), (629, 68), (640, 78))
        for x in range(571, 633, 8):
            box(65, x, 82, x+4, 87)
            line(70, (x, 82), (x+3, 82))
        box(59, 588, 55, 608, 95)
        poly(59, (585, 56), (598, 40), (611, 56))
        line(71, (585, 56), (598, 40), (611, 56))
        line(65, (590, 56), (598, 41), (599, 56))
        disc(64, 598, 67, 8)
        disc(58, 598, 67, 7)
        disc(70, 598, 67, 5)
        line(59, (598, 63), (598, 67), (601, 69))
        for x in range(0, WIDTH, 128):
            box(59, x-1, 66, x+1, 96)
            line(64, (x-1, 66), (x-1, 95))
            line(59, (x-5, 68), (x+5, 68))
            line(69, (x-5, 67), (x+5, 67))
            points = [(x+t, 67+round(t*(128-t)/480)) for t in range(0, 129, 8)]
            line(61, *points)
        for x in range(0, WIDTH, 64):
            span(x, 96)
        for x in (45, 208, 523, 692, 954):
            signal(x, 96, x != 523)
        locomotive(272, 96)
        coach(330, 96, cargo=True)
        coach(381, 96)
        coach(432, 96)
        coach(737, 96, cargo=True)
        coach(788, 96, cargo=True)
    else:
        # Three breaches. One span has taken part of the passenger train
        # into the water. Another still carries a working semaphore.
        for x in (960, 0, 64, 320, 384, 448, 704, 768):
            span(x, 92)
        for x, y, slope in ((128, 92, 29), (256, 113, -21), (512, 92, 36),
                            (640, 125, -33), (832, 92, 15), (896, 107, -15)):
            span(x, y, slope)
            for i in (7, 15, 44, 55):
                u = x+i
                v = y+round(i*slope/64)
                line(59, (u, v), (u+5, v-3), (u+8, v-7))
                line(58, (u, v), (u-3, v+12))
        for x in (16, 357, 489, 780):
            signal(x, 92, x == 489)
        tank(405, 92)
        coach(78, 92)
        coach(129, 92, 22)
        coach(181, 116, 22, True)
        coach(652, 119, -25)
        coach(704, 92, cargo=True)
        smoke(191, 107, -1)
        smoke(665, 95, 1)
        for x, y, w in ((237, 96, 35), (302, 111, 32), (559, 110, 30),
                        (597, 90, 40), (866, 112, 28), (922, 102, 27)):
            ice(x, y, w, 24)
            for i in range(6):
                u = x+pick(-w, w)
                line(55, (u, 122), (u+pick(2, 10), 122))
        for _ in range(175):
            x, y = pick(WIDTH), pick(20, 117)
            line(51, (x, y), (x+pick(1, 3), y-1))

    return img
