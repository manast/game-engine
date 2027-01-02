"""Arcade pitch plates for the last two crossings. All edges are native pixels."""
import math
from random import Random

from PIL import ImageDraw

from cabinet import frame, water, play, HERE
from actors import Grid, mount, put


def arc_painter(im, geometry=None):
    p = Grid(im,geometry) if geometry else ImageDraw.Draw(im)

    def disc(x,y,r,ink):
        p.ellipse((x-r,y-r,x+r,y+r), ink)

    def rings(x,y,r,*inks):
        for j,c in enumerate(inks):
            disc(x,y,r-j,c)

    def poly(ink,*coords):
        p.polygon(coords,ink)

    def line(ink,*coords):
        p.line(coords,ink)

    def box(ink,*coords):
        p.rectangle(coords,ink)

    return p,disc,rings,poly,line,box


def north(im):
    p,disc,rings,poly,line,box = arc_painter(im)
    rng = Random(707)
    for x in range(320):
        edge = int(33+13*math.cos((x-20)/35)+7*math.sin(x/22))
        width = 39 + rng.randrange(17)
        fade = 1+.17*math.sin(x/12)+.12*math.sin(x/3)+.03*rng.randrange(5)
        for y in range(124):
            val = 1+.17*y+8*math.exp(-((y-69)/15)**2)
            if 0 <= edge-y <= width:
                val += (21 * fade)*((width+y-edge)/width)**2
            val += .48*((x+y)&1)
            p.point((x,y),min(40,int(val)))
    for _ in range(125):
        x,y = rng.randrange(320),rng.randrange(62)
        p.point((x,y),rng.randrange(20,40))
    for x,y in [(17,19),(96,35),(189,18),(273,32)]:
        line(29,x-2,y,x+2,y)
        line(29,x,y-2,x,y+2)
        p.point((x,y),40)
    # Fractured, layered glaciers.
    for x,y,w in [(28,51,52),(89,73,43),(186,52,61),(277,58,66),
                  (11,77,44),(125,40,58),(224,66,45),(311,41,49)]:
        poly(45,x-w,y+50,x-10,y+8,x,y,x+8,y+12,x+w,y+50,x+w,124,x-w,124)
        poly(51,x-w,y+50,x-10,y+8,x,y,x-13,y+30,x-17,y+28,x-34,y+48)
        poly(43,x,y,x+12,y+16,x+37,y+43,x+18,y+34,x+14,y+35,x+5,y+21)
        poly(55,x,y,x-3,y+11,x-7,y+13,x-8,y+17,x-11,y+15,x-22,y+21,x-11,y+9)
        poly(49,x,y,x+9,y+13,x+16,y+19,x+9,y+15,x+5,y+16,x+4,y+11)
        line(56,x-w+5,y+45,x-13,y+11,x-5,y+4,x,y)
        for _ in range(16):
            u,v = rng.randrange(-18,10),rng.randrange(19,38)
            line(rng.choice((46,47,50)),x+u,y+v,x+u-3,y+v+5)
    for x in range(0,320,3):
        h = rng.randrange(7,15)+int(12*math.sin(x/36)**2)
        poly(63,x-4,124,x,124-h,x+4,124)
    # The signal bridge hangs behind the action.
    for x in range(-10,335,48):
        for t in (0,1):
            line(60,x+t,123,x+47+t,99)
            line(60,x+47+t,123,x+t,99)
        box(59,x-3,99,x+3,123)
        box(61,x-2,99,x,122)
        box(59,x-5,118,x+5,123)
        line(66,x-5,118,x+5,118)
        line(62,x,91,x,95)
        line(64,x,91,x+48,91)
    for y,c in enumerate((70,63,59,61,60,58)):
        line(c,0,94+y,319,94+y)
    for x in range(0,320,6):
        p.point((x,96),67)
    for x in (24,169,300):
        box(60,x-1,77,x,94)
        box(58,x-2,76,x+1,82)
        box(39,x-1,77,x,78)


def brass(p,x,y):
    p.rectangle((x,y,x+2,y+2),150)
    p.line((x,y,x+1,y),157)
    p.point((x,y+1),154)


