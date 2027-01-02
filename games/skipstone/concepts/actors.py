"""Place the live game's sprite records at their original offsets in concept frames."""
from functools import lru_cache
from pathlib import Path
import re
import struct
from PIL import Image, ImageDraw

GAME = Path(__file__).resolve().parents[1]
IDS = {name: int(i) for name, i in re.findall(
    r'#define SPR_(\w+) (\d+)', (GAME / 'src/art.h').read_text())}

@lru_cache(maxsize=1)
def sprites():
    out = {}
    for bank in ('shared', 'stage1', 'stage2', 'stage3', 'stage4'):
        for sheet in (GAME / 'data' / bank).glob('sprites*.bin'):
            buf = sheet.read_bytes()
            i = 0
            while buf[i:i+2] != b'\xff\xff':
                key, w, h, x, y, _ = struct.unpack_from('<HBBbbH', buf, i)
                vals = buf[i + 8:i + 8 + w*h]
                out[key] = (Image.frombytes('P', (w, h), vals),
                            Image.frombytes('L', (w, h), bytes(255 if v else 0 for v in vals)),
                            x, y)
                i += 8 + w*h
    return out


def put(im, name, x, y, pose=0):
    sprite, mask, ox, oy = sprites()[IDS[name] + pose]
    im.paste(sprite, (x-ox, y-oy), mask)


def hud(im, score):
    put(im, 'GEM', 12, 187)
    put(im, 'BAR', 22, 185, 2)
    put(im, 'BAR_DARK', 38, 185, 3)
    for x in (122, 148):
        put(im, 'LIFE', x, 187)
    put(im, 'BAR', 164, 185, 0)
    put(im, 'BAR_DARK', 228, 185, 1)
    for i, n in enumerate(reversed(str(score))):
        put(im, 'DIGIT', 306-8*i, 183, int(n))


class Grid:
    """Snap construction coordinates before drawing a sprite at native scale."""
    def __init__(self, im, geometry):
        self.p = ImageDraw.Draw(im)
        self.origin, self.scale = geometry

    def xy(self, pts):
        if isinstance(pts[0], tuple):
            pts = [v for point in pts for v in point]
        return tuple(round(self.origin[i%2]+(n-self.origin[i%2])*self.scale)
                     for i,n in enumerate(pts))

    def polygon(self, pts, ink, *args):
        self.p.polygon(self.xy(pts),ink,*args)

    def line(self, pts, ink, *args):
        self.p.line(self.xy(pts),ink,*args)

    def rectangle(self, pts, ink):
        self.p.rectangle(self.xy(pts),ink)

    def ellipse(self, pts, ink, *args):
        self.p.ellipse(self.xy(pts),ink,*args)

    def point(self, pts, ink):
        self.p.point(self.xy(pts),ink)

    def arc(self, pts, start, end, ink):
        self.p.arc(self.xy(pts),start,end,ink)


def mount(im, painter):
    layer = Image.new('P',im.size)
    painter(layer)
    pixels = layer.width*layer.height - layer.histogram()[0]
    # Reference cost of the current fox across its parts. This only bounds
    # the drawing area, and does not model clipping or background restores.
    assert pixels <= 7012, (painter.__name__, pixels)
    print(painter.__name__, layer.getbbox(), pixels, 'opaque pixels')
    im.paste(layer,(0,0),layer.point([0]+[255]*255,mode='L'))
