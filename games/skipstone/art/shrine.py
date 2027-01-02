"""Guardians of the Moon Gate. Coordinates are VGA pixels. Index zero is air."""
import numpy as np
from PIL import Image, ImageDraw
from ramps import FIRST

I, T, G, R, V, B = (FIRST[k] for k in ('ivory', 'teal', 'gold', 'crimson', 'violet', 'steel'))
INK = B


class Cel:
    """Ink the contour after all the overlaps, including isolated whiskers."""
    def __init__(self, w, h):
        self.p = Image.new('L', (w, h))
        b = ImageDraw.Draw(self.p)
        self.poly, self.line, self.dot = b.polygon, b.line, b.point
        self.oval, self.box = b.ellipse, b.rectangle

    def finish(self):
        p = np.array(self.p)
        a = np.pad(p > 0, 1)
        edge = a[:-2,1:-1] | a[2:,1:-1] | a[1:-1,:-2] | a[1:-1,2:]
        p[edge & (p == 0)] = INK
        return p

    def bead(self, x, y, r, color):
        self.oval((x-r, y-r, x+r, y+r), color+2, INK)
        self.oval((x-r+1, y-r+1, x+r-1, y), color+5)
        self.line((x-r+1, y, x-1, y-r+1), color+7)
        self.dot((x-1, y-1), I+11)