def engine(im, pose=2, crank=None):
    p,disc,rings,poly,line,box = arc_painter(im,((249,175),.84))
    # Smokestack with a backdraft.
    poly(184,263,85,265,76,281,73,299,65,317,68,295,75,280,80,267,84)
    for x,y,r in [(305,66,6),(298,69,5),(288,66,6),(283,71,6),
                  (275,71,6),(278,75,5),(271,74,6),(267,78,4)]:
        if crank is not None:
            phase = crank*math.pi/3 - (x-267)*.15
            x += round(2*math.cos(phase))
            y += round(3*math.sin(phase))
        disc(x,y,r,184)
        disc(x-1,y-1,r-2,185)
        p.arc((x-r,y-r,x+r,y+r),193,311,187)
        p.arc((x-r+2,y-r+2,x+r-2,y+r-2),-12,96,162)
        line(186,x-2,y-1,x,y-3,x+2,y-3)
    line(166,266,80,270,77,276,77,281,74)
    line(154,265,80,268,78)
    for x,y in [(264,70),(282,82),(305,76),(300,56),(313,61),(291,78),(316,67)]:
        line(185,x,y,x+2,y-1)
        p.point((x,y),165)
    poly(183,257,81,275,81,271,89,270,112,261,112,261,89)
    box(185,262,87,269,109)
    line(187,263,87,263,109)
    for y in [81,85,99]:
        box(150,257,y,274,y+3)
        line(156,258,y+1,273,y+1)
        line(153,260,y+2,272,y+2)
    # Cab gutter and rear windows.
    box(183,280,99,305,147)
    box(162,283,102,303,145)
    for x in [285,295]:
        box(159,x-1,103,x+7,120)
        box(195,x,104,x+6,117)
        box(199,x+1,106,x+5,117)
        box(202,x+2,112,x+4,117)
        line(162,x,108,x+6,108)
    poly(183,275,102,282,95,303,95,310,102)
    line(156,278,100,283,96,303,96,307,100)
    line(164,281,100,304,100)
    # Chassis, boiler, gilt piping and side badge.
    box(183,216,114,311,154)
    for y,c in [(107,159),(108,167),(110,165),(113,164),(118,163),
                (123,162),(129,161),(133,162),(137,159),(139,154),(140,151)]:
        box(c,243,y,281,141)
    for x in [258,262,275]:
        box(150,x,107,x+3,139)
        line(156,x+1,109,x+1,115)
        line(154,x+1,116,x+1,135)
    for y in [125,143,147]:
        line(156,238,y,306,y)
        line(152,238,y+1,307,y+1)
    for x in range(221,305,8):
        brass(p,x,149)
    rings(293,132,11,183,154,156,151,159,162)
    line(157,289,128,296,128,292,135)
    line(155,290,129,296,129,293,135)
    # Split-rim drivers with eccentric crank.
    for x,r in [(222,10),(249,15),(282,15),(306,8)]:
        y = 175-r
        rings(x,y,r,183,186,184,152,159)
        for i in range(8):
            a = math.pi*i/4 + ((2-pose)*math.pi/12 if crank is None else -crank*math.pi/3)
            line(163,x,y,x+round((r-4)*math.cos(a)),y+round((r-4)*math.sin(a)))
        for dy in (1,2):
            p.arc((x-r+dy,y-r+dy,x+r-dy,y+r-dy),200,308,188-dy)
        p.arc((x-r+3,y-r+3,x+r-3,y+r-3),35,142,155)
        p.arc((x-r+4,y-r+4,x+r-4,y+r-4),193,320,165)
        rings(x,y,5,183,154,151,186,184)
        line(188,x-1,y-1,x+1,y-2)
    for x in (231,265,299):
        poly(0,x-2,168,x,159,x+1,158,x+2,169)
    if crank is None:
        dx,dy = [(4,9),(-3,6),(0,0)][pose]
    else:
        dx,dy = round(7*math.cos(crank*math.pi/3)), -round(7*math.sin(crank*math.pi/3))
    for j,c in enumerate((183,188,186,184,183)):
        line(c,222,162+j,245+dx,156+dy+j,283+dx,156+dy+j,307,165+j)
    for x in (245,283):
        rings(x+dx,158+dy,4,183,154,155,185,183)
    # Mammoth head. Far tusk first, then the segmented barrel of the trunk.
    poly(183,237,135,222,151,202,147,193,132,195,123,201,133,216,139,227,126)
    poly(131,235,135,221,148,204,145,196,134,196,128,201,135,218,141,228,129)
    line(134,196,129,202,137,216,141)
    poly(183,241,86,254,110,239,134,217,129,213,110,192,109,192,90,221,92,226,84)
    poly(163,219,94,229,85,241,88,249,110,239,130,220,126,214,106,192,106,192,93)
    poly(165,193,94,219,94,227,87,224,97,192,99)
    box(160,194,103,214,107)
    for x in [193,198,205,212]:
        line(151,x,92,x+1,108)
        line(156,x+1,93,x+1,97)
        line(154,x+1,98,x+1,106)
    box(183,187,90,194,110)
    box(154,188,91,192,108)
    box(156,188,92,192,95)
    box(183,187,95,189,106)
    line(201,188,97,188,104)
    for x in (267,271):
        line(159,x,119,x,130)
        line(165,x+1,120,x+1,125)
    for x in (237,267,296):
        box(183,x,146,x+4,149)
        line(187,x,146,x+4,146)
        line(185,x+1,147,x+1,149)
    # Temple plate, brow and lit eye.
    poly(183,213,96,218,82,230,76,247,80,254,94,246,113,235,124,224,114)
    poly(164,215,95,220,83,231,78,245,81,252,95,235,121,227,113)
    poly(166,217,92,221,84,232,79,244,82,229,83,224,87)
    poly(162,222,91,234,84,242,87,247,101,237,116,227,109)
    line(156,215,94,220,84,230,78,245,81)
    line(153,219,96,225,89,247,95)
    poly(159,216,97,237,97,228,110,221,106)
    rings(225,102,5,150,194,198,202,205)
    if pose < 2:
        poly(161,218,98,231,96,229,104-3*pose,219,101-2*pose)
        line(154,219,101-2*pose,230,104-3*pose)
    line(156,215,93,222,93,235,99)
    line(151,215,94,221,94,235,100)
    # Swept ear, three articulated louvres.
    poly(183,235,101,239,91,249,84,264,88,261,110,253,125,240,119)
    poly(153,237,101,240,92,250,86,262,89,259,109,252,123,241,118)
    poly(161,239,102,241,94,251,88,260,90,257,109,251,120,243,116)
    for j in range(3):
        x,y = 243-j,97+j*7
        poly(164,x,y,258-j,y-5,255-j,y-1,x+1,y+4)
        line(166,x,y,257-j,y-5)
    line(157,237,101,240,92,250,86,261,89)
    for x,y in [(250,89),(242,95),(241,108),(249,116),(232,82),(218,111)]:
        brass(p,x,y)
    # Riveted tusk socket and the highlight following its outer curve.
    rings(235,125,10,183,155,152,150,186,184)
    poly(183,239,124,237,137,226,143,211,141,201,133,198,122,
         202,114,204,125,212,131,222,131,232,120)
    poly(133,237,125,235,136,225,141,211,139,202,131,200,122,
         202,118,204,127,211,133,223,133,232,122)
    poly(136,233,123,235,126,228,135,218,137,210,135,203,129,211,133,223,133)
    line(137,201,118,204,127,211,133,222,133,232,122)
    line(131,204,132,211,138,225,140,234,136)
    line(158,229,123,236,129)
    line(168,222,87,227,83,234,81)
    line(156,221,111,225,116,230,117)
    line(164,224,110,231,113,235,109)
    line(157,243,108,253,103)
    line(158,223,100,226,100)
    line(158,249,88,254,88)
    line(156,257,82,265,82)
    line(188,241,156,259,156)


