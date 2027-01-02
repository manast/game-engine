"""Indexed enemy sheets for Skipstone crossings 5–8.

The four large boss drawings
come from their native-resolution concept painters. All poses are compiled
by the normal DOS sheet loader, with the same origin for a whole pose set.
"""
import importlib.util
from math import cos, sin, pi
from pathlib import Path
import re
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw
import rounds
from pixels import stamp

GAME = Path(__file__).resolve().parents[1]
CONCEPT = GAME/'concepts'


def painter(group):
    folder = CONCEPT/group
    sys.path.insert(0,str(folder))
    spec = importlib.util.spec_from_file_location('paint'+group,folder/'paint.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


lower = painter('05-06')
upper = painter('07-08')


class Cell:
    """Small tools for painting in integer coordinates around a shared pivot."""
    def __init__(self, width=32, height=24):
        self.im = Image.new('P',(width,height))
        self.ox, self.oy = width//2, height//2
        self.pen = ImageDraw.Draw(self.im)

    def xy(self, points):
        return tuple(v + (self.oy if i&1 else self.ox) for i,v in enumerate(points))

    def line(self, k,*points,w=1):
        self.pen.line(self.xy(points),k,width=w)

    def poly(self, k,*points):
        self.pen.polygon(self.xy(points),k)

    def box(self, k,x,y,u,v):
        self.pen.rectangle(self.xy((x,y,u,v)),k)

    def disc(self,x,y,r,*inks):
        for k in inks:
            if r < 0: break
            self.pen.ellipse(self.xy((x-r,y-r,x+r,y+r)),k)
            r -= 1

    def stud(self,x,y,glint=157):
        self.line(127,x-1,y,x,y+1,x+1,y)
        self.pen.point(self.xy((x,y-1)),glint)

    def eye(self,x,y,pose):
        self.disc(x,y,3,127,162+pose,165+pose*2)
        self.line(138,x-1,y-1,x,y-1)

    def wing(self,x,y,dx,dy):
        # A foil catches a second glint where the vein meets the trailing edge.
        a,b = x+dx,y+dy
        self.poly(127,x-2,y,x+2,y,a+2,b+3,a,b-1,a-4,b)
        self.poly(141,x,y,a+1,b+3,a,b,a-3,b)
        self.line(146,x,y,a-3,b,a,b)
        self.line(144,x,y,a,b+2)
        self.line(148,a-2,b,a,b)

    def wheel(self,x,y,r,pose):
        self.disc(x,y,r,127,186,184,127)
        for i in range(6):
            a = (i+pose/3)*pi/3
            self.line(186,x,y,x+round((r-3)*cos(a)),y+round((r-3)*sin(a)))
        self.disc(x,y,2,127,154,157)
        self.line(189,x-r+2,y-r+3,x-r+4,y-r+1)


def shellfish(t):
    c = Cell()
    a = 1+t
    c.poly(127,-14,2,-11,-6,-5,-10,5,-10,12,-5,14,2,9,10,-8,10)
    c.poly(171,-11,2,-7,-6,9,-4,12,4,8,7,-9,7)
    for x in range(-10,11,5):
        h = -5-(10-abs(x))//3-t
        c.poly(175,x-2,h,x+2,h-1,x//2,2-a)
        c.line(180,x-2,h,x,h-1,x+1,h)
        c.line(177,x,h,x//2,1-a)
    c.line(133,-12,1-a,-5,-a,5,-a,12,1-a)
    c.line(137,-10,2+a,-3,3+a,8,2+a,11,a)
    c.disc(-3,2,2+t,127,144,147,148)
    c.line(154,-8,7,-2,9,6,8,10,6)
    c.line(175,-10,5,-6,7,5,7,10,5)
    c.line(180,-7,6,-3,7,2,7)
    for x in (-9,-6,2,6,9):
        c.line(135,x,2-a,x,4-a)
    return c


def bat(t):
    c = Cell()
    for s in (-1,1):
        y = (-11,-5,3)[t]
        c.poly(127,0,-1,s*8,y,s*15,y+1,s*13,y+4,s*14,y+8,s*10,y+6,s*6,y+9,0,4)
        c.poly(176,0,0,s*8,y+1,s*13,y+2,s*11,y+4,s*12,y+6,s*9,y+4,s*6,y+7)
        c.line(180,s*3,0,s*8,y+1,s*13,y+1)
        c.line(173,s*8,y+1,s*7,y+6)
        c.poly(127,s,-1,s*5,-7,s*4,4,0,9)
        c.line(178,s*2,-2,s*4,-5)
        c.line(166,s,1,s*3,0)
        c.line(169,s*2,0,s*3,0)
        c.line(153,s*4,5,s*6,7)
        c.line(138,s,3,s,5)
        c.line(177,s*2,-2,s*3,-3)
        c.line(165,s*3,4,s*2,6)
    c.line(186,-2,-2,0,-3,2,-2)
    return c


def fish(t):
    c = Cell()
    d = (-2,0,2)[t]
    c.poly(127,5,0,14,d-8,12,d,15,d+8)
    c.line(145,6,1,13,d-6,11,d,13,d+5,7,2)
    c.poly(127,-14,1,-9,-5,-7,-10,1,-7,11,0,2,6,6,10,-6,7)
    c.poly(142,-13,1,-6,-5,-5,-8,2,-5,9,0,2,4,2,7,-6,5)
    c.line(146,-11,-1,-5,-5,0,-5,5,-2)
    c.line(135,-11,3,-4,5,2,4)
    for x in (0,3,6):
        c.line(144,x,-3,x+1,0,x-1,2)
    c.poly(145,-3,0,3,1+d,-1,3)
    c.eye(-7,0,t)
    c.line(138,-13,1,-11,1)
    c.line(154,-3,4,0,6,3,7)
    c.line(157,-5,-5,-4,-7,-2,-6)
    c.line(147,10,d,13,d+4)
    return c


def parcel(c,x,y,r):
    for k in [127,156,152,154]:
        c.poly(k,x-r,y,x-r//2,y-r+1,x+r//2,y-r+1,x+r,y,x+r//2,y+r-1,x-r//2,y+r-1)
        r -= 1
    c.line(158,x-2,y-2,x,y-3,x+1,y-3)
    c.line(151,x+1,y-2,x-1,y,x+1,y,x-1,y+2)


def courier(t):
    c = Cell()
    c.wing(-2,0,(-9,-5,0)[t],(-7,-10,-9)[t])
    c.wing(1,0,(3,9,13)[t],(-10,-8,-3)[t])
    c.poly(127,-12,2,-8,-4,6,-3,14,1,4,5,-10,5)
    c.box(154,-7,-2,7,2)
    for x in (0,4,8):
        c.line(150,x,-2,x+1,2,w=2)
        c.line(158,x-2,-2,x-1,-1)
    c.disc(-8,0,4,127,141,145,147)
    # The wax seal is a separate, breakable object below the courier.
    c.line(156,-4,4,-3,6,4,6,5,4)
    c.line(168,4,-2,6,-2)
    return c


def hornet(t):
    c = Cell()
    c.wing(-2,-2,(-5,1,9)[t],(-8,-9,-5)[t])
    c.wing(0,0,(7,11,14)[t],(-10,-7,-3)[t])
    c.poly(127,-13,-2,-7,-5,0,-3,7,-2,14,4,12,9,3,5,-3,3,-12,6)
    c.poly(164,-1,0,8,0,13,5,12,7,6,5)
    for x in (5,9):
        c.line(155,x,x//3+4,x+2,x//3,w=2)
        c.line(157,x+1,x//3,x+2,x//3)
    c.line(189,-15,6,-12,3,-7,3)
    c.line(156,-13,-2,-7,-5,-2,-3)
    c.disc(-2,0,4,127,161,165,167)
    c.disc(-9,0,3,127,144,146,148)
    c.line(166+t,-4,4,-9,9,-7,9)
    return c


def porter(t):
    c = Cell()
    for x,s in [(-7,-1),(7,1)]:
        c.wing(x,0,s*(6+t),-10+2*t)
        c.line(127,x,0,x+6*s,5,x+4*s,10,w=3)
        c.line(155,x,0,x+6*s,5,x+4*s,10)
        c.disc(x,-1,4,127,153,155,157)
    c.box(127,-9,-3,9,3)
    c.line(186,-7,-3,7,-3)
    parcel(c,0,4,8)
    c.eye(-8,1,t)
    return c


def bunting(t):
    c = Cell()
    y = (-11,-5,5)[t]
    c.poly(127,-14,0,-10,-5,-4,-5,5,0,14,-4,11,1,14,4,4,3,-2,7,-9,5,-11,2)
    c.poly(135,-12,0,-9,-4,-4,-3,3,1,12,-2,9,1,12,3,3,2,-2,6,-8,4)
    c.line(163,-11,1,-8,4,-4,4)
    c.line(127,-9,-1,-8,-1)
    c.line(156,-14,1,-11,1)
    c.poly(183,-5,0,5,y,13,y+1,9,y+3,10,y+5,2,y+5)
    c.poly(186,-3,0,5,y+1,10,y+1,4,y+4)
    c.line(137,-3,0,5,y+1,10,y+1)
    c.line(189,1,1,6,y+3)
    c.line(183,-2,2,3,1,9,y+3)
    c.line(165,-8,4,-5,4,-2,3)
    c.line(188,3,3,8,2,11,0)
    c.line(186,-10,-3,-5,-4,-2,-3)
    return c


def wagon(t):
    c = Cell()
    for x in (-7,7): c.wheel(x,6,5,t)
    c.box(127,-13,-7,13,5)
    c.box(164,-12,-6,12,1)
    c.box(184,-10,-4,10,1)
    for x in range(-10,11,5):
        c.line(155,x,-6,x,0)
    c.box(127,-8,-10,6,-7)
    c.line(188,-6,-9,5,-9)
    c.line(156,-13,-7,13,-7)
    c.line(154,-13,2,13,2)
    c.line(186,-15,-2,-3,-2,w=2)
    c.eye(-2,-3,t)
    c.line(189,-12,4,12,4)
    c.line(186,-14,2,-15,6,-10,3)
    c.box(142,6,-5,10,-1)
    c.line(146,7,-5,9,-5)
    c.line(156,-9,4,-9,9,w=2)
    c.disc(-9,8,3,127,162,165,169)
    return c


def signal(t):
    c = Cell()
    for s in (-1,1):
        y = s*(3*t-4)
        c.line(127,0,1,13*s,y,w=6)
        c.line(164,1,1,13*s,y,w=3)
        c.line(156,3*s,0,12*s,y-1)
        c.disc(11*s,y,3,127,154,156,158)
    c.poly(127,0,-11,7,-4,4,7,0,11,-4,7,-7,-4)
    c.line(189,-4,-3,0,-8,4,-3)
    c.line(155,-3,5,0,8,3,5)
    c.line(154,-6,-2,0,-6,6,-2)
    c.line(186,-5,2,-3,5,3,5,5,2)
    c.line(145,-2,7,0,9,2,7)
    c.line(156,0,-10,0,-6)
    c.eye(0,0,t)
    return c


def tender(t):
    c = Cell()
    c.poly(127,-15,0,-8,0,-6,-6,3,-7,8,-2,14,0,10,7,-8,7)
    c.box(141,-6,-5,4,0)
    c.line(147,-5,-4,3,-4)
    c.line(156,-13,1,12,1)
    c.line(145,-10,3,-7,6,9,6)
    c.line(154,3,-2,3,-10,10,-8,4,-6)
    c.line(185,-12,2,-7,5,8,5,11,2)
    c.line(186,7,0,9,-3,13,-3)
    c.box(164,1,-2,6,0)
    c.line(168,2,-2,5,-2)
    c.line(189,-9,-5,1,-5)
    for x in (-5,0,5): c.line(156,x,3,x+1,3)
    c.eye(-5,-1,t)
    c.line(145,-12,8,-6,8)
    c.line(143,5,8,11+t,8)
    return c


def buoy(t):
    c = Cell()
    c.poly(127,-12,5,-7,0,-5,-7,0,-11,5,-7,7,0,12,5,8,9,-8,9)
    for s in (-1,1):
        c.line(154,s*4,-6,s*5,1,s*9,4)
        c.line(145,s*10,5,s*7,8)
    c.line(156,-6,-6,0,-10,6,-6)
    c.poly(143,-4,-7,0,-10,3,-7)
    c.line(186,-7,2,7,2)
    c.line(153,-8,5,-5,7,5,7,9,5)
    c.line(188,-8,4,8,4)
    c.eye(0,-2,t)
    c.line(164,-4,6,4,6)
    c.line(146,-9+t,10,8,10)
    return c


def echo(t):
    c = Cell()
    for s in (-1,1):
        y=s*(8+t)
        c.poly(127,-5,0,3,y,10,y,6,s*3,13,s*5,13,0)
        c.line(145,-1,0,5,y-s,8,y-s)
        c.line(180,7,s*2,12,s*4)
        c.line(186,-3,s*3,4,y-s*2,7,y-s*2)
        c.line(175,4,s*4,8,s*4)
        c.line(154,2,s*4,6,s*5)
    c.poly(127,-15,0,-6,-5,3,-4,11,0,4,4,-6,4)
    c.poly(176,-13,0,-6,-4,2,-3,8,0,2,2,-7,2)
    c.line(181,-10,-1,-5,-3,1,-3)
    c.line(146,-11,1,6,1)
    c.line(139,-7,0,7,0)
    c.disc(-4,-2,3,127,143,146,148)
    c.line(179+t,9,0,14,0)
    return c


def valve(c,x,y,r,t):
    """Iris port in a fluted brass bezel."""
    c.disc(x,y,r,127,154,151,156,152,183,184)
    c.pen.arc(c.xy((x-r+1,y-r+1,x+r-1,y+r-1)),201,299,158)
    if r>10:
        for i in range(8):
            a = i*pi/4
            c.disc(x+round((r-3)*cos(a)),y+round((r-3)*sin(a)),1,151,157)
    h = (1,3,r-5)[t]
    c.pen.ellipse(c.xy((x-r+5,y-h,x+r-5,y+h)),142 if not t else 163)
    c.line(146 if not t else 168,x-r+6,y,x+r-6,y)
    if t:
        c.disc(x,y,h-1,165,168,169,138)
        c.line(138,x-1,y-1,x+1,y)
    # Shadow under the upper lip and opposing highlights on the leaves.
    for angle,k in ((22,152),(100,154),(218,158),(305,155)):
        d = r-2
        c.pen.arc(c.xy((x-d,y-d,x+d,y+d)),angle,angle+34,k)
    if not t:
        c.line(145,x-r+5,y-2,x-1,y-2,x+1,y-3)
        c.line(186,x+1,y+3,x+r-5,y+2)
    else:
        c.line(157,x-3,y-2,x-2,y-3)


def cantor(t, m):
    c = Cell(96,104)
    # A ribbed nautilus. The valves on its organ pipes sit on the three
    # actual firing lines in the nave, 40 pixels apart.
    for s in (-1,1):
        for j in range(3):
            y=s*(16+j*4)
            wave = (0,2,3,0,-2,-3)[(m+j)%6]
            tip = -34-j*4+wave
            pts=[0,y, -10,y+s*8, -23,y+s*(5-wave),tip,y+s*(wave-j+2)]
            c.line(127,*pts,w=5)
            c.line(176,*pts,w=3)
            c.line(180,*pts)
        pts=[17,0,17,s*39,10,s*44,-29,s*44]
        c.line(127,*pts,w=13)
        c.line(184,*pts,w=9)
        c.line(186,*pts,w=5)
        c.line(188,*pts,w=2)
        for x in (-19,-5,9):
            c.box(151,x,s*44-5,x+4,s*44+5)
            c.line(156,x+1,s*44-5,x+1,s*44+4)
    for y in (-40,0,40):
        c.box(127,-36,y-6,-10,y+6)
        c.box(153,-34,y-4,-12,y+4)
        c.line(157,-33,y-3,-10,y-3)
        c.line(151,-34,y+2,-12,y+2)
        if y:
            # Sleeves travel with the breath, the beak has its own clock.
            u = -34 + (0,3,4,0,-3,-4)[m]
            c.line(186,u,y,-22,y,w=5)
            c.line(189,u,y-2,-22,y-2)
            valve(c,u,y,9,(1,0,0,1,2,2)[m])
        else:
            valve(c,-34,y,9,t)
    c.disc(12,0,34,127,141,145,143,141,140)
    for r,k in [(32,147),(30,145),(29,144),(26,142)]:
        c.pen.arc(c.xy((12-r,-r,12+r,r)),183,286,k)
    # Pearl-lined septa continue behind the spiral. A thin rim alternating
    # with a dark one keeps the large crescent from looking like a flat disk.
    for i in range(-9,0):
        a = i*.22
        polar = lambda r,u: (12+round(r*cos(u)),round(r*sin(u)))
        c.poly(141+(i&1),*polar(30,a),*polar(30,a+.22),*polar(14,a+.38),*polar(15,a+.22))
        c.line(139,*polar(30,a),*polar(24,a+.03),*polar(18,a+.15))
        c.line(144,*polar(29,a+.04),*polar(25,a+.06))
        c.line(145,*polar(28,a+.07),*polar(28,a+.16))
        c.line(147,*polar(29,a+.08),*polar(29,a+.11))
    # Shell chambers diminish toward the pearl.
    for i in range(25):
        a,b = i*.38,(i+1)*.38
        r = 30-i*.85
        def spoke(u,n):
            return round(12+cos(u)*n),round(sin(u)*n)
        c.poly(142+i%2,*spoke(a,r),*spoke(b,r-1),*spoke(b,r-14),*spoke(a,r-14))
        c.poly(144,*spoke(a,r),*spoke(b,r-1),*spoke(b-.04,r-5),*spoke(a+.07,r-4))
        c.line(146,*spoke(a,r-1),*spoke(b,r-2),*spoke(b+.12,r-8))
        c.line(140,*spoke(a,r),*spoke(a+.2,r-12))
        if i<13:
            c.line(154,*spoke(a,r+1),*spoke(a+.12,r-4))
            c.line(146,*spoke(a+.23,r-8),*spoke(a+.26,r-9))
        if i%2==0:
            c.line(147,*spoke(a+.09,r-2),*spoke(b-.05,r-2))
    c.disc(12,0,8,139,145,143,145,146,147,148)
    c.line(148,7,-4,10,-6,13,-6)
    c.line(146,7,2,10,5,14,5,17,2)
    c.line(144,11,6,14,6)
    c.line(138,9,-2,11,-4,13,-4)
    for s in (-1,1):
        c.line(127,-16,0,-12,s*14,-22,s*19,-34,s*14,w=6)
        c.line(155,-16,0,-12,s*14,-22,s*19,-34,s*14,w=3)
        c.line(157,-14,s*13,-22,s*18,-33,s*14)
        for i in range(5):
            x=-21+i*6
            c.line(154,x,s*40,x+2,s*40)
            c.line(188,x,s*46,x+2,s*46)
            u,v=-16+i*7,s*(32+abs(i-2))
            c.line(151,u,v,u+3,s*40,w=3)
            c.line(156,u,v,u,s*38)
        for x in (-23,-17,-10,-3):
            c.line(150,x,s*39,x+1,s*42)
            c.line(156,x+1,s*39,x+2,s*41)
        for x in (-12,2,15):
            c.stud(x,s*44,189)
        for i in range(4):
            x=-21+i*4
            c.line(134,x,s*13,x+2,s*10)
            c.line(137,x+1,s*13,x+2,s*11)
    valve(c,-15,0,14,t)
    # Open a beak where the two curled lips part.
    for s in (-1,1):
        y=s*(3+t*4)
        c.poly(185,-28,y,-15,y+s*3,-6,y,-17,y-s*3)
        c.line(134,-27,y,-15,y-s*3,-7,y)
        c.line(137,-22,y-s,-17,y-s*2)
    return c


def press(t, m):
    c = Cell(96,80)
    for s in (-1,1):
        x=26*s
        y=14+s*(6,4,1,-1,-4,-6)[m]
        # Paired piston rods, exhaust louvers, and clamps.
        c.line(127,x,-19,x,y+14,w=17)
        c.line(186,x,-18,x,y+13,w=12)
        c.line(189,x-3,-18,x-3,y+10,w=3)
        for v in range(-10,y-4,5):
            c.line(184,x-6,v,x+6,v+1,w=2)
        c.poly(127,x-13,y+1,x+12,y+1,x+8,y+13,x+16,y+17,x-15,y+17,x-8,y+10)
        c.box(161,x-10,y+2,x+10,y+9)
        c.line(155,x-11,y+12,x+11,y+12,w=3)
        for u in (-8,-1,6): c.line(151,x+u,y+16,x+u+4,y+12,w=3)
        for u in (-9,8):
            c.line(187,x+u,y+11,x+u+3,y+11)
            c.stud(x+u,y+14,189)
        c.line(153,x-8,y+10,x+8,y+10)
        c.line(185,x-11,y+16,x+11,y+16)
        valve(c,x,y,10,2 if y > 17 else int(y >= 13))
        c.disc(x,-17,15,127,152,155,153,151,127)
        c.wheel(x,-17,10,m)
        c.disc(x,-17,6,151,163,165,167)
        c.line(169,x-4,-18,x,-21,x+1,-21)
        c.line(138,x-3,-19,x-2,-20)
        c.line(157,x-7,-28,x-1,-31,x+5,-30)
        for u in range(-1,2):
            c.line(127,x+u*5,-28,x+u*6,-34+u,w=4)
            c.line(156,x+u*5,-29,x+u*6,-33+u)
    # The press hides a scarab's mask and a toothed throat.
    for s in (-1,1):
        c.poly(127,s*11,-17,s*6,-31,s*18,-39,s*16,-31,s*24,-22)
        c.poly(153,s*13,-19,s*8,-30,s*16,-36,s*13,-29,s*21,-21)
        c.line(157,s*10,-24,s*8,-30,s*16,-36)
    c.poly(127,-30,-24,-10,-30,10,-30,30,-24,18,3,7,18,-7,18,-18,3)
    c.poly(153,-27,-22,-9,-28,9,-28,27,-22,14,-4,-14,-4)
    c.line(157,-24,-22,-8,-27,8,-27,24,-22)
    for x in range(-15,16,5):
        c.line(150,x,-20,x,-10,w=3)
        c.line(157,x+1,-21,x+1,-14)
    for s in (-1,1):
        c.poly(127,s*6,-12,s*21,-20,s*22,-12,s*18,-6,s*9,-3)
        c.poly(144,s*9,-11,s*20,-18,s*18,-11,s*14,-8)
        c.line(147,s*9,-11,s*18,-16)
        c.line(158,s*20,-9,s*15,-5,s*11,-5)
    c.poly(150,-18,0,-8,-8,8,-8,18,0,9,19,-9,19)
    c.poly(155,-16,0,-8,-7,8,-7,16,0,9,16,-9,16)
    c.poly(127,-14,1,-7,-5,7,-5,14,1,8,14,-8,14)
    for x in range(-9,10,3):
        v=5-abs(x)//3
        c.line(162+t*2,x,3-v,x,5+v)
        c.line(165+t*2,x,5-v,x,3+v)
        c.line(133,x-1,1-v,x,3-v)
        c.line(136,x,3-v,x+1,1-v)
    c.line(158,-9,16,9,16)
    c.line(151,-8,18,8,18)
    # Folded brow, lit bevels and the teeth of the moving press.
    for s in (-1,1):
        c.line(151,s*3,-24,s*11,-24,s*19,-21)
        c.line(156,s*6,-25,s*11,-25,s*17,-23)
        c.line(143,s*8,-10,s*13,-7,s*16,-9)
        c.line(148,s*10,-12,s*15,-14)
        c.line(154,s*14,-2,s*18,-5,s*22,-6)
        c.line(151,s*15,1,s*10,12,s*6,14)
        c.line(158,s*15,0,s*13,5)
        c.stud(s*11,8)
        c.stud(s*23,-21)
    c.poly(150,0,-29,5,-24,0,-17,-5,-24)
    c.poly(156,0,-28,3,-24,0,-20,-3,-24)
    c.poly(163,0,-27,2,-24,0,-21,-2,-24)
    c.line(168,-1,-24,0,-26)
    for x in range(-6,7,3):
        v = 12-abs(x)//3
        c.line(130,x,v,x+1,v-3)
        c.line(136,x,v,x,v-2)
    return c


def coupler(t, m):
    # The two engines share the drawing but drive their own pistons.
    c = Cell(96,56)
    for x,y in [(-14,-11),(25,-11),(32,-8)]:
        c.box(183,x-3,y-5,x+3,y+5)
        c.line(187,x-1,y-5,x-1,y+1)
        c.line(154,x-4,y-5,x+4,y-5,w=2)
        c.line(157,x-3,y-5,x+1,y-5)
    y = 0
    c.poly(127,-36,y-9,-25,y-15,11,y-15,18,y-11,34,y-11,40,y-4,40,y+14,-37,y+14)
    c.box(163,-25,y-12,31,y+10)
    c.line(156,-28,y-11,-23,y-13,12,y-13,16,y-10,32,y-10)
    c.box(183,-14,y-7,35,y+7)
    for x in (-12,0,12,24):
        c.box(160,x,y-6,x+9,y+6)
        c.box(164,x+1,y-5,x+8,y+2)
        c.line(168,x+1,y-5,x+7,y-5)
        c.line(154,x+9,y-7,x+9,y+7)
        c.line(158,x+8,y-6,x+8,y-2)
        c.box(151,x+1,y-4,x+7,y+3)
        c.box(160,x+2,y-3,x+6,y+2)
        c.box(196,x+3,y-2,x+5,y+1)
        c.line(201,x+3,y,x+5,y)
        c.line(169,x+3,y+4,x+7,y+4)
    c.line(166,-16,y-10,15,y-10)
    c.line(154,12,y-11,19,y-8,34,y-8)
    c.line(188,-11,y-13,11,y-13,17,y-10)
    c.line(186,19,y-10,32,y-10)
    c.box(184,34,y-7,39,y+6)
    for v in range(-6,7,3):
        c.line(187,35,y+v,38,y+v)
    c.line(156,-29,y+9,37,y+9)
    for x in (-12,0,12,24):
        # Slotted ash boxes and the latch below each furnace window.
        c.line(154,x,y+5,x+9,y+5)
        c.line(151,x+1,y+6,x+6,y+6)
        c.line(165,x+4,y-3,x+4,y+1)
        c.stud(x+8,y+4,188)
        c.line(167,x+1,y-8,x+6,y-8)
    for x in range(-11,34,4):
        c.line(185,x,y+11,x+1,y+11)
        c.line(187,x,y+10,x+1,y+10)
    for x in (-4,21):
        c.wheel(x,y+15,10,-m)
        for r,k in [(9,189),(7,155),(6,151)]:
            c.pen.arc(c.xy((x-r,y+15-r,x+r,y+15+r)),195,312,k)
        c.disc(x,y+15,4,183,165,161,156,158)
    dx = round(5*cos(m*pi/3))
    v = y+15-round(5*sin(m*pi/3))
    c.line(183,-4+dx,v,21+dx,v,w=5)
    c.line(186,-4+dx,v,21+dx,v,w=3)
    c.line(189,-4+dx,v-1,21+dx,v-1)
    for x in (-4,21):
        c.disc(x+dx,v,3,150,155,158,183)
    # Bevelled wedge ploughs.
    c.poly(127,-30,y-5,-25,y+15,-45,y+22,-45,y+17,-34,y+9)
    c.poly(186,-31,y,-28,y+14,-43,y+20,-43,y+17,-34,y+10)
    c.line(189,-43,y+17,-36,y+11,-32,y+4)
    for v in range(3):
        c.line(184,-35+3*v,y+10-2*v,-38+3*v,y+17-v)
    c.line(189,-39,y+18,-31,y+15)
    c.line(156,-42,y+19,-30,y+14)
    # Rams are housed in square black steel jackets.
    c.poly(183,-44,y-9,-38,y-15,-22,y-15,-15,y-8,-15,y+3,-39,y+3,-44,y)
    c.line(187,-43,y-8,-37,y-14,-23,y-14,-16,y-7)
    c.line(189,-42,y-8,-37,y-13,-30,y-13)
    c.line(154,-40,y+1,-16,y+1)
    c.line(186,-42,-6,-37,-11,-29,-11)
    c.line(164,-34,-13,-29,-13)
    c.line(164,-41,-3,-39,-1,-31,-1)
    c.line(155,-39,3,-32,3)
    c.box(164,-45,y-8,-42,y-2)
    c.line(168,-45,y-7,-45,y-4)
    for x in (-39,-35,-31):
        c.line(155,x,y-9,x,y-2)
        c.line(187,x+1,y-8,x+1,y-6)
    valve(c,-24,y-5,8,2-t)
    return c


def coupling(t):
    c = Cell(80,48)
    c.oy += 8
    # The upper and lower locomotives share a chain under tension.
    for x in (-8,25):
        for i in range(3):
            v=-17+i*8
            u=x+round(sin(i*pi/5)*(5-2*t))
            c.disc(u,v,6,127,186,185,127)
            c.line(188,u-4,v-3,u-1,v-5,u+2,v-5)
            c.line(153,u-1,v-2,u-1,v+2)
            c.line(156,u,v-2,u,v+2)
    # The exposed coupling is a padlock with a lifting shackle.
    c.disc(-18,-5-2*t,9,183,186,189,186,183,127)
    c.box(127,-29,-6,-7,11)
    c.box(153,-28,-5,-8,9)
    c.line(157,-28,-5,-9,-5)
    for x in (-28,-11):
        c.line(151,x,-4,x,9,w=3)
        c.line(155,x,-3,x,4)
    c.line(151,-26,7,-10,7)
    c.disc(-18,0,5,127,161,163+t*2,166+t,169)
    c.line(127,-18,1,-18,6,w=3)
    c.line(158,-22,-3,-20,-4,-17,-4)
    return c


def pilot(t):
    c = Cell(108,76)
    # Bank the entire silhouette, including the cockpit and both engine pods.
    lift=(0,-4,3)[t]
    for s in (-1,1):
        edge=s*(28+lift*s)
        c.poly(127,-26,0,12,edge,33,edge+s*4,21,s*10,40,s*13,48,s*5,25,0)
        c.poly(174,-20,0,12,edge-s*2,30,edge+s*2,18,s*9,39,s*11,44,s*5,23,0)
        c.poly(176,-11,s*6,13,edge-s*4,25,edge-s*2,17,s*11)
        c.line(180,-20,0,12,edge-s,29,edge+s*2)
        c.line(144,-15,s*2,14,edge-s*5,24,edge-s*3,w=2)
        c.line(147,-5,s*9,12,edge-s*6)
        c.poly(173,6,edge-s*6,17,edge-s,25,edge,16,s*10)
        c.line(178,3,edge-s*7,15,edge-s*2,26,edge+s)
        c.line(187,16,edge-s*4,22,edge-s*4,18,edge-s*7)
        c.line(158,10,edge-s*4,17,edge-s*2)
        y=s*17+lift
        c.poly(127,-21,y,1,y-6,29,y-4,41,y,29,y+4,2,y+5)
        c.poly(141,-16,y,1,y-4,31,y-2,37,y,28,y+3,1,y+3)
        c.line(147,-13,y,6,y-3,26,y-3)
        c.line(181,-10,y+1,3,y+3,28,y+2)
        for x in (14,17,20,23):
            c.line(184,x,y-2,x-1,y+1)
            c.line(187,x,y-2,x,y-1)
        c.line(168,14,y+1,36,y+1)
        c.line(145,32,y,49,y)
        c.disc(6,y,6,127,151,156,140,145,147,148)
    c.poly(127,-53,0,-25,-10+lift,4,-14+lift,23,-9+lift,38,0,20,10+lift,1,13+lift,-29,7+lift)
    c.poly(174,-48,0,-23,-9+lift,3,-12+lift,27,-5+lift,32,1,13,9+lift,-16,6+lift)
    c.line(180,-45,0,-18,-8+lift,5,-11+lift,23,-6+lift,w=2)
    c.line(145,-43,1,-17,4+lift,7,6+lift,23,3+lift)
    c.line(156,-36,0,-23,-4+lift,-10,-5+lift)
    for x in (11,16,21):
        c.line(172,x+3,-5+lift,x,3+lift,w=3)
        c.line(179,x+2,-4+lift,x,1+lift)
    c.line(146,25,lift,50,lift,w=3)
    c.line(148,26,lift,43,lift)
    # Black glass, a gold nose and the pilot's mirrored visor.
    c.line(152,-44,0,-18,-6+lift,-22,lift,-39,1)
    c.line(157,-40,0,-24,-4+lift)
    c.line(147,-19,7+lift,-2,10+lift,15,7+lift)
    c.line(178,24,-3+lift,30,lift,23,3+lift)
    for x in (-20,-16,-12):
        c.line(189,x,3+lift,x+1,3+lift)
    c.poly(127,-25,lift,-14,-11+lift,-3,-15+lift,10,-10+lift,14,lift,4,7+lift,-17,5+lift)
    c.poly(154,-23,lift,-12,-10+lift,-2,-13+lift,9,-9+lift,11,lift,4,5+lift,-16,4+lift)
    c.line(157,-21,lift,-12,-9+lift,-2,-12+lift,6,-10+lift)
    c.poly(141,-20,lift,-11,-7+lift,0,-11+lift,7,-8+lift,10,lift,3,4+lift,-15,2+lift)
    c.poly(143,-18,lift,-10,-6+lift,-4,-9+lift,2,-9+lift,-6,-3+lift,-9,lift)
    c.line(146,-16,lift,-11,-4+lift,-3,-8+lift)
    c.line(148,-11,-5+lift,-7,-7+lift)
    c.line(140,-5,-7+lift,-9,2+lift,w=2)
    c.poly(127,-5,-5+lift,2,-9+lift,7,-6+lift,7,lift,1,3+lift,-5,lift)
    c.line(188,-5,-5+lift,1,-8+lift,5,-7+lift)
    c.line(165+t,-4,-3+lift,1,-1+lift,6,-4+lift,w=1+t)
    c.line(138,-1,-2+lift,2,-2+lift)
    c.line(143,5,2+lift,8,1+lift,9,-1+lift)
    # Full-pixel chevrons move with their nacelles. The canopy catches
    # the light above the visor, with a warmer glow on the bottom sill.
    for s in (-1,1):
        y = s*17+lift
        c.line(186,-10,y-1,-1,y-4,9,y-4)
        c.line(140,-10,y+1,0,y+3)
        c.line(147,-7,y,0,y-2)
        c.line(148,4,y-3,6,y-4)
        c.line(156,10,y+3,14,y+3)
        c.line(183,22,y,29,y)
        c.line(181,26,y-1,32,y-1)
        c.line(147,10,y+s*4,16,y+s*8,22,y+s*8)
        c.line(176,14,y+s*5,18,y+s*7,23,y+s*7)
    c.line(179,-38,0,-28,-2+lift,-22,-2+lift)
    c.line(185,-16,1+lift,-11,2+lift,-6,2+lift)
    c.line(148,-14,-2+lift,-5,-8+lift)
    c.line(157,-10,3+lift,1,5+lift,6,4+lift)
    c.line(190,-3,-5+lift,-1,-6+lift,1,-6+lift)
    c.line(177,3,-6+lift,5,-5+lift)
    c.line(151,13,6+lift,21,4+lift)
    c.line(157,16,5+lift,20,4+lift)
    return c


def bell_detail(p, pose, m):
    """Twisted hangers and a ceremonial bronze casting above the river."""
    for x in (237,252):
        for y in range(1,13,4):
            p.line((x-1,y,x+1,y+2),108)
            p.line((x-1,y+1,x,y+2),123)
        p.arc((x-6,13,x+6,30),182,269,126)
        p.line((x-4,17,x-4,22),115)
    # Fluting follows the flare. A narrow edge of verdigris runs down
    # the shaded side of each rib without breaking the bronze highlight.
    for s in (-1,1):
        for u in (3,9,15):
            x = 244+s*u
            p.line((x,28,x+s,31,x+3*s,35),112 if s<0 else 107)
            p.line((x-1,28,x-1+s,31,x-1+3*s,34),123 if s<0 else 116)
        for u in (15,23,29):
            x = 244+s*u
            p.line((x,52,x+2*s,63,x+6*s,72),108)
            p.line((x-1,53,x-1+2*s,63,x-1+6*s,71),121 if s<0 else 143)
        # Feathered guards on either side of the open diamond.
        for j in range(3):
            x,y = 244+s*(13-j),59+j*4
            p.line((x,y,x+6*s,y-1,x+10*s,y-4),106,2)
            p.line((x,y,x+6*s,y-1,x+9*s,y-4),145-j)
            p.line((x,y,x+2*s,y),147-j)
    for x in range(213,278,8):
        y = 80-abs(x-244)//22
        p.line((x-3,y,x,y+2,x+3,y,x,y-2,x-3,y),110)
        p.line((x-2,y,x,y-2,x+2,y),122 if x<247 else 118)
        p.point((x,y),143)
    for x in range(217,276,4):
        p.line((x,45,x+1,45),109)
        p.point((x,44),124)
    p.line((199,94,206,92,222,91,254,91,279,92,289,94),111)
    p.line((211,93,222,92,241,92),119)
    p.line((199,96,212,98,227,99),143)
    u,v = CLAPPER[m]
    p.arc((u-10,v-10,u+10,v+10),193,283,125)
    p.arc((u-10,v-10,u+10,v+10),0,100,111)
    p.line((u-5,v-2,u-2,v-5,u,v-5),169 if m == 5 else 167)
    p.line((u,v+6,u+3,v+5,u+5,v+3),164 if m == 5 else 162)
    if m == 5:
        p.line((u+1,v-5,u-1,v,u+3,v+1),138)
    if pose == 2:
        p.line((239,60,243,56,247,60),148)


def queen_detail(p, pose, m):
    """Amber facets, compound eye, spines and reflected bands on the sting."""
    p.line((208,55,216,57,224,55),150)
    for x in (211,216,221,226):
        p.line((x,59,x+1,59),151)
        p.point((x,58),158)
    p.polygon((217,44,220,50,217,55,214,50),150,157)
    p.line((217,47,218,50,217,52),165)
    p.point((216,49),138)
    # Make the tiny hexagonal lenses follow the sloping eye, leaving
    # the white highlight unbroken at the top.
    for j in range(4):
        for k in range(4-j//2):
            x = 210+4*k+(j&1)*2
            y = 73-k*2+j*2
            p.line((x-1,y,x,y+1,x+1,y),143+j%2)
            p.point((x,y-1),147 if j<2 else 145)
    p.line((209,72,214,69,219,67),148)
    p.line((198,81,203,73,206,71),156)
    p.line((201,81,205,77),152)
    p.line((202,84,205,83,205,81),151)
    p.line((215,83,224,78,228,73),168)
    p.line((216,85,224,81,227,78),162)
    for j in range(4):
        x,y = 237+j*4-(2-pose)*2,66+j
        p.line((x,y,x+3,y+5,x+3,78-j),163)
        p.line((x-1,y,x+2,y+5),168)
        p.point((x,80-j),169)
    p.line((230,81,235,84,241,85,248,82),169)
    for x,y in ((260,72),(265,73),(270,74),(275,75),(280,77)):
        p.line((x,y,x+2,y+2,x+1,y+5),153)
        p.line((x+1,y,x+3,y+2),156)
    for x,y in ((262,87),(272,91),(280,92),(275,100)):
        p.line((x,y,x+5,y+2,x+9,y),154)
        p.line((x+2,y,x+5,y+1),157)
    p.line((282,109,279,115,273,120),187)
    p.line((283,112,280,117),146)


def engine_detail(p, pose, m):
    """Boiler bands, copper steam lines and a chased mammoth head."""
    for x in (206,212,218):
        p.line((x,96,x+2,96),168)
        p.line((x,99,x+2,99),162)
        p.line((x,103,x+2,103),159)
    p.line((226,104,231,110,239,114),161)
    p.line((226,108,231,112,236,114),166)
    p.line((224,92,230,85,235,84,241,86),167)
    p.line((230,92,233,89,239,90,241,93),161)
    p.line((230,93,233,90,236,91),165)
    p.line((229,99,233,98,237,101),153)
    if pose:
        p.point((228,111),138)
    # Half-moon louvres and alternating polished rivet heads.
    for j in range(3):
        x,y = 245-j,111+6*j
        p.line((x,y,x+8,y-3,x+11,y-3),160)
        p.line((x+1,y-1,x+7,y-3),168)
        p.point((x+1,y+1),156)
    for x,y in ((230,88),(236,89),(240,97),(249,102),(255,106),(254,120),
                (246,128),(259,118),(268,121),(277,120),(289,121)):
        p.line((x-1,y,x,y+1,x+1,y),150)
        p.point((x,y-1),157)
    p.arc((230,126,244,140),195,311,188)
    p.line((213,138,219,143,225,144,230,141),132)
    p.line((217,140,223,142),137)
    p.line((206,144,212,149,220,150),186)
    # Deep blue shadow below the boiler, picking up the northern sky.
    for x in range(244,286,6):
        p.line((x,144,x+3,144),152)
        p.line((x,145,x+2,145),185)
        p.line((x,148,x+1,148),154)
    for x in (281,289):
        p.line((x,119,x,126),193)
        p.line((x+1,119,x+1,122),203)
    p.line((261,107,261,116),186)
    p.line((266,107,266,116),183)
    p.line((258,114,268,114),154)
    p.line((258,113,262,113),157)
    for x,y in ((264,93),(270,90),(278,87),(287,86)):
        p.line((x,y,x+2,y-2,x+5,y-2),186)
        p.line((x+2,y+1,x+4,y),185)
    # Two-part steel tyres sit outboard of the moving rod. Pick out
    # each counterweight as the crank clears the lower edge.
    for x in (249,277):
        p.arc((x-11,151,x+11,173),196,273,188)
        p.arc((x-10,152,x+10,172),279,327,154)
        p.arc((x-10,152,x+10,172),36,127,185)
        p.arc((x-9,153,x+9,171),32,139,154)
        p.line((x-2,151,x+1,151),189)
        if m in (4,5):
            p.line((x-4,168,x-2,169,x+3,169,x+5,167),164)
    for x in (247,251,255,262,266,270):
        p.point((x,149),156)
    p.line((227,122,230,123,233,122),162)
    p.line((224,116,227,120,230,121),167)


def warden_detail(p, pose, m):
    """Copper dome and lighthouse gallery. Keep the beam slits and
    the closing shutters clear, including the centre of the breastplate.
    """
    for y in (58,61,64):
        n = 6+2*(y-58)
        p.line((240-n,y,240,y+1,240+n,y),141)
        p.line((241-n,y,236,y+1),145)
    for x in range(219,264,4):
        p.line((x,66,x,68),151)
        p.point((x-1,66),158)
    for x in (225,231,237,245,251,257):
        p.line((x,92,x+1,92),151)
        p.line((x,95,x,99),150)
        p.line((x+1,95,x+1,97),155)
    for s in (-1,1):
        u = 241+s*38
        # Each pauldron is a little Fresnel lens in a winged setting.
        p.arc((u-6,96,u+6,108),192,277,158)
        p.arc((u-5,97,u+5,107),12,125,153)
        p.line((u-3,102,u-1,100,u+1,100),147)
        p.line((u,105,u+2,103),144)
        p.point((u-2,101),148)
        for j in range(3):
            x,y = 241+s*(23+2*j),94+4*j
            p.line((x,y,x+4*s,y-5,x+10*s,y-7),151)
            p.line((x+s,y-1,x+4*s,y-4,x+8*s,y-5),155)
        for j in range(4):
            u,v = upper.gauntlet(42,116+j*8,ARM[m])
            x,y = round(237+(5+s*u)*.875),round(115+(v-115)*.875)
            p.line((x-4*s,y,x,y+2,x+7*s,y),150)
            p.line((x-3*s,y+1,x,y+3,x+5*s,y+2),156)
            p.line((x,y+4,x+2*s,y+4),154)
            p.point((x+s,y+2),157)
        p.line((237+s*5,103,237+s*14,112),144)
        p.line((237+s*7,126,237+s*14,119),153)
        for y in (133,139):
            p.line((240,y+3,240+10*s,y,240+15*s,y-4),140)
            p.line((240+s,y+4,240+12*s,y),145)
    if pose < 2:
        for s in (-1,1):
            x = 237+s*(3+pose*5)
            p.line((x,107+pose*5,x+5*s,115,x,123-pose*5),143)
            p.line((x,110+pose*4,x+3*s,115),145)
    else:
        p.line((233,114,237,107,239,111),148)
        p.line((237,114,244,117,239,121),146)


# The last clapper frame lights up exactly on the bank-shot target.
CLAPPER = ((222,114),(232,121),(244,124),(256,121),(266,114),(222,114))
ARM = (-.19,-.08,.06,.22,.38,.51)


def final_boss(stage, t, m):
    image = Image.new('P',(320,200))
    if stage == 5:
        lower.sheet(False)
        u,v = CLAPPER[m]
        lower.tollkeeper(image,(u,v))
        p = ImageDraw.Draw(image)
        for x in (237,252):
            for y in range(14):
                p.line((x-2,y,x+2,y),107)
                p.line((x-1,y,x+1,y),114+y%4)
                p.point((x-1+y%3,y),121)
        if m != 5:
            for r,k in [(8,161),(7,164),(4,165),(2,167)]:
                p.ellipse((u-r,v-r,u+r,v+r),k)
        if t < 2:
            for i in range(6-t*4):
                p.line((237+i,61-i,251-i,61-i),140)
                p.line((237+i,61+i,251-i,61+i),142)
            p.line((239,61,249,61),146+t)
        x,y = 246,69
    elif stage == 6:
        lower.sheet(True)
        lower.amber(image,t,wing=(0,.2,.7,1.3,1.8,2)[m])
        x,y = 240,74
    elif stage == 7:
        upper.engine(image,t,crank=m)
        x,y = 246,114
    else:
        upper.warden(image,angle=ARM[m])
        x,y = 237,115
        p = ImageDraw.Draw(image)
        if t < 2:
            for s in (-1,1):
                u=237+s*(2+t*5)
                p.polygon([(237+s*14,115),(u,102+t*5),(u,128-t*5)],141,144)
                p.line((u,103+t*5,u,127-t*5),156)
            p.line((237,112-t,237,118+t),144+2*t)
    # The concept painters snap each contour to the screen before
    # rasterising it. Add engraving directly on that final pixel grid.
    # Preserve the exact cutout as it sets the compiled blitter's cost.
    air = image.point([255]+[0]*255, mode='L')
    detail = (bell_detail, queen_detail, engine_detail, warden_detail)
    detail[stage-5](ImageDraw.Draw(image), t, m)
    image.paste(0, (0,0,*image.size), air)
    return image,x,y


def layers(group):
    """Compile a body, three attack cels and six independent motion cels.

    All 18 combinations share a pivot and one coverage mask. Every pixel
    belongs to just one layer, so a change of pose cannot leave a hole or
    put a painted piece over a transparent one.
    """
    _,ox,oy = group[0]
    h,w = group[0][0].shape
    grid = np.stack([p for p,_,_ in group]).reshape(3,6,h,w)
    attack = np.any(grid != grid[:1], axis=(0,1))
    motion = np.any(grid != grid[:,:1], axis=(0,1))
    assert not (attack & motion).any(), 'overlapping joints'
    body = grid[0,0].copy()
    body[attack | motion] = 0
    yield body,ox,oy
    for area,poses in ((attack,grid[:,0]),(motion,grid[0])):
        ys,xs = np.nonzero(area)
        x,y = xs.min(),ys.min()
        for pose in poses:
            frame = np.where(area,pose,0)[y:ys.max()+1,x:xs.max()+1]
            assert frame.any()
            yield np.pad(frame,((0,0),(0,-frame.shape[1]%4))),ox-x,oy-y


def frames(stage):
    kinds = {5:(shellfish,bat,fish,cantor), 6:(courier,hornet,porter,press),
             7:(bunting,wagon,signal,coupler), 8:(tender,buoy,echo,pilot)}
    for draw in kinds[stage]:
        if draw in (cantor,press,coupler):
            cells = [draw(t,m) for t in range(3) for m in range(6)]
        else:
            cells = [draw(t) for t in range(3)]
        yield [(np.asarray(c.im),c.ox,c.oy) for c in cells]
    finals = [final_boss(stage,t,m) for t in range(3) for m in range(6)]
    bounds = [image.getbbox() for image,_,_ in finals]
    x0,y0 = min(b[0] for b in bounds),min(b[1] for b in bounds)
    x1,y1 = max(b[2] for b in bounds),max(b[3] for b in bounds)
    rect = (x0,y0,x0+((x1-x0+3)//4)*4,y1)
    yield [(np.asarray(image.crop(rect)),x-x0,y-y0) for image,x,y in finals]
    if stage == 5:
        import shaft
        yield shaft.hardware()
    if stage == 7:
        locks = [coupling(t) for t in range(3)]
        yield [(np.asarray(c.im),c.ox,c.oy) for c in locks]
    if stage == 6:
        seal = Cell(16,16)
        parcel(seal,0,0,7)
        yield [(np.asarray(seal.im),8,8)]


def mask(poses):
    """16 possible cell offsets. Touch the union, hide only the intersection."""
    h,w = poses[0].shape
    n,m = (h+6)//4,(w+30)//16
    touch = np.logical_or.reduce(poses)
    hide = np.logical_and.reduce(poses)
    bits = 1 << np.arange(m)
    result = [n]
    for x in range(0,16,4):
        for y in range(4):
            rows = np.zeros((n,m),bool)
            solid = np.ones((n,m),bool)
            for dx in range(x,x+4):
                block = np.zeros((n*4,m*16),bool)
                block[y:y+h,dx:dx+w] = touch
                rows |= block.reshape(n,4,m,16).any((1,3))
                block[y:y+h,dx:dx+w] = hide
                solid &= block.reshape(n,4,m,16).all((1,3))
            result.extend(np.stack([rows@bits,solid@bits],1).ravel())
    return result


def ammunition(data,ids,stage):
    """Only carry the ammunition fired on this route."""
    for name,(stages,poses) in rounds.SHOTS.items():
        if stage in stages:
            for i,rows in enumerate(poses):
                p = stamp(rows,rounds.INK)
                h,w = p.shape
                yield ids[name]+i,np.pad(p,((0,0),(0,-w%4))),w//2,h//2,0
    # The original mortar is painted alongside the city ground enemies.
    if stage in (5,6):
        name = 'SHELL'
        found = set()
        for sheet in (data/'stage1').glob('sprites*.bin'):
            buf = sheet.read_bytes()
            i = 0
            while buf[i:i+2] != b'\xff\xff':
                key,w,h,ox,oy,_ = struct.unpack_from('<HBBbbH',buf,i)
                if ids[name] <= key < ids[name]+2:
                    pixels = np.frombuffer(buf,np.uint8,count=w*h,offset=i+8).reshape(h,w)
                    found.add(key)
                    yield key,pixels,ox,oy,0
                i += 8+w*h
        assert len(found) == 2, name


def write(out):
    out = Path(out)
    art = (out/'src/art.h').read_text()
    ids = {n:int(v) for n,v in re.findall(r'#define (?:ART|SPR)_(\w+) (\d+)',art)}
    first = ids['SPRITE_COUNT'] + 4
    (out/'src/newart.h').write_text(f"""/* Generated by art/newart.py. Each stage reuses these slots. */
#define SPR_LATE_FOE {first}
#define SPR_LATE_BOSS {first+9}
#define LATE_BOSS_STRIDE 10
#define LATE_ATTACK 1
#define LATE_MOTION 4
#define SPR_LIFT_WEIGHT {first+29}
#define SPR_LIFT_LEFT {first+30}
#define SPR_LIFT_RIGHT {first+31}
#define SPR_LATE_SEAL {first+29}
#define SPR_COUPLING {first+29}
#define NEW_SPRITE_COUNT {first+32}
""")
    for stage in range(5,9):
        folder = out/'data'/f'stage{stage}'
        folder.mkdir(parents=True,exist_ok=True)
        words = []
        pictures = []
        for i,group in enumerate(frames(stage)):
            ix = 0
            if i in (3,4):
                ix = ids['SHARED_SHAPES']+len(words)
                words.extend(mask([p for p,_,_ in group]))
            # The Pilot banks as one solid silhouette. The seven other
            # bosses cover the composite once, then draw sparse inlays.
            layered = len(group) == 18
            key = first + (0,3,6,9,19,29)[i]
            for j,(p,x,y) in enumerate(layers(group) if layered else group):
                pictures.append((key+j,p,x,y,0 if layered and j else ix))
        pictures.extend(ammunition(out/'data',ids,stage))
        sheets = [bytearray()]
        for key,p,x,y,ix in sorted(pictures,key=lambda row:-np.count_nonzero(row[1])):
            h,w = p.shape
            assert w%4 == 0 and w*h+10 <= ids['SHEET_BYTES']
            picture = struct.pack('<HBBbbH',key,w,h,x,y,ix)+p.tobytes()
            if len(sheets[-1])+len(picture)+2 > ids['SHEET_BYTES']:
                sheets.append(bytearray())
            sheets[-1].extend(picture)
        for old in folder.glob('sprites*.bin'):
            old.unlink()
        for i,buf in enumerate(sheets):
            (folder/f'sprites{i}.bin').write_bytes(buf+b'\xff\xff')
        (folder/'shapes.bin').write_bytes(np.array(words,dtype='<u2').tobytes())
        print(f'stage {stage}: {len(pictures)} pictures, {len(sheets)} sheets, {len(words)} mask words')


if __name__ == '__main__':
    write(sys.argv[1] if len(sys.argv)>1 else GAME)
