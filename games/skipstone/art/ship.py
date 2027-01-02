"""The kingfisher. Roll the airframe in ship space, then ink it at VGA size."""
import math
import numpy as np
from pixels import Canvas, FIRST, ball, stamp, steps
from shrine import Cel, INK, I, T, R, G, B

# Roll around the horizontal line through the nozzle and bill. The
# cruising pose shows the deck. A climb rolls edge-on, then shows the belly.
BANKS = (-48, -33, -16, 1, 18, 31, 43, 53, 62)
ORIGIN = (23, 20)
GLASS = FIRST['glass']


def ship(roll):
    """X along the keel, H above it, Z towards the pilot's near wing."""
    sn, cs = math.sin(math.radians(roll)), math.cos(math.radians(roll))
    c = Cel(2*ORIGIN[0], 2*ORIGIN[1])

    def xy(x, y):
        return round(x), ORIGIN[1] + round(y)

    def project(x, h, z=0):
        return xy(x, z*sn - h*cs)

    def wing(side):
        def points(*pairs):
            return [project(x, -.5, side*z) for x,z in pairs]

        # The underside carries a red flash. The far wing is in shade.
        near = side > 0
        base = T if roll >= 0 else R
        shade = 0 if near else 2
        ridge = points((3,16),(10,15),(26,4))
        c.poly(ridge + points((21,3),(8,4),(5,9),(11,10),(5,11)), INK)
        c.poly(points((5,15),(10,14),(24,4),(11,5),(7,8),(14,9),(7,12)), base+4-shade)
        c.poly(points((6,15),(10,14),(22,6),(8,12)), base+6-shade)
        if abs(roll) > 10:
            c.line(points((7,8),(14,7),(19,5)), T+7-shade)
        c.line(points((7,12),(12,11),(19,7)), base+3-shade)
        c.poly(points((4,16),(9,15),(8,12),(6,12)), R+8-shade)
        c.line(points((10,15),(9,12)), I+10-shade)
        c.line(ridge, G+8-shade)
        if abs(roll) > 25:
            c.line(points((10,14),(18,9),(23,5)), I+10-shade)
            c.line(points((8,13),(14,11)), base+8-shade)
            # Aileron hinge and a white chevron at the wingtip. Both fold
            # into the leading edge when we see the wing edge on.
            c.line(points((8,12),(12,10),(15,9)), base+2-shade)
            c.line(points((6,14),(8,13)), R+5-shade)
            c.dot(points((10,13))[0], G+7-shade)
        c.line(points((4,16),(8,15)), I+11-shade)
        if near:
            # The roundel is fixed to the root, so it travels across the hull.
            x,y = project(15,-.5,4.5)
            c.bead(x,y,3,G)
            c.box((x-1,y-1,x+1,y+1), T+4)
            c.line((x,y+2,x+1,y+2), G+4)
            c.dot((x-2,y), G+9)
            c.dot((x+1,y+1), T+2)
            c.dot((x-1,y-1), I+11)
            c.dot((x,y), T+7)

    def crest():
        def points(*pairs):
            return [project(x,h) for x,h in pairs]
        c.poly(points((4,12),(10,11),(23,4),(10,2),(4,7),(8,7)), R+4)
        c.poly(points((5,12),(10,11),(19,6),(9,8)), R+7)
        if cs > .6:
            c.line(points((7,8),(10,7),(14,7)), R+3)
            c.line(points((10,9),(13,8)), R+10)
            c.dot(project(11,8), G+9)
        c.line(points((4,12),(10,11),(22,4)), G+8)
        c.line(points((5,11),(8,10)), I+11)
        c.line(points((6,6),(11,5),(15,5)), R+9)

    wing(-1)
    if roll < 0:
        crest()

    # Colour bands wrap around the fuselage. Each station gives its radius.
    # Rotate the paint, leaving the highlight on the sunward side.
    stations = [(6,3), (11,4), (17,5), (24,5), (31,4), (36,2)]
    for x in range(6,37):
        radius = np.interp(x, *zip(*stations))
        mid = xy(x,0)[1]
        for y in range(-round(radius),round(radius)+1):
            v = y/radius
            latitude = math.degrees(math.asin(max(-1,min(1,v)))) - roll
            light = 7 if v < -.65 else 6 if v < -.15 else 5 if v < .35 else 3 if v < .8 else 1
            band = T if latitude < -12 else I+4 if latitude < 10 else R+2
            c.dot((x,mid+y), band+light)

    # The belly intake is visible in a climb, the paired spines in a dive.
    def flank(*pairs):
        return [xy(x, 4.7*math.sin(math.radians(roll-lat))) for x,lat in pairs]

    if roll < 0:
        # Swept belly scoop with a brass lip and a deep, stepped throat.
        c.poly(flank((10,-86),(18,-99),(27,-92),(22,-72),(14,-70)), R+4)
        c.line(flank((12,-81),(17,-87),(23,-88),(26,-80)), R+7)
        c.line(flank((16,-75),(20,-78),(24,-76)), R+2)
        c.line(flank((21,-72),(24,-69),(27,-61)), G+7)
        c.line(flank((11,-51),(15,-62),(24,-53),(31,-34)), R+3)
        c.line(flank((11,-42),(16,-52),(23,-46),(29,-29)), R+9)
        for x in (18,20,22):
            c.line(flank((x,-50),(x+1,-28)), R+3)
    else:
        crest()
        if roll >= 31:
            c.line(flank((10,24),(16,28),(22,28)), T+3)
            c.line(flank((10,32),(15,39),(20,38)), T+8)
            c.line(flank((13,41),(17,48),(21,43)), T+4)
            c.dot(flank((18,38))[0], I+11)

    # Jet bell, brass collar and a rotating row of cooling slots.
    y = ORIGIN[1]
    c.box((2,y-3,6,y+3), INK)
    c.box((3,y-2,5,y+2), G+5)
    c.line((3,y-1,5,y-1), G+7)
    c.line((3,y-2,5,y-2), G+9)
    c.line((3,y+2,5,y+2), G+3)
    c.line((6,y-2,6,y+2), B+4)
    c.line((5,y-1,5,y+1), G+3)
    c.dot((4,y-1), I+11)
    c.dot((6,y-2), B+6)
    c.dot((6,y+2), B+2)
    c.line((2,y-1,2,y+1), R+9)
    c.dot((2,y), I+11)
    for x in (8,10):
        c.line([project(x,1,3),project(x-1,-1,3)], INK)

    # The gold bill and the raised canopy have different cross sections.
    def profile(*pairs):
        return [xy(x,y) for x,y in pairs]
    c.poly(profile((32,-1),(36,-2),(44,0),(37,2),(32,1)), G+4)
    c.poly(profile((33,-1),(36,-2),(44,0),(33,0)), G+7)
    c.line(profile((36,-2),(44,0)), G+9)
    c.line(profile((37,-1),(39,-1)), G+6)
    c.dot(xy(41,0), G+8)
    c.line(profile((34,0),(40,0)), G+2)
    c.line(profile((32,0),(33,1)), INK)

    def glass(*pairs):
        # At a negative bank the far sill disappears behind the chine.
        return [xy(x,-4*cs + z*(1+.46*sn)) for x,z in pairs]
    c.poly(glass((18,1),(24,-3),(29,-3),(33,-2),(37,1),(32,3),(24,3)), G+6)
    c.poly(glass((20,1),(25,-3),(29,-3),(34,-1),(36,1),(31,2),(24,2)), INK)
    c.poly(glass((22,1),(25,-2),(30,-2),(34,0),(31,1),(25,1)), GLASS+2)
    c.poly(glass((22,1),(25,-2),(29,-2),(27,0)), GLASS+3)
    # Reflected sea under the shaded pilot. Use separate small highlights so
    # even the foreshortened canopy reads as several facets of curved glass.
    c.line(glass((25,1),(29,1),(32,0)), GLASS+1)
    c.line(glass((24,1),(26,0),(28,-2)), GLASS+4)
    c.line(glass((29,0),(30,-1),(31,0)), GLASS+1)
    c.dot(glass((31,0))[0], GLASS+3)
    c.line(glass((26,1),(27,1)), GLASS+2)
    c.line(glass((23,0),(25,-2),(28,-2)), I+11)
    c.line(glass((30,-2),(33,0)), GLASS+4)
    c.line(glass((24,3),(31,3),(35,2)), I+10)
    c.line(glass((22,2),(24,3)), G+5)
    c.line(glass((31,3),(34,2)), G+7)
    c.line(glass((19,1),(24,-3),(29,-3)), G+8)
    c.dot(glass((25,-2))[0], I+11)
    wing(1)
    return c.finish()