def express():
    im = frame(7)
    north(im)
    water(im,7)
    mount(im,engine)
    for x in (120,162):
        put(im,'HARPOON',x,113)
    play(im,7)
    im.save(HERE/'express.png')


def black_noon(im):
    p,disc,rings,poly,line,box = arc_painter(im)
    rng = Random(880)
    for x in range(320):
        for y in range(124):
            d = math.hypot(x-154,y-57)
            a = math.atan2(y-57,x-154)
            rays = 2*math.cos(9*a)+math.sin(21*a)+.5*math.sin(56*a)
            brightness = 4+y*.21+19*math.exp(-max(0,d-24)/(10+rays))
            p.point((x,y),min(40,int(brightness+.48*((x+y)&1))))
    for _ in range(28):
        x,y = rng.randrange(320),rng.randrange(25,118)
        w = rng.randrange(12,65)
        k = im.getpixel((x,y))
        line(max(1,k-4),x,y,x+w,y)
        line(min(40,k+2),x+6,y+1,x+w//2,y+1)
    rings(154,57,25,34,38,40,40,6,3)
    disc(153,56,21,2)
    p.arc((131,34,176,79),6,82,40)
    for x,y,r in [(129,61,4),(166,77,6),(170,74,2)]:
        line(38,x-2*r,y,x+2*r,y)
        line(38,x,y-r,x,y+r)
        disc(x,y,1,40)
    # A distant, right-side-up shore, still swallowed by the eclipse.
    for x in range(-4,320,8):
        y = rng.randrange(104,121)
        box(44,x,y,x+10,123)
        poly(45,x-1,y,x+4,y-6,x+11,y)
        for u in (x+2,x+6):
            line(51,u,y+3,u,y+5)
    for x in range(320):
        y = int(117 + 3*math.sin(x/17)+2*math.cos(x/37))
        line(61,x,y,x,123)
    # The familiar onion domes, watch towers and lit quays hang overhead.
    for x in range(-4,327,8):
        y = rng.randrange(10,30)
        if 110 < x < 180:
            y -= 10
        box(45,x,0,x+10,y)
        poly(42,x-1,y,x+4,y+7,x+11,y)
        for u in (x+2,x+6):
            line(50,u,y-3,u,y-5)
    for x,y,r in [(15,34,7),(41,28,5),(100,20,6),(188,28,5),(248,19,6),
                  (277,30,6),(309,47,10)]:
        box(59,x-r,0,x+r,y)
        box(62,x-r,0,x-2,y)
        box(65,x-r,0,x-r+1,y)
        poly(58,x-r-3,y,x+r+3,y,x,y+3*r)
        poly(63,x,y,x+r+2,y,x,y+3*r)
        line(67,x,y+2*r,x,y+4*r)
        box(60,x-r-2,y-2,x+r+2,y)
        line(70,x-r-2,y,x+r+2,y)
        for u in [x-3,x+1]:
            line(25,u,y-10,u,y-6)
    for x,y,r in [(71,21,17),(213,17,13)]:
        box(59,x-r,0,x+r,y)
        p.pieslice((x-r-2,y-r,x+r+2,y+r),0,180,60)
        for dx in [-14,-9,-5,0,6,11,15]:
            if abs(dx)<r:
                p.arc((x-abs(dx)-1,y-r,x+abs(dx)+1,y+r),0,180,63)
        for u in range(x-r+2,x+r,5):
            box(57,u,y-10,u+2,y-3)
            line(28,u+2,y-9,u+2,y-5)
        line(67,x-r-3,y,x+r+3,y)
        line(60,x,y+r,x,y+r+9)
        disc(x,y+r+5,1,69)
    for x in range(0,320,16):
        box(57,x,0,x+16,3)
        p.arc((x,1,x+16,17),180,360,68)


def gauntlet(x, y, angle):
    """Rotate brass plates and their glints together about the shoulder."""
    c,s = math.cos(angle),math.sin(angle)
    return 44+(x-44)*c+(y-100)*s, 100+(y-100)*c-(x-44)*s


def warden(im, angle=0):
    p,disc,rings,poly,line,box = arc_painter(im,((237,115),.875))
    # Corslet receding into the waves.
    poly(127,212,90,272,91,269,126,259,155,227,155,217,129)
    for off in (0,10,20,30):
        y = 110+off
        poly(139,218,y-6,265,y-6,259,y+9,243,y+16,224,y+10)
        poly(142,220,y-3,260,y-3,258,y+6,242,y+13,226,y+8)
        line(145,223,y+2,242,y+11,257,y+5)
        line(154,223,y+5,242,y+14,259,y+7)
    for side in (-1,1):
        def arm(coords):
            result = []
            for x,y in zip(coords[::2],coords[1::2]):
                if movable:
                    x,y = gauntlet(x,y,angle)
                result.extend((242+side*x,y))
            return result

        def fac(k,*coords):
            poly(k,*arm(coords))

        def rim(k,*coords):
            line(k,*arm(coords))

        movable = True
        # Separate arms with water between torso and gauntlets.
        fac(127,36,89,49,95,52,118,48,140,38,146,34,132,39,114,31,104)
        fac(142,36,95,47,100,49,116,42,128,40,115)
        for y in (113,121,129,137):
            fac(139,37,y,44,y+2,52,y-2,49,y+7,42,y+9,34,y+6)
            fac(152,37,y,43,y+2,52,y-2,50,y+5,43,y+7,35,y+4)
            fac(155,43,y+2,50,y,47,y+4,43,y+5)
            rim(156,37,y,44,y+2,51,y-2)
        movable = False
        # Winged brass shoulders curled around a verdigris inset.
        fac(127,14,92,28,78,40,76,51,70,50,84,59,94,58,108,
            46,114,30,109,23,119,14,116)
        fac(151,16,92,29,79,41,77,49,73,48,85,56,94,56,106,
            46,112,30,107,23,117,16,114)
        fac(154,17,94,29,80,40,78,48,75,47,85,54,93,42,90,29,100,24,112,18,114)
        fac(156,21,91,29,81,39,79,48,74,40,83,30,87)
        fac(152,24,93,34,89,41,81,40,87,32,93,28,101)
        rim(158,21,89,29,80,41,77,49,73)
        rim(157,30,100,42,90,54,94)
        rim(153,32,106,45,110,56,105)
        u = 242+side*44
        rings(u,100,9,149,154,156,151,140,143,145)
        line(147,u-2,98,u+1,97)
        for t in (28,34,40):
            brass(p,242+side*t-1,86-(t-28)//2)
    # Fresnel lantern, tiered copper cap and finial.
    box(127,219,57,263,99)
    box(150,221,61,261,98)
    for j,k in enumerate([150,155,152,149,143,144,141,139]):
        line(k,214,92+j,267,92+j)
    for x in (222,233,248,258):
        box(127,x-2,61,x+2,91)
        box(153,x-1,61,x+1,90)
        line(156,x-1,64,x-1,87)
    for x,w in [(223,8),(235,11),(250,6)]:
        box(193,x,63,x+w,90)
        box(197,x+1,65,x+w-1,88)
        box(200,x+2,67,x+w-2,86)
        box(202,x+2,72,x+w-2,81)
        line(206,x+3,75,x+w-2,75)
    for y in (68,84):
        line(151,219,y,263,y)
    poly(127,211,61,221,52,233,48,240,37,248,48,259,51,271,61)
    poly(141,214,60,223,53,234,49,240,40,247,49,258,52,268,60)
    poly(144,219,58,233,50,240,44,236,54,229,58)
    for x in (220,230,240,251,264):
        line(152,240,44,x,59)
        line(155,240,45,x-1,58)
    for y,k in enumerate((149,156,154,151,149)):
        line(k,212,58+y,269,58+y)
    line(154,240,31,240,47)
    rings(240,39,4,149,154,156,153)
    p.point((239,37),158)
    # A slitted flame inside the lantern, copper cowl over the brow.
    poly(150,218,63,240,74,264,63,264,67,240,78,218,67)
    line(155,218,63,240,74,264,63)
    poly(160,236,76,241,72,246,76,241,84)
    line(202,240,76,241,80,242,76)
    for u in (225,251):
        box(196,u,73,u+5,82)
        box(201,u+1,74,u+4,80)
        line(206,u+2,74,u+2,79)
    line(203,213,76,227,76)
    line(203,253,76,266,76)
    line(158,221,90,258,90)
    for j in (0,1,2):
        y = 131 + 7*j
        line(154,224,y,241,y+7,258,y-1)
        line(140,224,y+1,241,y+8,258,y)
    for x in (218,259):
        box(151,x,99,x+3,111)
        line(156,x+1,101,x+1,107)
        rings(x+2,112,3,150,155,153,158)
    # A prism in the breastplate, four distinct bevels and a white core.
    for r,k in [(22,139),(20,154),(18,151),(16,140),(14,145)]:
        poly(k,237,115-r,237+r,115,237,115+r,237-r,115)
    poly(142,237,102,237,128,224,115)
    poly(147,237,102,237,115,224,115)
    poly(143,249,115,237,127,237,115)
    poly(148,237,106,242,115,237,124,232,115)
    line(158,217,115,237,95,247,105)
    poly(146,237,103,236,111,225,115)
    poly(144,237,122,246,117,237,127)
    line(145,237,121,227,115,236,107)
    line(148,246,108,246,114)
    line(148,243,111,249,111)
    line(148,229,118,232,118)
    line(147,227,114,234,107)
    line(155,219,116,237,133,250,121)
    for x in (212,262):
        for y in (92,96):
            brass(p,x,y)
    # One row of foam, transparent in the troughs.
    rng = Random(998)
    for x,y in [(200,145),(224,151),(244,153),(277,145)]:
        for i in range(-8,9):
            v = y + int(3*math.sin(i*.27)) + rng.randrange(-2,2)
            line(139,x+i,v,x+i,v+4)
            line(142,x+i,v,x+i,v+2)
            line(144,x+i,v-1,x+i,v)
            p.point((x+i,v-2),rng.choice((144,145,146)))
        for _ in range(9):
            u,v = x+rng.randrange(-13,15),y+rng.randrange(-6,7)
            line(rng.randrange(141,147),u,v,u+rng.randrange(1,6),v)
        line(145,x-8,y+5,x+1,y+5)


def last_light():
    im = frame(8)
    black_noon(im)
    water(im,8)
    mount(im,warden)
    put(im,'SKIMMER',155,128)
    put(im,'ORB',104,60)
    play(im,8)
    im.save(HERE/'warden.png')


if __name__ == '__main__':
    express()
    last_light()
