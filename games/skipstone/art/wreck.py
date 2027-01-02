"""The Kingfisher loses a wingtip and tries to arrest its descent.

Each cel is inked on the VGA grid. The pivot stays on the jet-to-bill
axis at (26,26), including when the crest and outer wing tear away.
"""
from math import cos, radians, sin
from shrine import Cel, INK, I, T, R, G, B
from pixels import FIRST

# Hold the broken wing low. At 21 pixels from the pivot, the bill
# recovers just one pixel between the steepest pose and contact.
PITCH = (0, 7, 13, 18, 17, 16, 15)
ROLL = (12, 26, 40, 53, 60, 65, 63)
BURN_FRAMES = 42
APPROACH = 64
SKID_FRAMES = 6
F = FIRST['fire2']
W = FIRST['glass']


def flight():
    """Bake the decelerating approach, flare and short belly slide.

    Horizontal drag tracks airspeed squared. The wing fails before the
    pilot can level out. Keep some sink speed all the way to the deck.
    The DOS game scales the approach to the height after the engine fire.
    """
    vx = 3.35
    x = px = 0
    for tick in range(-BURN_FRAMES, APPROACH + SKID_FRAMES):
        for _ in range(4):
            if tick < APPROACH:
                drag = 0.0059 if tick < 0 else 0.0015
                vx -= drag * vx * vx / 4
            else:
                vx = max(0, vx - 0.105 / 4)
            x += vx / 4
        tx = round(x * 16)
        if tick < 0:
            height, pose = 0, 0
        elif tick < APPROACH:
            # Sink builds smoothly, easing only from 1.36 to 1.25
            # times the mean rate over the last fifth of the descent.
            u = (tick + 1) / APPROACH
            height = round(255 * (1 - u*u * (1.75 - 0.75*u)))
            pose = sum(tick >= at for at in (4, 10, 19, 39, 49, 58))
        else:
            # The damaged wing digs in. Hold this attitude through the scrape.
            height, pose = 0, 6
        yield tx - px, height, pose
        px = tx
    assert px <= 240 * 16, 'update the projected travel bound in hit_player'


def flight_table():
    steps = list(flight())
    sockets = [(-round(21*cos(radians(a))), -round(21*sin(radians(a)))) for a in PITCH]
    def rows(data):
        return ',\n'.join('    ' + ', '.join('{' + ','.join(map(str, row)) + '}'
                         for row in data[i:i+6]) for i in range(0, len(data), 6))
    return ('#ifdef SKIP_WRECK_TABLES\n'
            f'#define BURN_FRAMES {BURN_FRAMES}\n'
            f'#define APPROACH_STEPS {APPROACH}\n'
            f'#define SKID_FRAMES {SKID_FRAMES}\n'
            'static const int8_t exhaust[][2] = {\n' + rows(sockets) + '\n};\n'
            'static const uint8_t glide[][3] = {\n' + rows(steps) + '\n};\n'
            '#endif\n')