def gun(i):
    """Gimballed chin cannon. Its muzzle stays on the horizontal shot line."""
    c = Cel(15, 5)
    x = 14 - (0, 3, 1)[i]
    c.box((6,1,x,3), INK)
    c.line((6,2,x-1,2), B+5)
    c.box((x-2,1,x-1,3), G+5)
    c.dot((x-2,1), G+9)
    c.dot((x-2,3), G+3)
    if i == 1:
        c.dot((x-1,2), I+11)
    c.poly([(0,2),(2,0),(7,0),(9,2),(6,4),(2,4)], INK)
    c.line((2,1,7,1), B+5)
    c.line((1,2,7,2), B+3)
    c.line((2,3,6,3), B+2)
    c.line((5,1,6,1), B+6)
    c.line((7,1,6,2), B+2)
    c.dot((2,2), G+3)
    c.dot((3,2), G+8)
    c.dot((5,2), G+6)
    return np.array(c.p)


def flame(i):
    """The jet, three lengths with two flickers each. It ends at the right border."""
    n=(4.5,7,11)[i//2]+(i&1)*1.4; c=Canvas(14,7); x=14-(c.X+.5); y=abs(c.Y+.5-3.5); k=np.clip(x/n,0,1.2); r=2.9*(1-k**1.5)*(1+.12*np.sin(x*1.5+(i&1)*2)); e=y/np.maximum(r,.01)
    c.put((k<1)&(e<=1),'fire2',steps(e*.66+k*.62,[(.26,15),(.42,13),(.58,11),(.74,9),(.92,7),(9,5)],1.4)); return c.p
def muzzle(i):
    """Flash in front of the gun: a star with a long point, then a ragged ring."""
    if i==0: r=["...c......",".c.bc.....","..baab....","baaaaaabc.","aaaaaaaabc","baaaaaabc.","..baab....",".c.bc.....","...c......"]
    else: r=["..........","...c......",".c.bc.....","..b..b.d..",".b....abcd","..b..b.d..",".c.bc.....","...c......",".........."]
    return stamp(r,dict(a=('fire2',15),b=('fire2',12),c=('fire2',9),d=('fire2',6)))
def pod(i):
    """An escort: a blue eye in a gold shell, whose wing blades turn."""
    c=Canvas(14,14); a=i*np.pi/8
    for k in range(4):
        b=a+k*np.pi/2; u,v=np.cos(b),np.sin(b); q=[(7+u*3.4-v*2.2,7+v*3.4+u*2.2),(7+u*6.8+v,7+v*6.8-u),(7+u*3.4+v*2.2,7+v*3.4-u*2.2)]; c.poly(q,'teal',7 if v<.3 else 4); c.line(q[0][0],q[0][1],q[1][0],q[1][1],'gold',8 if v<.3 else 4)
    ball(c,7,7,4.6,4.6,'gold',[(.25,9),(.5,7),(.75,5),(1,3)]); c.put(c.ellm(7,7,3.2,3.2),'glass',0); ball(c,7,7,2.6,2.6,'glass',[(.32,5),(.55,4),(.8,3),(1,2)]); c.outline(lit=5,dark=1); return c.p
def life():
    """The ship for the status line."""
    return stamp(["...h............","..hcc...........","..icttt.ggg.....",".otttttgGgbg....","oOiiiiiibbbiyy..","oOriiiiiiiiiYYYy",".ootrrrrrrrr....","..iccttt........","..YYy..........."],
      dict(h=('teal',5),c=('crimson',9),i=('ivory',10),t=('teal',6),g=('glass',2),G=('glass',5),b=('glass',3),o=('gold',4),O=('gold',8),r=('crimson',8),y=('gold',5),Y=('gold',8)))
