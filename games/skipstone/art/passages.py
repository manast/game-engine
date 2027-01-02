"""Continuous 1024-pixel routes. Each is eight 128-pixel chunks in travel order.

Keep the upper banks in the same palette as the actors. Everything is baked,
including the glints, rim light and the fragments of town inside the eclipse.
"""
from math import sin, cos, pi, tau
from pathlib import Path
from random import Random
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

import scenery as lake
from causeway import causeway
from newart import lower, upper
from ramps import enamel

W, H = 1024, 124


def inks(stage):
    if stage <= 6:
        lower.sheet(stage == 6)
        image = lower.img
    else:
        image = upper.frame(stage)
    dac = np.array(image.getpalette()).reshape(256, 3) // 4
    times = {
        5: [(1, 1, 1), (.78, .87, 1.12), (1, 1, 1), (1.45, .87, 1.03)],
        6: [(1, 1, 1), (1, .83, 1.12), (.91, .73, .86), (1.05, .96, .76)],
        7: [(.95, .95, 1.07), (.88, 1.12, .94), (1.16, .86, 1.07), (1, 1, 1)],
        8: [(1.06, 1.1, 1), (.97, .81, 1), (.85, .74, 1.08), (1, 1, 1)],
    }
    for gain in times[stage]:
        pal = dac.copy().astype(float)
        pal[1:105] *= gain
        # The lake shader expects the sky in reverse order, then near stone.
        pal[73:97] = pal[np.linspace(40, 1, 24).round().astype(int)] * lake.WET
        pal[97:105] = pal[57:73:2] * (.78, .85, .91)
        yield enamel(pal.clip(0, 63).round().astype('u1'))


def canvas(field, seed):
    y, x = np.indices((H, W))
    value = field(x, y) + ((x + y) % 2) * .46
    im = Image.frombytes('P', (W, H), value.clip(1, 40).astype('u1').tobytes())
    p = ImageDraw.Draw(im)
    # Share the rose window and sunflower brushes with the cabinet studies.
    lower.poly, lower.box, lower.oval = p.polygon, p.rectangle, p.ellipse
    lower.line, lower.dot = p.line, p.point
    lower.R = Random(seed).randrange
    return im, p, lower.R


