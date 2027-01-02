"""Palette, lake and shared actors for two native-resolution art targets.

Run from the concept painter. Read the game's sprite records at their
actual origins so the projectiles, cockpit and status bar can be judged
against the new scenery before we commit it to a stage pack.
"""
from pathlib import Path
import math
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
GAME = HERE.parents[1]
sys.path.insert(0, str(GAME / 'art'))
sys.path.insert(0, str(HERE.parent))
from ramps import enamel
from actors import put, hud

# Same four bands as the shipped stages. Pale ends are deliberately held
# below the white cores of shots. The sprite half uses the live VGA inks.
INK = {
    7: ('090e32 162152 254e78 3f93a0 73cfb8 9ee4c3 b6edd7',
        '192c59 304d7d 44758e 699eae 99d1cb',
        '080c27 16234a 244166 47748a 84b3ba',
        '090f24 112949 264369 457588 7abeb9 bce4cc'),
    8: ('10092a 231043 52205a 9e385a cc5a51 f99962 ffd593',
        '251134 54204d 89405b b76468 eba275',
        '0b0c25 28143a 523054 95435c cf745f',
        '0a0a22 221634 533050 85405b b66157 ffbc80'),
}


def ramp(line, size):
    stops = np.frombuffer(bytes.fromhex(line), dtype='u1').reshape(-1, 3)
    return np.array([np.interp(np.linspace(0, 1, size),
                               np.linspace(0, 1, len(col)), col)
                     for col in stops.T]).T


def frame(stage):
    """Native indexed canvas. Sky 1–40, far 41–56, near 57–72."""
    s, f, n, ground = INK[stage]
    raw = np.zeros((256, 3))
    raw[1:41] = ramp(s, 40)
    raw[41:57] = ramp(f, 16)
    raw[57:73] = ramp(n, 16)
    raw[73:97] = ramp(s, 24)[::-1] * (.6, .69, .81)
    raw[97:105] = ramp(n, 8) * (.8, .91, .88)
    raw[105:127] = ramp(ground, 22)
    raw[255] = 255
    dac = enamel((raw / 4).astype('u1'))
    im = Image.new('P', (320, 200), 1)
    im.putpalette((dac.astype('uint16') * 255 // 63).astype('u1').tobytes())
    return im


def water(im, stage):
    """Freeze a single displacement phase using the game's mirror rows."""
    sky = np.asarray(im)[:124]
    lum = np.asarray(im.getpalette()).reshape(-1, 3) @ [0.30, 0.59, 0.11]
    lookup = np.zeros(256)
    lookup[1:41] = np.linspace(23, 0, 40)
    lookup[41:57] = np.abs(
        lum[41:57, None] * .53 - lum[73:97]).argmin(axis=1)
    lookup[57:73] = np.linspace(24, 30.8, 16)
    data = (GAME / 'data/stage1/scene.bin').read_bytes()
    tex = np.frombuffer(data, 'i1', 128*52, 256).reshape(52, 128)
    rows = data[256+128*52+64:][:52]
    x = np.arange(320)

    def wave(t):
        return round(127 * math.sin(t * math.pi / 128))

    reflect = np.zeros((52, 320), 'u1')
    for r, source in enumerate(rows):
        shift = (wave(17 + (r*r >> 3) - r*23) * (r//2 + 8) +
                 wave(17 + r*9) * (r//2 + 3)) >> 10
        idx = x + shift
        level = lookup[sky[source, idx % 320]]
        ripple = tex[r, idx % 128] / 8
        reflect[r] = 73 + np.where(
            level < 24, np.clip(level+ripple, 0, 23),
            np.clip(level+ripple*.5, 24, 31))
    im.paste(Image.frombytes('P', (320, 52), reflect.tobytes()), (0, 124))
    # A track bed for the train. For the harbour use alternating mooring
    # tiles and a faded ochre edge so the HUD keeps its contrast.
    p = ImageDraw.Draw(im)
    p.rectangle((0, 176, 319, 199), 106)
    for i, ink in enumerate((119, 111, 108, 107, 105)):
        p.line((0, 176+i, 319, 176+i), ink)
    repeat = 20 if stage == 7 else 32
    for x0 in range(-10, 320, repeat):
        p.line((x0, 176, x0 + repeat//2, 176), 124)
        p.line((x0+2, 178, x0+repeat-4, 178), 114)
        p.polygon([(x0, 181), (x0+7, 181), (x0+1, 199), (x0-6, 199)], 108)
        p.line((x0, 181, x0-6, 199), 109)
        p.line((x0+3, 181, x0+4, 181), 114)
        p.line((x0-1, 195, x0+6, 195), 110)
    p.line((0, 197, 319, 197), 110)


def play(im, stage):
    """Game-scale rank-two Skip Shot and HUD, leaving room for the boss."""
    x, y, pose = (62, 88, 3) if stage == 7 else (70, 80, 5)
    put(im, 'FLAME', x-21, y+4-pose, 3)
    put(im, 'HERO', x, y, pose)
    put(im, 'GUN', x+1, y+4)
    for age in (5, 16):
        put(im, 'BOLT', x+20+7*age, y+4)
    put(im, 'BOLT_DOWN', x+20+6*16, y+4+3*16)
    hud(im, 56810 if stage == 7 else 74920)