def hull(i):
    c = Cel(52, 52)
    angle = radians(PITCH[i])
    bank = radians(ROLL[i])
    dx, dy = cos(angle), sin(angle)
    wing, fin = sin(bank), cos(bank)

    def xy(x, y):
        return 26 + round(x*dx - y*dy), 26 + round(x*dy + y*dx)

    def path(*points):
        return [xy(x, y) for x, y in points]

    def foil(side, *points):
        return [xy(x, .5 + side*z*wing) for x, z in points]

    # The far wing rolls into view behind the red crest. Its scorched
    # trailing edge loses its wingtip first, then a short length of spar.
    if i < 3:
        c.poly(foil(-1, (-20,16),(-13,15),(3,4),(-11,3),(-17,9),(-12,10)), T+3)
        c.line(foil(-1, (-19,16),(-13,15),(1,5)), G+6)
        c.line(foil(-1, (-18,15),(-14,14)), R+6)
    else:
        c.poly(foil(-1, (-14,11),(-11,10),(-12,12),(1,4),(-10,3)), B+2)
        c.line(foil(-1, (-12,12),(1,4)), G+5)

    # Keel, armour stripe and brass bill. Solid colour blocks under the
    # pinstripes prevent gaps where the pitch is close to 45 degrees.
    c.poly(path((-17,-3),(-6,-5),(3,-5),(11,-3),(14,-1),
                (14,2),(4,5),(-8,5),(-17,3)), R+3)
    c.poly(path((-16,0),(7,-2),(14,0),(10,3),(4,4),(-11,4)), R+6)
    c.poly(path((-16,-1),(8,-2),(13,1),(4,3),(-12,2)), I+8)
    c.poly(path((-17,-3),(-6,-5),(4,-4),(11,-2),(7,0),(-6,1),(-17,2)), T+5)
    c.line(path((-16,-3),(-8,-4),(-3,-4)), T+8)
    c.line(path((-16,1),(-5,0),(7,0)), T+2)
    c.line(path((-13,2),(5,2)), I+11)
    c.line(path((-9,3),(-3,4),(7,3)), R+8)
    c.poly(path((9,-1),(13,-2),(21,0),(14,2),(10,2)), G+4)
    c.poly(path((10,-1),(13,-2),(21,0),(12,0)), G+7)
    c.line(path((13,-2),(21,0)), G+9)
    c.line(path((11,0),(17,0)), G+2)
    c.dot(xy(17,-1), I+11)

    # The canopy keeps its cool reflections as the fire spreads. The
    # step in the brass coaming catches a hot reflection from the breach.
    roof = round(-5*fin) - 2
    c.poly(path((-5,-3),(1,roof),(6,roof),(11,-5),(14,-2),
                (9,0),(1,0)), G+6)
    c.poly(path((-3,-3),(2,roof+1),(6,roof+1),(10,-4),(12,-2),
                (9,-1),(1,-1)), INK)
    c.poly(path((-1,-3),(2,roof+1),(6,roof+1),(10,-3),(7,-2),(2,-2)), W+2)
    c.poly(path((0,-3),(2,roof+1),(5,roof+1),(2,-2)), W+3)
    c.line(path((1,-3),(4,roof+1)), W+4)
    c.line(path((-1,-4),(2,roof+1),(4,roof+1)), I+11)
    c.line(path((7,roof+2),(10,-3)), W+4)
    c.dot(xy(8,-3), W+3)
    c.line(path((0,0),(7,0),(11,-1)), I+10)
    c.line(path((-4,-3),(1,roof),(6,roof)), G+8 if i < 3 else F+9)

    # Brass nozzle. The centre of its mouth is also the flame anchor.
    c.poly(path((-21,-3),(-17,-3),(-17,3),(-21,3)), G+3)
    c.line(path((-20,-2),(-20,1)), G+7)
    c.line(path((-20,-2),(-18,-2)), G+9)
    c.line(path((-17,-2),(-17,2)), B+4)
    c.line(path((-21,-1),(-21,1)), F+10)
    c.dot(xy(-21,0), I+11)
    c.dot(xy(-19,-1), I+10)

    # The dorsal sail tears back to its rivets in two bites.
    if i <= 2:
        tip = -round(12*fin)
        crest = [(-19,tip),(-13,tip+1)] if i < 2 else [
            (-13,tip+4),(-10,tip+4),(-10,tip+2)]
        c.poly(path(*crest,(0,-4),(-11,-2),(-18,-5),(-14,-6)), R+4)
        c.line(path(*crest,(0,-4)), G+8)
        c.line(path((-12,tip+2),(-5,-5)), R+8)
        c.line(path((-16,-5),(-11,-4),(-7,-4)), R+9)
        c.dot(xy(-10,-6), G+9)
    else:
        c.poly(path((-14,-4),(-11,-6),(-9,-5),(-8,-7),(-2,-4)), B+2)
        c.line(path((-9,-5),(-8,-7),(-5,-5)), F+8)

    # The chin gun stays on its mount, then snaps at the brass collar.
    if i < 4:
        c.poly(path((1,4),(3,2),(9,2),(10,4),(8,6),(3,6)), INK)
        c.line(path((2,4),(14,4)), B+5)
        c.line(path((3,3),(7,3)), B+6)
        c.line(path((13,3),(13,5)), G+6)
        c.dot(xy(13,3), I+11)
        c.dot(xy(4,4), G+8)
    else:
        c.line(path((2,4),(8,4)), B+3)
        c.dot(xy(7,4), F+9)

    # Near wing, broken spar and the gold roundel of the flight sprite.
    if i < 3:
        c.poly(foil(1,(-20,16),(-13,15),(3,4),(-10,3),(-16,9),(-10,10)), T+3)
        c.poly(foil(1,(-17,15),(-13,14),(0,5),(-14,11)), T+6)
        c.line(foil(1,(-15,8),(-9,7),(-4,5)), T+7)
        c.line(foil(1,(-17,14),(-10,11)), T+2)
        c.line(foil(1,(-19,15),(-14,14)), R+7)
        c.line(foil(1,(-20,16),(-13,15),(3,4)), G+8)
        c.line(foil(1,(-12,14),(-5,9),(0,5)), I+10)
    else:
        c.poly(foil(1,(-13,6),(-10,6),(-12,10),(-9,9),(-9,12),(3,4),(-5,3)), T+3)
        c.line(foil(1,(-9,12),(3,4)), G+7)
        c.line(foil(1,(-8,11),(-3,8)), I+10)
        c.line(foil(1,(-7,9),(-1,5)), T+7)
        c.line(foil(1,(-11,9),(-8,8),(-8,10)), F+8)
    x,y = xy(-8,.5 + 4.5*wing)
    c.bead(x,y,3,G)
    c.box((x-1,y-1,x+1,y+1), T+4)
    c.dot((x-1,y-1), I+11)
    c.dot((x,y), T+7)

    # A red-hot rib and a curling strip of torn plate at the wing root.
    if i >= 2:
        c.poly(path((-17,-3),(-13,-3),(-9,-1),(-12,1),(-15,2)), B+1)
        c.line(path((-17,-2),(-14,-2),(-10,0)), F+6)
        c.line(path((-16,-1),(-14,-1),(-12,0)), F+11)
        c.dot(xy(-15,-1), I+11)
        c.poly(path((-12,-4),(-8,-3),(-6,-4),(-3,-1),(-6,0),(-12,-1)), F+1)
        c.line(path((-13,-4),(-10,-2),(-6,-2)), F+7)
        c.line(path((-11,-2),(-9,-3),(-6,-2)), F+12)
        c.dot(xy(-9,-2), F+15)
        c.line(path((-5,-4),(-3,-1),(-4,0)), B+4)
    if i >= 4:
        c.poly(path((-13,-2),(-4,-2),(-1,1),(-6,2),(-9,1),(-13,2)), F+4)
        c.line(path((-14,0),(-11,1),(-7,-1),(-4,0)), F+10, 2)
        c.line(path((-10,0),(-7,-1)), F+15)
        c.dot(xy(-2,1), F+9)
    return c.finish()
