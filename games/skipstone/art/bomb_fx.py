"""A magnetic pinch, white discharge and expanding ion corona for Skipstone.

The blank areas are transparent. All cels use the point of detonation as
their centre, including the broken arcs after the core has burnt out.
"""
import numpy as np
from pixels import Canvas, stamp

_LIGHT = dict(b=('blue', 2), c=('blue', 4), a=('teal', 7), t=('teal', 5),
              i=('blue', 6), w=('blue', 7))


def shock():
    """Seamless pressure wave. The two rims curl in opposite directions."""
    p = stamp((
        '......b..........b..............',
        '.....bcib.......ci.........ct...',
        '...b.ciaac...b..caib......bc....',
        '.bctcbciwicb....bciac....bc...bc',
        'bcccaaciwwiaacb..ciwib.bca...bci',
        'aaiiwwwwwwwiaccaaiwwaaccib..bcai',
        'ciwwwwwwwwwwwwiiiiwwwwwiabccaaiw',
        'wwwiiwwwwwwwwwwwwwwwwwwwwwiiwwww',
        'iiiiwwwwwwwwwwwwwwwwwwwwwwwwwwii',
        'wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww',
        'wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww',
    ), _LIGHT)
    return np.vstack((p, p[-2::-1, ::-1]))


# Each row runs from the centre to the right, top row goes through
# the horizontal axis. A dot cuts a hole through to the scenery.
_LENS = (
    ('wwwiccb...c', 'wwi', 'wic', 'i', 'c', '.', 'a'),
    ('wwwwwwwiiiiiiicccacc', 'wwwwwwiiaacb', 'wwwwwicb', 'wwwwia',
     'wwwic', 'wwia', 'wic', 'ii', 'i', 'c', 'c', 'b', '.', 'i'),
    ('wwwiiicb...caccciccc', 'wwwwic', 'wwwia', 'wwic',
     'wic', 'ia', 'c', '.', 'c'),
    ('wwic....a', 'wi', 'i', 'c'),
    ('i',),
)

# Slivers of the charged shell. Wind them round the axis as they split
# away. Skip opposite pairs at the rim to break up the final afterimage.
_ARCS = (
    ((-6, -2, -4, -5, -1, -6),),
    ((-9, -1, -8, -5, -5, -8),),
    ((-13, -2, -11, -7, -6, -11, -3, -11), (4, -12, 8, -10, 10, -8)),
    ((-17, -4, -14, -9, -11, -10), (6, -15, 11, -13)),
    ((-19, -6, -17, -8), (13, -14, 14, -13)),
)

# Hand placed branches in the top half, repeated with a half-turn.
_BOLTS = (
    ((-2, -2, -3, -3), (2, -2, 4, -4)),
    ((-4, -3, -6, -6, -8, -6, -11, -9),
     (3, -3, 6, -5, 5, -6, 9, -11), (4, -1, 9, -3, 13, -3)),
    ((-5, -4, -9, -7, -11, -6, -15, -11),
     (6, -5, 10, -9, 9, -11, 12, -16),
     (8, -1, 13, -4, 16, -3, 21, -6)),
    ((-14, -10, -16, -10, -20, -14),
     (12, -14, 15, -18), (18, -5, 20, -7, 24, -8)),
    ((-22, -15, -23, -16), (16, -19, 17, -20)),
)


def core(i):
    c = Canvas(51, 41)
    for d in (-1, 1):
        for strokes, inks in ((_ARCS, 'ctaca'), (_BOLTS, 'ciwwi')):
            for path in strokes[i]:
                pts = [(25+d*x, 20+d*y) for x, y in zip(path[::2], path[1::2])]
                hue, v = _LIGHT[inks[i]]
                c.path(pts, hue, v)
                x, y = pts[-1]
                if strokes is _BOLTS and 1 <= i <= 3:
                    c.dot(x+d, y, 'blue', 4)
                    c.dot(x, y+d, 'teal', 7)
                c.dot(x, y, 'blue', 7 if i < 4 else 4)
        # A horizontal camera flare with a hot reflection at the tips.
        if i in (1, 2, 3):
            start = (0, 15, 18, 22)[i]
            end = (0, 23, 25, 24)[i]
            c.line(25+d*start, 20, 25+d*end, 20, 'blue', 5-i)
            c.dot(25+d*(end-2), 20, 'blue', 7)
    a = stamp(_LENS[i], _LIGHT)
    y, x = np.nonzero(a)
    for dx in (-1, 1):
        for dy in (-1, 1):
            c.p[20+dy*y, 25+dx*x] = a[y, x]
    return c.p
