"""Skipstone crash cels. Each effect attaches at its array centre."""
import numpy as np
from pixels import Canvas, stamp

_HOT = {k: ('fire2', v) for k, v in zip('droywW', (2, 5, 7, 10, 12, 15))}


_JET = (
    ('...d....r',
     '......ro..d..rr',
     '..r....dyooooyor',
     '....droooyyywwyyor',
     'd..royyyyywwWWWWyo',
     '......rdroywwWWyo',
     '...r....oooyyyor',
     '......do....rd',
     '........r'),
    ('........r',
     '..r.....ooor',
     '....dd...oyyryyrr',
     '.rooooyyoyyywwyyor',
     '...droyyywwwWWWwyo',
     '.......oyyywWWWyo',
     '...d..roooyyyyor',
     '....rr...rr..d',
     '.....o'),
)


def flame(i):
    # The white core stays centred on the nozzle as the nose drops.
    cel = stamp(_JET[i & 1], _HOT)
    p = np.zeros((23, 33), np.uint8)
    for x, column in enumerate(cel.T):
        y = 7 if i < 2 else 7 - round((16-x)*0.30)
        p[y:y+len(column), x] = column
    return p


def skid(i):
    """Hot metal peeling back from the point of contact at (32, 10)."""
    c = Canvas(65, 21)
    # Light along the deck, then a short white wedge at the contact.
    c.line(5 + 6*i, 10, 33, 10, 'fire2', 6)
    c.line(17 - 4*i, 10, 33, 10, 'fire2', 11)
    c.line(22 + 3*i, 9, 32, 10, 'fire2', 14)
    c.line(27, 10, 33, 10, 'fire2', 15)
    c.line(21, 11, 30, 11, 'fire2', 5)
    trails = (
        ((2, 6, 8, 7), (10, 1, 15, 4), (13, 8, 19, 9),
         (16, 5, 24, 8), (20, 3, 26, 7), (25, 7, 31, 10)),
        ((1, 9, 6, 9), (6, 3, 12, 5), (11, 6, 22, 9),
         (17, 1, 21, 4), (19, 6, 28, 9), (24, 4, 30, 9))
    )
    for x, y, u, v in trails[i]:
        c.line(x, y, u, v, 'fire2', 7 if x < 12 else 10)
        c.dot(x, y, 'fire2', 14)
        c.dot(x-1, y+1, 'fire2', 5)
    return c.p


def wing_tip(i):
    """Twisting fragment with the teal skin, brass rim and a hot torn edge."""
    return stamp((
        ('.......or', '.....kgy.', '....ktwk.', '...ktmtk.', '..ktmkg..',
         '.kttkg...', 'krggk....', 'kk.......', '.........'),
        ('.........', '.........', '.......r.', '...kttko.', 'krgwwgyyk',
         '..kkkk.r.', '.........', '.........', '.........'),
        ('.........', '.kr......', '..ggk....', '..ktmg...', '...ktmg..',
         '....ktwg.', '.....kyo.', '......r..', '.........'),
        ('....k....', '...kr....', '...kgk...', '...kwk...', '...ktg...',
         '....kg...', '....ko...', '....yr...', '.....r...')
    )[i], dict(_HOT, k=('steel', 0), t=('teal', 4), m=('teal', 7), g=('gold', 8)))


# The fire lights the undersides of the lobes. Leave the holes open to
# the background as the smoke stretches, splits and sheds loose cinders.
_SMOKE = (
    (
        '.....xx',
        '....xssx',
        '...xshhsx',
        '...xshorx',
        '....xroyox',
        '....xrowyx',
        '.....dror',
        '.......d',
    ), (
        '....xxx',
        '...xssbx',
        '..xshhbbxx',
        '..xssshxssx',
        '..xbssbbshx',
        '...xbrhhbbr',
        '....rroosxr',
        '...dotroys',
        '....dr.rr',
        '......d',
    ), (
        '...xx..o',
        '..xssxx',
        '.xshhsbx.xx',
        '.xsbsbbbxssx',
        '.xbxxsrxbshx',
        '..xssbxbsssx',
        '..xhhbbxxsbx',
        '..xbsssr.bx',
        '...xrhr.xro',
        '.o..dr..d',
        '......r',
    ), (
        '...xx....r',
        '..xssb..x',
        '.xbhxb.xx',
        '..bbx..bsxx',
        '.rx...xbssbx',
        '...x..xbsbx',
        '..xbsx.xbx.r',
        '.xbhsbx..r',
        '..xbssx',
        '...xbx..xx',
        '.d..r....o',
        '.......r',
    ), (
        '...s',
        '..sbx...r',
        '.bx.....b',
        '.........sx',
        '...r....xb',
        '......d.....b',
        '..bx',
        '...bs.....r',
        '...xbx',
        '.r.....b',
        '.........d',
        '....d',
    ),
)
_SOOT = dict(_HOT, x=('smoke', 0), b=('smoke', 1), s=('smoke', 2),
             h=('smoke', 4), t=('smoke', 5))


def smoke(i):
    p = np.zeros((13, 13), np.uint8)
    cel = stamp(_SMOKE[i], _SOOT)
    start = (13 - len(cel)) // 2
    p[start:start+len(cel), :cel.shape[1]] = cel
    return p


def impact(i):
    """Contact at y=0. Draw in front of the round explosion, every 4 ticks."""
    c = Canvas(61, 57)
    # Shock expands sideways ahead of the pieces. Break its reflection
    # into shorter runs on the way out, leaving only two needles at the end.
    near, far = ((0, 13), (0, 22), (6, 27), (15, 29), (23, 30))[i]
    for side in (-1, 1):
        a, b = 30 + near*side, 30 + far*side
        c.line(a, 28, b, 28, 'fire2', 13-i*2)
        c.line(b-4*side, 28, b-side, 28, 'fire2', 15-i)
        if i < 4:
            c.line(a+2*side, 29, b-5*side, 29, 'fire2', 7-i)
            c.line(a, 27, b-8*side, 27, 'fire2', 15-i*2)
    # Individual jets. The flash contracts into their tips as they rise.
    reach = (0.32, 0.63, 0.84, 0.95, 1)[i]
    tail = (0, 0.14, 0.56, 0.84, 1)[i]
    for j, (vx, vy) in enumerate(((-29, 8), (-21, 17), (-9, 26),
                                   (5, 19), (17, 28), (24, 13), (30, 6))):
        x, y = round(30 + vx*reach), round(28 - vy*reach + i*i*0.28)
        u, v = round(30 + vx*tail), round(28 - vy*tail + i*i*0.28)
        c.line(u, v, x, y, 'fire2', 9-i)
        if i < 2:
            c.line(u, v-1, (x+u)//2, (y+v)//2-1, 'fire2', 14)
        c.dot(x, y, 'fire2', 15-i)
        # A hull fleck turns edge-on and falls back faster than the sparks.
        if j in (1, 2, 5):
            x += 2 if j != 2 else -3
            y += i*i//2
            c.dot(x, y+1, 'steel', 0)
            c.dot(x+1, y+1, 'crimson', 6)
            c.dot(x, y, 'glass', 4 if i & 1 else 2)
            if i & 1:
                c.dot(x+1, y, 'ivory', 11)
    return c.p
