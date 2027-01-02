"""The King's compass. Four brass shutters spin around a fixed ice core."""
import numpy as np
from pixels import stamp

# One quarter of the mechanism, including the spoke at twelve o'clock.
# Follow the bright lip clockwise by a quarter turn over the four cels.
_SHUTTERS = (
    (
        '....xxx',
        '..xxHgx',
        '.xHHgxx',
        '.xHgxsB',
        'xgdxBCl',
        'xxsBlll',
    ), (
        '.....xx',
        '...xxHH',
        '..xHHgg',
        '.xgxgxx',
        'xgxsxBC',
        'xdsxBCi',
    ), (
        '....xxx',
        '..xxxxH',
        '.xdsxHg',
        '.xgsxxd',
        'xHgxBBC',
        'xHdxBCx',
    ), (
        '.....xx',
        '..xx.xs',
        '.xHgxsg',
        '.xgdsxx',
        'xHgxxBC',
        'xgdxBCi',
    ),
)

_BRIGHT = dict(x=('steel',0), s=('steel',3), d=('gold',3),
               B=('blue',2), C=('blue',4), l=('glass',4),
               i=('ivory',11))
_SHADES = ((9,7), (8,6), (7,4), (8,5))


def shell(i):
    p = np.zeros((13, 13), np.uint8)
    for quarter, (h, g) in enumerate(_SHADES):
        face = np.rot90(p, quarter)
        face[:6,:7] = stamp(_SHUTTERS[i], dict(_BRIGHT, H=('gold',h), g=('gold',g)))
    lens = stamp((
        '..BCB..',
        '.BliCB.',
        'BilllCB',
        'CliilCB',
        'BClilCB',
        '.BClCB.',
        '..BBB..',
    ), _BRIGHT)
    if i & 1:
        lens[3,:] = lens[:,3] = stamp(['CliiilC'], _BRIGHT)[0]
    p[3:10,3:10] = np.where(lens, lens, p[3:10,3:10])
    return p


def icon():
    return stamp((
        '...xxx...',
        '.xxHgxxx.',
        '.xHxBCxHx',
        'xgBClCBgx',
        'xxCliilxx',
        'xgBClCBgx',
        'xHxBCxgx.',
        '.xxxgdx..',
        '...xxx...',
    ), dict(_BRIGHT, H=('gold',9), g=('gold',6)))