def intake():
    def light(x, y):
        u = x + .42*y
        beams = np.cos(tau*u/128)
        return (6 + y*.16 + 6*np.cos(tau*u/512)**4
                + (5*(beams > .71)+3*(beams < -.95))*(124-y)/124)
    im, p, r = canvas(light, 523)
    # Broken cloister. Some of the bays have lost both their roof and glazing.
    for i, h in enumerate((16, 9, 20, 33, 14, 2, 34, 45, 28, 8, 24, 10, 4, 31, 29, 7)):
        x = i * 64 + 6
        if i not in (2, 7, 8, 14):
            lower.lancet(x+32, h+31)
            for dx, k in [(0, 42), (2, 49), (3, 45), (6, 42), (8, 47)]:
                p.line([(x+dx, 121), (x+dx, h+36), (x+10+dx, h+17),
                        (x+32, h+dx), (x+54-dx, h+17),
                        (x+64-dx, h+36), (x+64-dx, 121)], k, 2)
        else:
            for j in range(7):
                # Reed organ, with the lips of the pipes facing the water.
                u, y = x+11+7*j, h+18+round(10*cos(j*.74+i))
                p.rectangle((u, y, u+5, 120), 44, 42)
                p.line((u+2, y, u+2, 119), 49)
                for v in (y, y+5, y+17, 91):
                    p.line((u, v, u+5, v), 50)
                    p.line((u, v+1, u+4, v+1), 42)
                p.polygon([(u+1, y+12), (u+4, y+9), (u+4, y+14), (u+1, y+14)], 41)
        for t, k in enumerate([42, 46, 48, 46, 45, 43, 42, 45, 44, 43, 42]):
            p.line((x-5+t, h+23, x-5+t, 123), k)
        for v in [h+22, h+27, 96, 101, 113]:
            p.rectangle((x-6, v, x+6, v+3), 43)
            p.line((x-6, v, x+6, v), 50)
    for x in range(W):
        if not x % 16:
            height = r(7, 23)
        h = int(4+height*(1-(x%16)/16)+10*cos(tau*x/256))
        if h > 0:
            p.line((x, 0, x, h), 57+(x%16)//3)
    # Short mineral seams, broken stalactites and runnels of verdigris.
    for x in range(2, W-16, 5):
        h = 2+r(4, 17)+int(8*cos(tau*x/256))
        w = r(2, 8)
        if h < 4:
            continue
        p.polygon([(x,0),(x+w,h),(x+w+2,h-4),(x+w+5,0)], 59, 58)
        p.line([(x+w+1,h-2),(x+w+3,h//2),(x+w+4,h//3)], r(61,66))
        if not r(6):
            p.line((x+w,h,x+w,h+r(3,14)),44)
            p.point((x+w,h+16),53)
    for x in (94, 123, 357, 609, 659, 672, 800, 939):
        h = r(14, 36)
        for v in range(0, h, 5):
            p.ellipse((x-2, v-1, x+2, v+5), 60, 64)
            p.line((x, v, x, v+3), 58)
        p.polygon([(x-5,h), (x,h-5), (x+5,h), (x,h+13)], 63, 58)
        p.line([(x-4,h), (x,h+10), (x+3,h)], 70)
    for x in range(0, W, 8):
        y = 116 - r(4, 13)
        p.polygon([(x-18,124), (x-7,y+6), (x+8,y), (x+22,124)], 61)
        p.line([(x-18,124), (x-7,y+6), (x+8,y)], 65)
    for x, h in [(25,42),(99,23),(190,39),(260,17),(336,66),(370,27),
                 (506,34),(677,52),(708,31),(869,21),(969,51)]:
        for i in range(7):
            u, v = x+r(-15,15), 123-r(7,h)
            a = u+r(-9,10)
            p.polygon([(u-7,124),(a-5,v+11),(a,v),(a+5,v+7),(u+6,124)],60,57)
            p.polygon([(u,122),(a-4,v+11),(a,v),(a+1,v+10)],66)
            p.line([(a-4,v+11),(a,v),(a+4,v+7)],71)
            p.line([(a,v),(a+1,v+10),(u+3,117)],69)
    for _ in range(140):
        p.point((r(W),r(12,120)),r(48,55))
    return im


def comb(p, r, x, y, full):
    def hexagon(radius, ink, edge):
        h = radius * 6 // 8
        w = radius // 2
        p.polygon([(x-radius,y),(x-w,y-h),(x+w,y-h),(x+radius,y),
                   (x+w,y+h),(x-w,y+h)],ink,edge)
    hexagon(8, 45, 49)
    hexagon(6, r(41, 46), 42)
    p.line([(x-7,y),(x-4,y+5),(x+3,y+5)], 53)
    if full:
        p.polygon([(x-5,y),(x+5,y),(x+3,y+3),(x-3,y+3)], 49)
        p.line((x-3,y,x+2,y), 54)


def orchard(second):
    def light(x, y):
        if second:
            return 7+y*.14+12*np.cos(tau*(x+y*.3)/512)**10
        sun = np.hypot(x-146, y-43)
        return 7+y*.18+np.maximum(0, 22-sun*.33)+3*np.sin(tau*x/512)**4
    im, p, r = canvas(light, 606+second)
    if not second:
        p.ellipse((128,25,164,61),39)
        for _ in range(84):
            x, y = r(W), r(13,86)
            k = int(11+y*.17)
            p.line((x,y,x+r(15,77),y),k)
            p.line((x+8,y-1,x+r(14,32),y-1),k+2)
        for x in range(0,W,16):
            y = r(63,103)
            p.line((x,y,x,124),43,3)
            p.ellipse((x-15,y-11,x+15,y+9),46)
            p.ellipse((x-9,y-7,x+9,y+6),44)
        for x,y,size in [(52,30,47),(101,66,21),(216,58,35),(315,26,34),
                         (430,50,53),(507,77,22),(630,30,35),(711,42,18),
                         (772,23,41),(914,44,55),(982,59,25)]:
            lower.flower(x, y, size)
            # Two interlocking spirals of seeds and a warm crescent of pollen.
            rad = round(size*.43)
            for i in range(rad*rad):
                a, b = 2.4*i, i**.5
                dx, dy = round(cos(a)*b), round(sin(a)*b)
                k = 44+round(3*b/rad-2*(dx+dy)/rad)
                p.point((x+dx,y+dy), k if i%3 else k-2)
            p.arc((x-rad,y-rad,x+rad,y+rad), 170,268,52)
            for i in range(16):
                a = pi*i/8
                u,v = cos(a),sin(a)
                for j in range(rad+1,rad+size//4):
                    if v < -.32 or u < -.38:
                        p.point((x+round(u*j),y+round(v*j)),54-(j-rad)//4)
    else:
        # A vault deep inside the hive, with pearl-coloured nursery cells.
        for i in range(2, 79):
            for j in range(4, 10):
                if sin(i*.29+j*.55) > -.28:
                    comb(p, r, 13*i, 12*j+(i&1)*6, not r(4))
        for x, y in ((67,74), (313,55), (424,86), (597,38), (862,66), (967,84)):
            for u, v in ((0,0), (26,-14), (-26,-14), (0,-28)):
                a, b = x+u, y+v
                for m, k in ((17,42),(16,51),(14,44),(12,41)):
                    h = m*13//16
                    p.polygon([(a-m,b),(a-m//2,b-h),(a+m//2,b-h),(a+m,b),
                               (a+m//2,b+h),(a-m//2,b+h)], k)
                p.ellipse((a-7,b-9,a+7,b+9), 47, 45)
                p.arc((a-6,b-8,a+6,b+7), 145,275, 52, 2)
                p.line((a-5,b-4,a-3,b-6), 55)
                p.arc((a-9,b-11,a+9,b+10), 30,125, 48, 2)
    for i in range(1, 79):
        x = i*13
        if not second and not (19 < i < 32 or 39 < i < 49 or 58 < i < 71):
            continue
        n = r(2,5) + int(2+2*sin(i*.27)) * second
        for j in range(n):
            y = 12*j+6*(i%2)-12
            comb(p, r, x, y, not r(3))
        if not r(3):
            h = y+r(14, 35)
            p.line((x,y+6,x,h),50,2)
            p.ellipse((x-2,h-1,x+2,h+4),50,48)
            p.line((x-1,h,x-1,h+1),55)
    for x in range(W):
        p.line((x,124,x,r(108,118)),59)
    for x in range(0,W,4):
        y = r(90,119)
        u = x+r(-15,16)
        p.polygon([(x,124),(u-7,y+6),(u,y),(u+7,y+11),(x+5,124)],r(60,64))
        p.line([(x,124),(u,y),(u+5,y+7)],r(64,68))
    for x in range(8, W-8, 13):
        y = r(94,117)
        for j in range(3):
            p.line((x+j*2,y+2-j,x+3+j*2,y-j), r(50,56))
    return im


def harbour(second):
    def light(x, y):
        v = 4+y*.21+2*np.sin(tau*x/512)
        if not second:
            return v+13*np.exp(-((y-91)/19)**2)
        for cx, cy in ((167,59), (751,65)):
            d = np.hypot(x-cx, y-cy)
            a = np.arctan2(y-cy, x-cx)
            rays = 2*np.cos(9*a)+np.sin(21*a)+.5*np.sin(56*a)
            v += 21*np.exp(-np.maximum(0,d-24)/(9+rays))
        return v
    im, p, r = canvas(light, 880+second)
    _, disc, rings, poly, line, box = upper.arc_painter(im)
    for _ in range(110):
        x, y = r(W), r(23,118)
        w, k = r(12,65), im.getpixel((x,y))
        line(max(1,k-3),x,y,x+w,y)
        line(min(40,k+2),x+6,y+1,x+w//2,y+1)
    if second:
        # The second sun carries a fragment of the first shore into the dark.
        for x, y, radius in [(167,59,25),(751,65,33)]:
            rings(x,y,radius,34,38,40,40,6,3)
            disc(x-1,y-1,radius-4,2)
            for a, length in ((.9,5),(2.93,4),(-1.51,2)):
                u, v = x+round((radius-1)*cos(a)), y+round((radius-1)*sin(a))
                line(38,u-2*length,v,u+2*length,v)
                line(38,u,v-length,u,v+length)
                disc(u,v,1,40)
    else:
        for x in (185, 720):
            rings(x,74,28,32,34,37,38)
            disc(x+5,69,23,21)
            for i in range(7):
                line(30,x-17+i,78+i*3,x+29,78+i*3)
    # Long lilac cloud banks seen through the harbour rigging.
    for x, y in ((24,84), (251,75), (409,52), (625,92), (835,61), (949,80)):
        width = r(52,127)
        for t in range(width):
            h = round((1-cos(tau*t/width))*(4+2*sin(t*.13)+sin(t*.28)))
            if h:
                k = im.getpixel((x+t,y)) if x+t < W else 21
                line(max(3,k-5),x+t,y-h,x+t,y)
                p.point((x+t,y-h),max(3,k-2))
        line(24,x+14,y+1,x+width-6,y+1)
        line(27,x+38,y+3,x+width+4,y+3)
    # The town below. Small orange windows stay below the luminance of shots.
    for x in range(-4,W,8):
        y = r(102,121)
        box(44,x,y,x+10,123)
        poly(45,x-1,y,x+4,y-6,x+11,y)
        for u in (x+2,x+6):
            line(51,u,y+3,u,y+5)
    for x in range(W):
        y = int(117 + 3*sin(tau*x/128)+2*cos(tau*x/256))
        line(61,x,y,x,123)
    # Two masts and furled sails against the horizon.
    for x,y in [(38,89),(392,79),(547,93),(706,95),(912,88)]:
        poly(60,x-29,113,x+29,113,x+20,120,x-19,120)
        line(67,x-27,114,x+27,114)
        for u,v in [(x-9,y+6),(x+7,y)]:
            line(60,u,v,u,113)
            line(63,u,v+5,u-10,113)
            line(63,u,v+5,u+11,113)
            for dy in (7,15):
                poly(47,u-6,v+dy,u+8,v+dy,u+5,v+dy+4,u-5,v+dy+4)
                line(50,u-6,v+dy,u+8,v+dy)
            poly(60,u,v-1,u+8,v+1,u,v+3)

    def tower(x, y, w, inverted):
        def at(h):
            return y+h if inverted else y-h
        a, b = (0, y) if inverted else (y, 123)
        box(59,x-w,a,x+w,b)
        box(62,x-w,a,x-2,b)
        box(65,x-w,a,x-w+1,b)
        poly(58,x-w-3,y,x+w+3,y,x,at(3*w))
        poly(63,x,y,x+w+2,y,x,at(3*w))
        line(67,x,at(2*w),x,at(4*w))
        line(65,x-w-2,y,x,at(3*w))
        for h in range(3,3*w-3,4):
            u = w-h//3
            line(61,x-u,at(h),x+u,at(h))
            line(66,x-u,at(h),x,at(h))
        disc(x,at(3*w+1),1,69)
        for h in range(0, b-a-3, 13):
            line(58,x-w-2,at(-h-1),x+w+2,at(-h-1))
            line(67,x-w-2,at(-h),x+w+2,at(-h))
            for u in [x-3,x+1]:
                line(25,u,at(-h-8),u,at(-h-5))

    def dome(x, y, w):
        box(59,x-w,0,x+w,y)
        p.pieslice((x-w-2,y-w,x+w+2,y+w),0,180,60)
        for dx in range(2, w, 4):
            p.arc((x-dx,y-w,x+dx,y+w),0,180,63)
        for u in range(x-w+2,x+w,5):
            box(57,u,y-10,u+2,y-3)
            line(28,u+2,y-9,u+2,y-5)
        line(67,x-w-3,y,x+w+3,y)
        line(60,x,y+w,x,y+w+9)
        disc(x,y+w+5,1,69)

    def beacon(x):
        # The family lighthouse from the ending, the last point still upright.
        poly(58,x-16,123,x-7,54,x+7,54,x+16,123)
        poly(66,x-14,121,x-6,55,x-1,55,x-3,121)
        poly(62,x-3,121,x,54,x+3,54,x+6,121)
        for y in (67,89,111):
            w = (y-55)//9+7
            poly(44,x-w,y,x+w,y-8,x+w,y+1,x-w,y+9)
            line(50,x-w,y,x+w,y-8)
            box(58,x,y+7,x+2,y+12)
        for y in (42, 54, 57):
            box(57,x-11,y,x+11,y+2)
            line(69,x-11,y,x+11,y)
        box(34,x-6,45,x+6,53)
        box(39,x-3,46,x,51)
        for u in (-8,-4,3,7):
            line(59,x+u,45,x+u,54)
        poly(59,x-10,41,x,32,x+11,41)
        line(65,x-10,41,x,32)
        line(59,x,26,x,32)
        disc(x,26,1,69)

    for x in range(0,W,8):
        h = r(7,23)+(0 if second else 9)
        if 110 < x < 207 or 676 < x < 803:
            h //= 2
        box(45,x,0,x+9,h)
        poly(42,x-1,h,x+4,h+7,x+10,h)
        for u in (x+2,x+6):
            line(50,u,h-3,u,h-5)
    if second:
        for x in (310, 918):
            beacon(x)
        for x in (23,65,107,242,380,415,462,508,562,637,820,855,990):
            tower(x,r(16,33),r(4,9),True)
        for x in (93,263,407,488,618,835,962):
            tower(x,r(90,111),r(4,8),False)
        for x in (48,225,468,594,875,978):
            dome(x,18,r(11,19))
    else:
        for x in (20,48,124,236,278,385,421,475,512,619,790,827,904,992):
            tower(x,r(26,50),r(5,11),True)
        for x in (84,326,564,665,876,958):
            dome(x,r(21,36),r(14,26))
        for x in (205,528,741):
            tower(x,94,5,False)
        # Hanging quay cranes. A chain enters the overturned sea above.
        for x in (32,397,806):
            for i in range(3):
                line(59,x,30+i,x+61,72+i)
            line(62,x+10,22,x+60,71)
            for y in range(0,70,5):
                p.ellipse((x+57,y,x+60,y+5), 59, 64)
            for y in (76, 80):
                box(58,x+54,y,x+65,y+3)
                line(66,x+54,y,x+65,y)
    # Suspend a few lit walkways from the roofs, leaving a gap for each sun.
    for left,right,h in ((14,100,29), (373,509,32), (560,626,27), (821,975,34)):
        for x in range(left,right):
            y = h+round(12*sin(pi*(x-left)/(right-left)))
            line(61,x,y,x,y+3)
            p.point((x,y+3),66)
            if x%5 == 0:
                line(63,x,y-4,x,y)
            if x%19 == 0:
                line(62,x,7,x,y)
                box(58,x-2,y+4,x+2,y+10)
                line(30,x-1,y+5,x-1,y+8)
                line(25,x,y+5,x,y+9)
            p.point((x,y-4),64)
    for x in range(0,W,16):
        box(57,x,0,x+16,3)
        p.arc((x,1,x+16,17),180,360,68)
    return im


def write(out, stages=range(5,9)):
    for stage in stages:
        if stage == 5:
            import dive
            first = intake()
            bell = dive.paint().crop((0,26,512,150))
            second = Image.new('P',(W,H))
            second.paste(bell)
            second.paste(bell.transpose(Image.Transpose.FLIP_LEFT_RIGHT),(512,0))
        elif stage == 6:
            first, second = orchard(False), orchard(True)
        elif stage == 7:
            import express
            first, second = express.paint(False), express.paint(True)
        else:
            first, second = harbour(False), harbour(True)
        folder = Path(out)/'data'/f'stage{stage}'
        folder.mkdir(parents=True, exist_ok=True)
        def chunks(im):
            assert im.mode == 'P' and im.size == (W,H)
            return np.array(im).reshape(H,8,128).transpose(1,0,2).tobytes()
        for f in folder.glob('sky*.bin'):
            f.unlink()
        bank = chunks(first)
        (folder/'sky0.bin').write_bytes(bank[:64000])
        (folder/'sky1.bin').write_bytes(bank[64000:])
        if stage == 5:
            import gallery
            (folder/'gallery.bin').write_bytes(chunks(gallery.paint()))
        if second is not None:
            (folder/'reach.bin').write_bytes(chunks(second))
        pal = list(inks(stage))
        lake.A.rng = np.random.default_rng(stage*113)
        val,tex,mirror = lake.water_tables(pal.__getitem__)
        # Warm highlights and window glass reflect in the nearest eight
        # inks. Each shore has its own range of caustics.
        val[105:127] = np.linspace(181,4,22).astype('u1')
        val[149:159] = np.linspace(152,0,10).astype('u1')
        val[97:105] = np.linspace(82,5,8).astype('u1')
        val[57:73] = np.linspace(192,251,16).astype('u1')
        floor = causeway(stage)
        def planar(row):
            n = len(row)//4+85
            return b''.join(np.tile(row,4)[i::4][:n].tobytes() for i in range(4))
        # scene_t still holds twelve first-panorama slots. The driver
        # walks the first eight in order. The last four alias the first four.
        rows = np.arange(12*H,dtype='<u2') % (8*H)
        data = (val.tobytes()+tex.tobytes() +
                struct.pack('<32H',*[len(row) for row in floor], *([0]*8)) +
                bytes(mirror) + bytes(7*5) + bytes([len(floor),len(pal)]) +
                b''.join(p.tobytes() for p in pal) +
                b''.join(planar(row) for row in floor) + rows.tobytes())
        (folder/'scene.bin').write_bytes(data)


if __name__ == '__main__':
    write(sys.argv[1])