def moth(i):
    c = Cel(38, 30)
    for s in (-1, 1):
        def wing(points):
            h = (13, 9, 5)[i%3]
            return [(x, 15 + s*((y*h+6)//13)) for x,y in points]
        c.poly(wing([(11,1),(17,9),(28,13),(34,12),(30,6),(26,4),
                     (31,2),(27,1),(22,1)]), V+3)
        c.poly(wing([(12,1),(19,9),(30,12),(24,7),(27,6)]), V+7)
        c.line(wing([(13,2),(21,9),(31,12)]), I+9)
        c.line(wing([(17,1),(24,4),(27,4)]), V+10)
        c.bead(*wing([(22,6)])[0], 2, G)
    c.poly([(4,15),(10,12),(23,15),(10,18)], T+4)
    c.line((8,13,16,14), T+8)
    c.line((5,15,2,11), G+7)
    c.dot((7,15), I+11)
    return c.finish()


def lantern(i):
    c = Cel(28, 38)
    for x in (9,14,19):
        c.line([(x,25),(x+1,30),(x+i%3-2,35)], R+6, 2)
        c.dot((x+1,31), G+7)
    c.oval((3,7,23,27), R+3)
    c.oval((5,7,20,25), R+6)
    c.oval((7,7,16,24), R+8)
    for y in range(10,25,3):
        c.line((5,y,21,y), R+4)
    for y in (6,26):
        c.box((7,y,19,y+2), B+1)
        c.line((7,y,18,y), G+6)
    c.poly([(1,7),(9,4),(13,1),(18,4),(25,7)], B+3)
    c.line((3,7,22,7), G+7)
    c.oval((5,12,19,21), INK)
    r = 1+i%3
    c.oval((8,16-r,15,16+r), G+8)
    c.line((11,16-r,11,16+r), R+2)
    return c.finish()


def darter(i):
    c = Cel(42, 30)
    tip = (2, 10, 23)[i%3]
    c.poly([(8,16),(19,12),(37,10),(28,16),(38,19),(21,20),(11,19)], T+3)
    c.line([(13,18),(22,19),(31,18)], I+9)
    c.poly([(13,15),(22,tip+1),(38,tip),(28,tip+4),(31,tip+5),(18,17)], T+5)
    c.line([(14,15),(22,tip+1),(37,tip)], T+8)
    c.line((18,15,29,tip+3), T+2)
    c.poly([(1,17),(12,13),(11,17)], G+6)
    c.oval((7,11,16,18), B+2)
    c.line([(7,14),(12,11),(20,10)], T+7)
    c.line((9,15,12,14), R+8)
    c.dot((10,15), I+11)
    return c.finish()


def lotus(i):
    c = Cel(40, 30)
    c.oval((2,21,37,26), T+2, T+6)
    c.bead(19,13,7,G)
    for s in (-1,1):
        for j in range(3):
            u = 19 + s*(16-5*j+i%3)
            v = 12-j*5+i%3*3
            a = 19+s*(11-4*j)
            c.poly([(19,23),(a,v+4),(u,v),(u-s,17),(a,22)], R+4+j)
            c.line([(19,22),(a,v+4),(u,v)], R+10)
            c.line((a,20,u-s,v+3), R+8)
    c.line((13,23,25,23), G+6)
    return c.finish()


def koi(pose):
    """The brocade carp. The jaw yawns and the fork of the tail opens."""
    c = Cel(128, 84)
    t = pose*3
    for side in (-1, 1):
        def fin(points):
            return [(x,42+side*y) for x,y in points]
        c.poly(fin([(80,2),(98,10),(113,23+t),(125,27+t),(119,14),
                    (122,12),(113,5),(100,0)]), R+4)
        c.poly(fin([(90,3),(105,10),(121,24+t),(114,11),(107,6)]), R+7)
        c.line(fin([(85,3),(97,10),(114,23+t),(124,26+t)]), G+7, 2)
        for k in range(3):
            c.line(fin([(96,3),(107,6+k*2),(116+k,10+4*k+t)]), R+9)
    # Serrated dorsal crest, trailing edge and rays.
    for x,h in [(78,19),(68,27),(57,33),(45,38),(33,35)]:
        c.poly([(x-6,29),(x+8,42-h),(x+7,48-h),(x+23,31)], R+4)
        c.line([(x-6,29),(x+8,42-h),(x+9,45-h)], G+7, 2)
        c.line((x+1,25,x+9,49-h), R+8)
    c.poly([(44,17),(68,21),(88,31),(104,38),(104,46),(85,55),
            (64,65),(36,68),(21,54),(20,36)], T+2)
    # Shingled scales with lap shadows. Shorten each row towards the tail.
    for j in range(10, -1, -1):
        x = 36+6*j
        for k in range(-4, 5):
            y = 42 + 6*k + (j%2)*3
            if abs(y-42) > 20-max(0,j-3)*2.4:
                continue
            r = G if (j in (1, 2, 6, 7) or k == -3) else T
            shade = max(1, 4-abs(k+1))
            c.oval((x-5,y-4,x+5,y+4), r+shade, INK)
            c.line([(x-2,y-3),(x+2,y-3),(x+4,y-1)], r+shade+3)
            c.dot((x+3,y-2), I+10)
            c.line((x+1,y+2,x+3,y+1), r+shade+1)
            # A second facet, broken rather than a continuous outline.
            c.line((x+1,y-2,x+2,y-1), r+shade+1)
            c.line((x+4,y,x+2,y+2), r+max(0,shade-1))
            if -2 <= k <= 0:
                c.dot((x+3,y-1), r+7)
    # Scalloped ivory gill plate over a bronze helmet.
    c.poly([(9,42),(18,27),(36,17),(55,18),(46,33),(55,41),(46,56),
            (49,62),(38,68),(19,61),(10,54)], G+3, INK)
    c.poly([(10,42),(21,27),(42,20),(34,38),(46,45),(34,59),(16,55)], G+6)
    c.poly([(13,39),(23,26),(40,21),(32,30),(26,30)], I+10)
    c.line([(39,23),(32,41),(43,46),(34,58),(43,62)], R+4, 3)
    c.line([(49,20),(40,34),(50,42),(41,55),(45,61)], G+8, 2)
    for x,y in [(47,23),(44,34),(47,44),(40,59)]:
        c.bead(x,y,2,R)
    c.poly([(14,38),(26,33),(34,33),(29,42),(19,43)], INK)
    c.bead(24,38,5,T)
    c.oval((22,36,25,40), INK)
    c.line((22,36,24,36), I+11)
    c.dot((25,39), T+8)
    c.line([(24,43),(30,41),(34,36)], G+8)
    c.line([(24,44),(30,42),(34,39)], G+4)
    c.line([(12,35),(22,32),(29,28),(42,13),(36,27),(26,34)], R+6, 3)
    c.line([(13,34),(26,30),(42,13)], G+8)
    c.line([(22,28),(16,20),(17,9),(20,17),(27,23)], G+6, 2)
    # Mouth, fangs and two curling barbels.
    c.poly([(8,45),(31,46),(26,55+t),(7,51+t)], INK)
    c.line([(7,51+t),(23,55+t),(34,55),(30,61+t),(20,62+t),(7,55+t)], G+5, 3)
    c.line([(7,51+t),(22,55+t),(29,53)], I+9, 2)
    c.line([(5,46),(14,43),(28,46)], G+8, 3)
    for x in (10,16,22):
        c.poly([(x,45),(x+3,46),(x+1,50)], I+11)
    c.line([(8,45),(4,39),(5,30),(10,25),(9,30)], G+7)
    c.line([(12,56+t),(18,70),(33,75),(43,72),(44,69)], G+8)
    # Pectoral fin.
    c.poly([(51,49),(67,52),(84,68),(92,74),(73,72),(75,78),(57,70)], R+4)
    for j in range(4):
        c.line([(53,52),(63+j*2,65-j*2),(67+6*j,73-j)], R+8, 2)
    c.line([(52,50),(66,52),(86,70)], G+8, 2)
    c.bead(54,52,5,G)
    c.dot((53,52), R+7)
    for j in range(5):
        c.line((59+j*4,55+j*3,63+j*4,58+j*3), G+7)
    c.line([(12,51+t),(17,49+t//2),(25,49),(19,52+t)], R+6)
    c.dot((16,51+t), R+10)
    # Three incised gill plates under the eye, and gilt dashes following
    # the pectoral fin. Leave the whiskers and the jaw free to move.
    for j in range(3):
        x,y = 32+j*3,45+j
        c.line([(x,y),(x+1,y+2),(x-1,y+5)], G+2)
        c.line([(x+1,y),(x+2,y+2),(x,y+5)], G+9)
    c.line([(13,40),(16,37),(20,35)], G+3)
    c.line([(17,33),(21,33),(28,30),(36,22)], R+9)
    c.line([(25,41),(29,39),(30,37)], T+7)
    for j in range(3):
        x,y = 61+6*j,67+j
        c.line((x-3,y-5,x,y), R+2)
        c.line((x-2,y-5,x,y-2), R+9)
    c.line([(55,54),(62,53),(71,58)], G+6)
    c.line([(52,50),(54,49),(57,50)], I+9)
    return c.finish()


def fox(pose):
    """Porcelain fox mask. Mirror the brush strokes, then break the symmetry
    with light on the left cheek. A third eye opens before the volley.
    """
    c = Cel(120, 104)
    for side in (-1, 1):
        def pts(a):
            return [(60+side*x, y) for x,y in a]

        def fill(color, *a):
            c.poly(pts(a), color)

        def stroke(color, *a, w=1):
            c.line(pts(a), color, w)

        # Wisps behind the ears and the rope of the bell.
        lean = pose-1
        tip = 51+side*lean*3
        fill(T+3,(23,48),(42,36),(tip,22+lean*4),(50,37),(57,29-lean*3),
             (55,42),(44,54),(53,53+lean*3),(41,66),(28,67))
        stroke(T+7,(32,51),(47,41),(tip,31+lean*4),(48,45),(34,56),w=2)
        stroke(T+5,(32,62),(47,56+lean*2),(41,61))
        # Both bells lag the head, with a second hinge at the tassel.
        q,h = 60+side*45+4*lean,81-abs(lean)
        stroke(G+5,(28,48),(44,55),(47+side*lean*2,69),(45+side*lean*4,h),w=2)
        c.bead(q,h,5,G)
        c.line((q-4,h+1,q+4,h+1), INK)
        c.dot((q-1,h-2), I+11)
        for j in (-2,0,2):
            c.line([(q+j,h+5),(q+j+lean,h+10),(q+j+lean*3,h+15-abs(j))], R+7)
        c.line([(q-2,h+6),(q-2+lean,h+10)],G+8)
        # Ear, cheek tufts, jaw.
        fill(I+4,(0,19),(19,24),(30,12),(43,3),(42,24),(36,39),
             (40,52),(35,60),(40,61),(32,69),(21,74),(9,90),(0,94))
        fill(I+9,(0,20),(19,26),(31,14),(42,5),(39,25),(34,39),
             (37,52),(30,61),(36,62),(21,69),(8,86),(0,90))
        fill(R+4,(22,26),(39,11),(35,28),(31,35))
        fill(R+7,(25,26),(37,15),(30,31))
        stroke(G+8,(21,23),(40,7),(37,25),w=2)
        fill(R+6,(0,22),(12,23),(23,29),(16,28),(24,37),(10,31),(0,32))
        fill(I+11 if side < 0 else I+7,(0,33),(9,34),(20,41),(8,57),
             (4,66),(4,73),(0,78))
        # Bevelled temples and narrow reflected bands around the cheeks.
        fill(I+7,(12,33),(19,34),(26,39),(19,38))
        fill(I+5,(31,45),(34,42),(35,50),(28,55))
        stroke(I+11,(24,28),(31,36),(28,39),w=2)
        stroke(R+8,(25,26),(35,17),(31,25))
        stroke(R+3,(4,30),(11,27),(18,28))
        stroke(I+10,(7,65),(11,65),(8,69))
        stroke(I+6,(5,71),(12,77),(17,73))
        stroke(G+7,(6,40),(10,36),(13,36))
        stroke(I+11,(2,46),(4,52),(2,66),w=2)
        for a,b in ((31,50),(28,53),(30,52)):
            stroke(G+7,(a,b),(a+1,b))
        # Black tipped almond eyes under red lacquer markings.
        fill(R+6,(5,54),(10,44),(25,40),(31,32),(29,43),(18,46))
        fill(INK,(5,57),(13,48),(26,45),(32,40),(28,51),(20,57),(12,59))
        fill(G+6,(9,55),(16,50),(26,47),(21,54),(15,56))
        stroke(G+9,(10,55),(18,51),(24,49))
        fill(R+2,(16,49),(20,48),(17,56))
        stroke(R+6,(7,61),(18,61),(31,54),(27,59),(19,64),(10,64),w=2)
        stroke(R+5,(9,70),(17,66),(25,65),(16,70),(12,76))
        stroke(G+7,(29,61),(33,59))
        stroke(I+5,(2,60),(6,68),(6,75))
        stroke(INK,(0,82+pose),(5,83+pose),(12,78),w=2)
        stroke(R+5,(0,89),(5,88),(11,82))
        stroke(G+5,(0,24),(14,15),(23,9),(16,22),(6,27),w=2)
        # A thin gold seam under the glaze and three brush tips in the
        # curve of each ear. Keep the wide planes of white porcelain.
        stroke(G+4,(20,27),(29,18),(38,12))
        stroke(R+2,(27,26),(33,20),(31,28))
        stroke(R+9,(24,26),(30,20),(27,25))
        stroke(I+7,(36,31),(40,20),(41,11))
        stroke(I+5,(20,32),(24,37),(29,37))
        stroke(R+4,(20,44),(23,43),(26,40))
        stroke(R+9,(9,48),(13,44),(20,42))
        stroke(I+11,(11,54),(15,52))
        stroke(INK,(17,50),(17,54))
        stroke(G+4,(22,52),(25,49))
        stroke(R+3,(14,63),(20,62),(26,58))
        stroke(R+9,(9,61),(19,60),(25,57))
        # Reflected sea-green on the jaw, little whisker pores by the nose.
        stroke(T+4,(33,54),(31,59),(26,62))
        stroke(T+6,(33,55),(32,58))
        stroke(I+6,(23,70),(16,75),(9,84))
        stroke(I+8,(28,67),(21,69),(15,74))
        stroke(I+7,(7,71),(8,71))
        stroke(I+5,(9,73),(10,73))
        stroke(I+5,(6,74),(7,74))
        stroke(G+4,(9,33),(12,34),(15,37))
        stroke(R+6,(3,46),(1,50),(1,55))
        stroke(G+8,(5,47),(3,52),(3,56))
        c.line((q-2,80,q,78), I+9)
        c.line((q+1,83,q+3,81), G+3)
    c.poly([(53,75),(60,74),(67,75),(60,81)], INK)
    c.line((56,75,60,75), I+6)
    c.line((60,79,60,83), INK)
    c.poly([(60,8),(70,29),(60,47),(50,29)], G+5, INK)
    c.line([(51,29),(60,11),(68,29)], G+9, 2)
    c.poly([(60,17),(66,29),(60,42),(54,29)], R+3)
    r = 1+pose*3
    c.oval((54,29-r,66,29+r), T+6, INK)
    c.oval((58,29-r,62,29+r), T+2)
    c.line((60,29-r,60,29+r), INK)
    if pose == 2:
        c.line((56,28,58,25), T+9)
        c.line((62,33,64,30), T+8)
    c.dot((59,28), I+11)
    return c.finish()


SPRITES = [(f.__name__.upper(), [lambda i=i, f=f: f(i) for i in range(3)], None)
           for f in (moth, lantern, darter, lotus)]
