#!/usr/bin/env python3
"""Generates all artwork of the Dragon Lake demo.

    python3 tools/make_dragon_lake_art.py [--preview out.png]

Writes demos/dragon_lake/data/*.bin and demos/dragon_lake/src/art.h. Everything
is computed (noise, small 3D renders, a font), so there are no source images.
Needs numpy, Pillow and the DejaVu Serif Bold font.
"""

import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DATA = os.path.join(ROOT, "demos/dragon_lake/data")
HEADER = os.path.join(ROOT, "demos/dragon_lake/src/art.h")
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"

MOON = (330, 28)       # center, in world pixels
SKY_ROWS, WATER_ROWS, GROUND_ROWS = 124, 44, 32
WORLD = 512            # sky and water period in pixels
SCREEN_COLUMNS = 85    # bytes per row the line scroller may read past x

rng = np.random.default_rng(7)

# --------------------------------------------------------------------------
# Palette: name -> (first index, count)
# --------------------------------------------------------------------------
RAMPS = {
    "sky": (1, 40), "far": (41, 16), "near": (57, 16), "water": (73, 32),
    "ground": (105, 32), "body": (137, 16), "gold": (153, 8),
    "fire": (161, 16), "blue": (177, 16), "rose": (193, 16),
    "bodyref": (209, 8), "ballref": (217, 8), "moon": (225, 8),
    "text": (233, 12), "stone": (245, 8), "star": (253, 3),
}


def ramp(stops, n):
    """Interpolate [(position, '#rrggbb'), ...] into n colors, 0-255."""
    p = [s[0] for s in stops]
    c = np.array([[int(s[1][i:i + 2], 16) for i in (1, 3, 5)] for s in stops])
    t = np.linspace(0, 1, n)
    return np.stack([np.interp(t, p, c[:, k]) for k in range(3)], 1)


def even(*colors):
    return [(i / (len(colors) - 1), c) for i, c in enumerate(colors)]


def make_palette(sky, haze, rock, light, ground, tint, stars):
    pal = np.zeros((256, 3))

    def put(name, colors):
        first, count = RAMPS[name]
        pal[first:first + count] = colors[:count]

    tint = np.array(tint)
    sky_colors = ramp(sky, 40)
    put("sky", sky_colors)
    horizon = sky_colors[-1]
    put("far", ramp([(0, haze), (1, light)], 16) * .75 + horizon * .25)
    put("near", ramp([(0, rock), (.45, haze), (1, light)], 16))
    # The water shows the sky from the horizon (0) up to the zenith (23), then
    # the mountains: darker, and a little bluer.
    wet = np.array([.62, .72, .86])
    mirror = sky_colors[::-1][np.linspace(0, 39, 24).astype(int)] * wet
    put("water", np.vstack([mirror,
                            ramp([(0, rock), (1, haze)], 8) * wet * .8]))
    put("ground", ramp(ground, 32))
    put("stone", ramp([(0, ground[0][1]), (.5, haze), (1, light)], 8))
    put("body", ramp(even("#04120f", "#0b3a33", "#128061", "#2fc987",
                          "#a8ffd0"), 16) * tint)
    put("gold", ramp(even("#2a1204", "#8a4a10", "#e8a92c", "#fff3b0"), 8)
        * tint)
    put("fire", ramp(even("#3a0504", "#a81a08", "#f2600c", "#ffc02a",
                          "#fffbe0"), 16))
    put("blue", ramp(even("#040a24", "#12389a", "#2b86f0", "#8fe2ff",
                          "#ffffff"), 16) * (tint * .5 + .5))
    put("rose", ramp(even("#24041a", "#8a1260", "#ee3a86", "#ffa6b8",
                          "#ffffff"), 16) * (tint * .5 + .5))
    base = mirror.mean(0)
    put("bodyref", ramp(even("#04120f", "#0d4a40", "#1c7a62"), 8) * .6
        + base * .25)
    put("ballref", ramp(even("#0a1030", "#28489a", "#5a78c8"), 8) * .6
        + base * .25)
    put("moon", ramp(even("#b8a888", "#fff8e0"), 8) * (tint * .4 + .6))
    put("text", ramp(even("#1a0c2c", "#7a2c10", "#f0a020", "#fff6c0",
                          "#ffffff"), 12))
    top = sky_colors[8]
    for i, level in enumerate((.45, .7, 1.0)):
        pal[RAMPS["star"][0] + i] = top + (255 - top) * level * stars
    return (np.clip(pal, 0, 255) / 255 * 63 + .5).astype(np.uint8)


PALETTES = [
    # Dusk
    make_palette([(0, "#140c34"), (.35, "#4a1c5e"), (.62, "#b03a5c"),
                  (.82, "#f07a48"), (1, "#ffd07a")],
                 "#7a3a62", "#1c0e2a", "#ffc890",
                 even("#120a18", "#3c2434", "#8a5148", "#e0a070"),
                 [1.0, .92, .9], .35),
    # Night
    make_palette([(0, "#020412"), (.4, "#08123a"), (.75, "#143066"),
                  (1, "#3a6a9c")],
                 "#1c3258", "#050a1a", "#9cc4e8",
                 even("#04060e", "#101a34", "#2c4468", "#7aa0c4"),
                 [.72, .85, 1.0], 1.0),
    # Dawn
    make_palette([(0, "#1a2c66"), (.4, "#5a6cae"), (.7, "#d69ab8"),
                  (.88, "#ffc4a0"), (1, "#fff0c0")],
                 "#6a6a9c", "#1a1c3c", "#ffe6d0",
                 even("#141226", "#443a5c", "#94748c", "#f4ccb0"),
                 [1.0, .96, .96], .15),
    # Emerald noon
    make_palette([(0, "#063a5c"), (.45, "#1484a4"), (.8, "#7adcc8"),
                  (1, "#eafcd0")],
                 "#2a7a80", "#08282c", "#f0ffe0",
                 even("#0a1c18", "#24504a", "#6a9a74", "#e4ecb0"),
                 [1.0, 1.0, 1.0], .0),
]

# --------------------------------------------------------------------------
# Noise and dithering
# --------------------------------------------------------------------------
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9],
                  [15, 7, 13, 5]]) / 16 + 1 / 32


def dither(value, name, strength=1.0):
    """Turn a 0-1 image into indices of a ramp with ordered dithering."""
    first, count = RAMPS[name]
    h, w = value.shape
    pattern = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w]
    level = np.clip(value, 0, 1) * (count - 1)
    level = np.floor(level + .5 + (pattern - .5) * strength)
    return (first + np.clip(level, 0, count - 1)).astype(np.uint8)


def noise(h, w, cells_y, cells_x):
    """Smooth value noise, periodic in both axes."""
    grid = rng.random((cells_y, cells_x))
    y = np.arange(h) * cells_y / h
    x = np.arange(w) * cells_x / w
    y0, x0 = y.astype(int), x.astype(int)
    fy, fx = y - y0, x - x0
    fy, fx = (f * f * (3 - 2 * f) for f in (fy, fx))
    y1, x1 = (y0 + 1) % cells_y, (x0 + 1) % cells_x
    a = grid[y0][:, x0] * (1 - fx) + grid[y0][:, x1] * fx
    b = grid[y1][:, x0] * (1 - fx) + grid[y1][:, x1] * fx
    return a * (1 - fy)[:, None] + b * fy[:, None]


def fractal(h, w, cy, cx, octaves=5, ridged=False, gain=.5):
    out, amp, total = 0, 1.0, 0.0
    for _ in range(octaves):
        n = noise(h, w, cy, cx)
        if ridged:
            n = 1 - abs(2 * n - 1)
            n = n * n
        out = out + amp * n
        total += amp
        amp *= gain
        cy, cx = min(cy * 2, h), min(cx * 2, w)
    return out / total


# --------------------------------------------------------------------------
# Sky with mountains: a real height field, painted back to front
# --------------------------------------------------------------------------
def make_sky():
    h, w = SKY_ROWS, WORLD
    t = np.linspace(0, 1, h)[:, None] ** .9
    clouds = fractal(h * 2, w, 16, 5, 5)[:h]
    streak = np.clip((clouds - .5) * 3.2, -.2, 1) * np.sin(np.pi * t) ** 2
    img = dither(t * np.ones((1, w)) + streak * .2, "sky")

    # Stars belong to the background, so they cost nothing per frame.
    for i in range(70):
        y, x = int(rng.integers(2, 62)), int(rng.integers(0, w))
        img[y, x] = RAMPS["star"][0] + i % 3

    # So does the moon: it drifts with the mountains and the lake.
    disc = moon()
    y, x = MOON[1] - 22, MOON[0] - 22
    area = img[y:y + 44, x:x + 44]
    area[disc > 0] = disc[disc > 0]

    depth = 220
    ridges = fractal(depth, w, 3, 7, 7, ridged=True, gain=.5)
    big = fractal(depth, w, 2, 4, 3)
    field = (ridges ** 1.25) * (.35 + 1.05 * big)
    field = (field - field.min()) / (field.max() - field.min())
    dx = np.roll(field, -1, 1) - np.roll(field, 1, 1)
    dz = np.roll(field, -1, 0) - np.roll(field, 1, 0)
    light = np.clip(.46 - dx * 13 + dz * 5, 0, 1)
    snow = np.clip((field - .5) * 4, 0, 1)
    light = np.clip(light * (.75 + .5 * snow) + snow * .16, 0, 1)

    for z in range(depth):                       # 0 is the far edge
        near = z / (depth - 1)
        height = field[z] * (62 - 28 * near) + 3 - near * 13
        height *= 1 - .72 * max(0, near - .6)
        top = np.round(h - 1 - height).astype(int)
        bottom = h - int(near * 2)
        name = "far" if near < .45 else "near"
        shade = light[z] * (.95 if name == "far" else .9)
        if name == "far":
            shade = shade * .8 + .12
        else:
            shade = shade * (1.0 - .35 * near) + .02
        column = dither(np.tile(shade, (h, 1)), name, .8)
        ys = np.arange(h)[:, None]
        mask = (ys >= top[None, :]) & (ys < bottom)
        img[mask] = column[mask]

    # Haze: the lowest rows of the mountains get lighter toward the lake.
    for i, y in enumerate(range(h - 10, h)):
        for name in ("far", "near"):
            first, count = RAMPS[name]
            m = (img[y] >= first) & (img[y] < first + count)
            lift = (i * .75 + BAYER[y % 4][np.arange(w) % 4]).astype(int)
            level = img[y].astype(int) - first
            goal = 10 if name == "far" else 8
            level = np.where(level < goal, np.minimum(level + lift, goal),
                             level)
            img[y][m] = (first + level)[m]
    return img


def make_water(sky):
    h, w = WATER_ROWS, WORLD
    out = np.zeros((h, w), np.uint8)
    waves = fractal(h, w, 22, 20, 3)
    pattern = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))
    first = RAMPS["water"][0]
    for r in range(h):
        # Rows further down the lake look at steeper angles.
        source = SKY_ROWS - 1 - min(int(r * 1.5 + r * r * .027), SKY_ROWS - 1)
        row = sky[source]
        value = np.zeros(w)
        s, f, n = (RAMPS[k][0] for k in ("sky", "far", "near"))
        is_sky = row < f
        is_far = (row >= f) & (row < n)
        is_moon = (row >= RAMPS["moon"][0]) & (row < RAMPS["text"][0])
        row = np.where(is_moon, 12, row)
        is_star = row >= RAMPS["star"][0]
        row = np.where(is_star, np.roll(row, 1), row)
        is_sky, is_far = row < f, (row >= f) & (row < n)
        value[is_sky] = (40 - (row[is_sky] - s + 1)) / 39 * 23
        value[is_far] = 26 + (row[is_far] - f) / 15 * 5
        rest = ~is_sky & ~is_far
        value[rest] = 24 + (row[rest] - n) / 15 * 5
        ripple = (waves[r] - .5) * (5 + r * .16)
        level = value + np.where(is_sky, ripple, ripple * .6)
        level = np.floor(level + pattern[r % 4][:w])
        low = np.where(is_sky, 0, 24)
        high = np.where(is_sky, 23, 31)
        out[r] = first + np.clip(level, low, high)
        # Glints
        spark = waves[r] > .69 - r * .0012
        out[r][spark & is_sky] = first + np.clip(level[spark & is_sky] - 7,
                                                 0, 23)
        out[r][spark & ~is_sky] = first + 14
        # The path of the moon: broken streaks, wider toward the viewer
        if r % 3 != 1:
            half = int((3 + r * .32) * (.35 + rng.random()))
            at = MOON[0] + int((rng.random() - .5) * (4 + r * .3))
            out[r][at - half:at + half + 1] = RAMPS["moon"][0] + \
                (4 if r % 3 else 2)
    return out


def make_ground():
    """One entry per row: (pixels of one period). Perspective stone tiles."""
    size = 512
    tile = 64
    ys, xs = np.mgrid[0:size, 0:size]
    rough = fractal(size, size, 16, 16, 5)
    cracks = fractal(size, size, 8, 8, 5, ridged=True)
    checker = ((xs // tile + ys // tile) & 1)
    offset = rng.random((size // tile, size // tile))[ys // tile, xs // tile]
    base = .40 + .20 * checker + .10 * (offset - .5) + (rough - .5) * .42
    base -= np.clip(cracks - .74, 0, 1) * 1.6
    ex, ey = xs % tile, ys % tile
    base[(ex < 2) | (ey < 2)] = .10
    base[((ex == 2) | (ey == 2)) & (ex > 1) & (ey > 1)] += .16
    ring = np.hypot(ex - 32.5, ey - 32.5)
    glyph = checker == 0
    base[glyph & (abs(ring - 20) < 1.7)] -= .18
    base[glyph & (abs(ring - 20 + 2) < .8)] += .14
    base[glyph & (abs(ring - 9) < 1.4)] -= .15

    rows, scales = [], []
    for r in range(GROUND_ROWS):
        if r < 5:                                # the edge of the terrace
            scale = .40
            width = int(round(size * scale / 4)) * 4
            xs1 = np.arange(width) / width * size
            lip = [.92, .72, .34, .22, .12][r]
            row = lip + (rough[(r * 9) % size][xs1.astype(int)] - .5) * .3
            row = np.where((xs1 % 64) < 5, row * .55, row)
        else:
            t = (r - 5) / (GROUND_ROWS - 6)
            scale = .40 + .60 * t
            width = int(round(size * scale / 4)) * 4
            depth = 330 / scale
            v = int(depth) % size
            xs1 = np.arange(width) / width * size
            near = np.array([base[int(depth + k * 3) % size]
                             for k in (0, .3, .6)]).mean(0)
            row = near[xs1.astype(int)] * (.62 + .42 * t)
        pixels = dither(np.tile(row, (4, 1)), "ground", .9)[r % 4]
        rows.append(pixels)
        scales.append(scale)
    return rows, scales


# --------------------------------------------------------------------------
# Small ray-marched 3D models for the dragon and the balls
# --------------------------------------------------------------------------
class Scene:
    """Union of (distance function, material) parts."""

    def __init__(self):
        self.parts = []

    def ball(self, material, center, radii):
        c, r = np.array(center, float), np.array(radii, float) * np.ones(3)

        def d(p):
            q = (p - c) / r
            k = np.linalg.norm(q, axis=-1)
            return (k - 1) * r.min()
        self.parts.append((d, material))

    def horn(self, material, points, r0, r1):
        """Tapered tube through a list of points."""
        pts = np.array(points, float)
        n = len(pts) - 1

        def d(p):
            best = np.full(p.shape[:-1], 1e9)
            for i in range(n):
                a, b = pts[i], pts[i + 1]
                ra = r0 + (r1 - r0) * i / n
                rb = r0 + (r1 - r0) * (i + 1) / n
                ab = b - a
                t = np.clip(((p - a) @ ab) / (ab @ ab), 0, 1)
                dist = np.linalg.norm(p - (a + t[..., None] * ab), axis=-1)
                best = np.minimum(best, (dist - (ra + (rb - ra) * t)) * .9)
            return best
        self.parts.append((d, material))

    def distance(self, p):
        return np.min([d(p) for d, _ in self.parts], 0)

    def material(self, p):
        return np.argmin([d(p) for d, _ in self.parts], 0)


def render(scene, size, unit, center=(0, 0), angle=0.0, squash=1.0,
           bump=None, over=4, outline=True):
    """Render to palette indices. unit is pixels per world unit; angle turns
    the model counterclockwise."""
    w, h = size
    n = over
    ys, xs = np.mgrid[0:h * n, 0:w * n]
    px = (xs + .5) / n - w / 2
    py = (h / 2 - (ys + .5) / n) / squash
    c, s = np.cos(angle), np.sin(angle)
    x = (px * c + py * s) / unit + center[0]
    y = (-px * s + py * c) / unit + center[1]
    p = np.stack([x, y, np.full(x.shape, 3.0)], -1)
    alive = np.ones(x.shape, bool)
    for _ in range(48):
        d = scene.distance(p)
        p[..., 2] -= np.where(alive, d, 0)
        alive &= p[..., 2] > -3
    hit = alive & (scene.distance(p) < .02)
    e = .01
    normal = np.stack([scene.distance(p + v) - scene.distance(p - v)
                       for v in np.eye(3) * e], -1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True) + 1e-9
    # The light stays fixed on the screen while the model turns.
    screen = np.stack([normal[..., 0] * c - normal[..., 1] * s,
                       normal[..., 0] * s + normal[..., 1] * c,
                       normal[..., 2]], -1)
    light = np.array([-.45, .72, .53])
    light /= np.linalg.norm(light)
    lam = np.clip(screen @ light, 0, 1)
    half = light + np.array([0, 0, 1])
    half /= np.linalg.norm(half)
    spec = np.clip(screen @ half, 0, 1) ** 22
    shade = .10 + .62 * lam + .55 * spec + \
        .10 * np.clip(-screen[..., 1], 0, 1)
    which = scene.material(p)
    if bump:
        shade = bump(shade, p, which)

    out = np.zeros((h, w), np.uint8)
    names = [m for _, m in scene.parts]
    for j in range(h):
        for i in range(w):
            block = (slice(j * n, j * n + n), slice(i * n, i * n + n))
            m = hit[block]
            if m.mean() < .5:
                continue
            kinds = [names[k] for k in which[block][m]]
            name = max(set(kinds), key=kinds.count)
            keep = np.array([k == name for k in kinds])
            first, count = RAMPS[name]
            v = shade[block][m][keep].mean()
            out[j, i] = first + int(np.clip(v * count, 0, count - 1))
    if outline:
        solid = np.pad(out > 0, 1)
        inside = solid[:-2, 1:-1] & solid[2:, 1:-1] & solid[1:-1, :-2] & \
            solid[1:-1, 2:]
        for name in ("body", "gold", "blue", "rose"):
            first, count = RAMPS[name]
            m = (out >= first) & (out < first + count) & ~inside
            out[m] = first + (out[m] - first) // 3
    return out


def dragon_head(angle, open_jaw):
    s = Scene()
    jaw = .30 if open_jaw else .0
    s.ball("body", (0, 0, 0), (.62, .46, .46))
    s.horn("body", [(.25, .02, 0), (.75, .0, 0), (1.18, -.04, 0)], .37, .23)
    s.ball("body", (1.22, .10, .10), .14)
    s.horn("gold", [(.12, -.30, 0), (.62, -.36 - jaw * .6, 0),
                    (1.02, -.36 - jaw * 1.3, 0)], .20, .11)
    if open_jaw:
        s.horn("fire", [(.35, -.2, .0), (.85, -.27, 0)], .15, .07)
    for x in (.72, .92, 1.1):
        s.horn("moon", [(x, -.14, .2), (x + .02, -.36, .2)], .065, .01)
    s.ball("body", (.34, .36, .24), (.27, .13, .16))
    s.ball("fire", (.42, .19, .37), .135)
    for z in (.25, -.22):
        s.horn("gold", [(-.05, .38, z), (-.45, .78, z * 1.3),
                        (-.95, .86, z * 1.5), (-1.3, 1.08, z * 1.5)],
               .125, .02)
    for a, r in ((.42, 1.05), (.12, 1.32), (-.18, 1.22), (-.45, .95)):
        s.horn("rose", [(-.28, a * .7, .1),
                        (-.75, a * 1.0 + .06, .05),
                        (-r, a * 1.35, 0)], .20, .02)
    s.horn("gold", [(1.1, -.06, .22), (1.45, .14, .3), (1.3, .5, .3),
                    (1.62, .66, .3)], .05, .035)

    def bump(shade, p, which):
        scales = np.sin(p[..., 0] * 17) * np.sin(p[..., 1] * 17)
        shade = shade + np.where(which <= 1, scales * .05, 0)
        eye = which == [m for _, m in s.parts].index(
            "fire", 1 if not open_jaw else 0)
        return np.where(eye & (shade < .8), .8, shade)
    return render(s, (48, 44), 14.5, (.16, .10), angle, bump=bump)


def dragon_segment(diameter, angle, legs=False):
    s = Scene()
    s.ball("body", (0, 0, 0), 1)
    s.horn("rose", [(.25, .82, 0), (-.25, 1.32, 0), (-.62, 1.5, 0)], .30, .05)
    if legs:
        s.horn("gold", [(.1, -.6, .5), (.45, -1.25, .5), (.95, -1.2, .5)],
               .30, .12)

    def bump(shade, p, which):
        belly = (p[..., 1] < -.42) & (which == 0)
        a = np.arctan2(p[..., 1], p[..., 0])
        r = np.hypot(p[..., 0], p[..., 1])
        scale = np.sin(a * 7 + np.floor(r * 4) * np.pi) * np.sin(r * 12)
        return shade + np.where(which == 0, scale * .07, 0) + belly * .001

    size = int(np.ceil(diameter * (1.75 if legs else 1.5) / 4)) * 4
    img = render(s, (size, size), diameter / 2, (0, .1 if not legs else -.05),
                 angle, bump=bump)
    # Golden belly plates.
    body, gold = RAMPS["body"][0], RAMPS["gold"][0]
    ys, xs = np.mgrid[0:size, 0:size]
    px, py = xs + .5 - size / 2, size / 2 - ys - .5
    c, sn = np.cos(angle), np.sin(angle)
    my = (-px * sn + py * c) / (diameter / 2) + (.1 if not legs else -.05)
    m = (img >= body) & (img < body + 16) & (my < -.38)
    img[m] = gold + np.clip((img[m] - body) // 2 + 1, 0, 7)
    return img


def cut_covered(img, center, angle, spacing, diameter):
    """Drop the pixels that the next segment toward the head always covers."""
    ys, xs = np.mgrid[0:img.shape[0], 0:img.shape[1]]
    x = xs + .5 - center - np.cos(angle) * spacing
    y = ys + .5 - center + np.sin(angle) * spacing
    out = img.copy()
    out[np.hypot(x, y) < diameter / 2 - 2.5] = 0
    return out


def ball(diameter, name, over=6):
    s = Scene()
    s.ball(name, (0, 0, 0), 1)
    size = int(np.ceil(diameter / 4)) * 4
    return render(s, (size, diameter), diameter / 2, over=over,
                  outline=False)


def reflect(img, name, height):
    """Dark, flattened, upside-down copy with ripple gaps."""
    src = img[::-1]
    h, w = src.shape
    first, count = RAMPS[name]
    bright = np.zeros(256)
    for k in ("body", "gold", "fire", "rose", "blue", "moon"):
        f, c = RAMPS[k]
        bright[f:f + c] = np.linspace(0, 1, c)
    out = np.zeros((height, w), np.uint8)
    for y in range(height):
        row = src[int((y + .5) * h / height)]
        row = np.roll(row, [0, 1, 0, -1][y % 4])
        out[y] = np.where(row > 0, first + (bright[row] * (count - 1)
                                            + .5).astype(int), 0)
    return out


def moon():
    n = 44
    ys, xs = np.mgrid[0:n, 0:n]
    r = np.hypot(xs - 21.5, ys - 21.5)
    craters = fractal(64, 64, 6, 6, 4)[:n, :n]
    v = .95 - np.clip(craters - .5, 0, 1) * 2.4 - (r / 21.5) ** 4 * .25
    out = dither(v, "moon", .8)
    out[r > 21.3] = 0
    return out


def flame(size, heat):
    ys, xs = np.mgrid[0:size, 0:size]
    c = (size - 1) / 2
    r = np.hypot(xs - c, ys - c) / (size / 2)
    wobble = (fractal(16, 16, 4, 4, 2)[:size, :size] - .5) * .7
    v = heat * (1.15 - r - wobble * .8)
    out = dither(v, "fire", .5)
    out[(r + wobble) > .95] = 0
    return out


def pillar(w, h):
    """Broken temple column with a lit left side."""
    out = np.zeros((h, w), np.uint8)
    ys, xs = np.mgrid[0:h, 0:w]
    u = (xs + .5) / w * 2 - 1
    grain = fractal(256, 64, 32, 8, 5)[:h, :w]
    flute = np.sin(np.arcsin(np.clip(u / .78, -1, 1)) * (9 if w < 30 else 15))
    v = .60 - u * .40 + flute * .13 + (grain - .5) * .28
    cracks = fractal(256, 64, 10, 3, 5, ridged=True)[:h, :w]
    v -= np.clip(cracks - .78, 0, 1) * 1.6
    shaft = abs(u) < .76
    cap = ys < h * .10
    base = ys > h * .93
    drum = (ys % max(8, h // 4)) < 1
    v = np.where(drum, v * .5, v)
    v = np.where(cap | base, .72 - u * .35 + (grain - .5) * .4, v)
    solid = shaft | cap | base
    v = np.where((ys == int(h * .10)) & shaft, .05, v)
    out[solid] = dither(v, "stone", .7)[solid]
    edge = solid & ~(np.pad(solid, 1)[1:-1, 2:] & np.pad(solid, 1)[1:-1, :-2])
    out[edge] = RAMPS["stone"][0]
    return out


def glyphs(size, chars, cell, height, name="text", outline=True):
    font = ImageFont.truetype(FONT, size)
    result = []
    for ch in chars:
        img = Image.new("L", (cell * 4, height * 4))
        big = ImageFont.truetype(FONT, size * 4)
        d = ImageDraw.Draw(img)
        box = d.textbbox((0, 0), ch, font=big)
        d.text(((cell * 4 - box[2] - box[0]) / 2, height * 4 * .5),
               ch, font=big, fill=255, anchor="lm")
        a = np.asarray(img).reshape(height, 4, cell, 4).mean((1, 3)) / 255
        solid = a > .45
        first, count = RAMPS[name]
        out = np.zeros((height, cell), np.uint8)
        ys = np.arange(height)[:, None] / height
        mid = np.abs(ys - .52) < .03
        v = np.where(ys < .52, 1.0 - ys * .5, .35 + (ys - .5) * .9)
        v = np.where(mid, .25, v)
        lit = first + 3 + (np.clip(v, 0, 1) * (count - 4)).astype(int)
        out[solid] = np.broadcast_to(lit, out.shape)[solid]
        if outline:
            pad = np.pad(solid, 1)
            halo = np.zeros_like(solid)
            for dy in (0, 1, 2):
                for dx in (0, 1, 2):
                    halo |= pad[dy:dy + height, dx:dx + cell]
            out[halo & ~solid] = first
        columns = np.nonzero(out.any(0))[0]
        advance = cell
        if len(columns):
            left, right = columns[0], columns[-1]
            out = np.roll(out, -left, 1)
            advance = right - left + 1
        result.append((out, advance))
    return result


# --------------------------------------------------------------------------
# Output
# --------------------------------------------------------------------------
class Sprites:
    def __init__(self):
        self.table, self.blob, self.names, self.images = [], [], [], []
        self.segments = [bytearray()]

    def begin(self, name):
        self.names.append((name, len(self.table)))

    def add(self, img, center=None, advance=None):
        h, w = img.shape
        ox, oy = center if center else (w // 2, h // 2)
        rows = np.nonzero(img.any(1))[0]
        if advance is None and len(rows):
            # Trim empty borders: fewer rows to clip and to restore.
            cols = np.nonzero(img.any(0))[0]
            top, left = rows[0], cols[0]
            img = img[top:rows[-1] + 1, left:cols[-1] + 1]
            ox, oy = ox - left, oy - top
            h, w = img.shape
        wide = (w + 3) // 4 * 4
        img = np.pad(img, ((0, 0), (0, wide - w)))
        data = b"".join(img[y, p::4].tobytes()
                        for y in range(h) for p in range(4))
        if len(self.segments[-1]) + len(data) > 65000:
            self.segments.append(bytearray())
        self.table.append((len(self.segments) - 1, len(self.segments[-1]),
                           wide, h, ox, oy if advance is None else advance))
        self.segments[-1] += data
        self.images.append(img)


def planar(rows, columns, extra):
    """Rows repeated to columns + extra bytes per plane, plane after plane."""
    out = bytearray()
    for row in rows:
        n = (columns(row) + extra) * 4
        full = np.resize(row, n)
        for p in range(4):
            out += full[p::4].tobytes()
    return bytes(out)


SCROLL_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,!-'"
SMALL_CHARS = "0123456789SPRITEFKLUDANQOWHMCBGY"
LOGO = "DRAGONLKE"
SEGMENTS = (20, 18, 15, 12, 9)
SPACING = (144, 128, 108, 84, 64)    # to the next segment, 1/16 pixels
ANGLES = 12


def main():
    os.makedirs(DATA, exist_ok=True)
    sky = make_sky()
    water = make_water(sky)
    ground, scales = make_ground()

    s = Sprites()
    s.begin("HEAD")
    turn = 2 * np.pi / ANGLES
    for a in range(ANGLES):
        s.add(dragon_head(a * turn, False), (22, 23))
    s.begin("HEAD_OPEN")
    for a in (11, 0, 1):
        s.add(dragon_head(a * turn, True), (22, 23))
    s.begin("BODY")
    for i, d in enumerate(SEGMENTS):
        for a in range(ANGLES):
            img = dragon_segment(d, a * turn)
            half = img.shape[0] / 2
            # Near the head the body gets thinner, so count on a smaller one.
            cover = SEGMENTS[min(i + 1, len(SEGMENTS) - 1)]
            s.add(cut_covered(img, half, a * turn, SPACING[i] / 16, cover),
                  (int(half), int(half)))
    s.begin("LEGS")
    for a in range(ANGLES):
        s.add(dragon_segment(18, a * turn, True))
    s.begin("HEAD_REFLECTION")
    s.add(reflect(dragon_head(0, False), "bodyref", 24), (22, 12))
    s.begin("BODY_REFLECTION")
    for d in SEGMENTS:
        s.add(reflect(dragon_segment(d, 0), "bodyref", d * 3 // 4))
    s.begin("BALL")
    for name in ("blue", "rose"):
        for d in (8, 10, 12, 15):
            s.add(ball(d, name))
    s.begin("BALL_REFLECTION")
    for d in (8, 10, 12, 15):
        s.add(reflect(ball(d, "blue"), "ballref", d // 2 + 1))
    s.begin("FLAME")
    for size, heat in ((16, 1.25), (15, 1.05), (12, .9), (9, .75), (6, .55),
                       (4, .4)):
        s.add(flame(size, heat))
    s.begin("FOAM")
    for d in (7, 4):
        s.add(ball(d, "moon"))
    s.begin("PILLAR")
    s.add(pillar(16, 68), (8, 68))
    s.add(pillar(44, 168), (22, 168))
    s.begin("LOGO")
    for img, advance in glyphs(29, LOGO, 36, 30):
        s.add(img, advance=advance)
    s.begin("SCROLL")
    for img, advance in glyphs(15, SCROLL_CHARS, 20, 18):
        used = max(4, np.nonzero(img.any(0))[0][-1] + 1)
        s.add(img[:, :used], advance=advance)
    s.begin("SMALL")
    for img, advance in glyphs(8, SMALL_CHARS, 12, 10):
        s.add(img[:, :max(4, np.nonzero(img.any(0))[0][-1] + 1)],
              advance=advance)

    half = SKY_ROWS // 2
    files = {
        "sky0.bin": planar(sky[:half], lambda r: WORLD // 4, 0),
        "sky1.bin": planar(sky[half:], lambda r: WORLD // 4, 0),
        "water.bin": planar(water, lambda r: WORLD // 4, SCREEN_COLUMNS),
        "ground.bin": planar(ground, lambda r: len(r) // 4, SCREEN_COLUMNS),
        "palette.bin": b"".join(p.tobytes() for p in PALETTES),
    }
    for i, seg in enumerate(s.segments):
        files["sprite%d.bin" % i] = bytes(seg)
    for name, data in files.items():
        assert len(data) <= 65535, name
        with open(os.path.join(DATA, name), "wb") as f:
            f.write(data)

    with open(HEADER, "w") as f:
        f.write("/* Generated by tools/make_dragon_lake_art.py */\n"
                "#ifndef DRAGON_LAKE_ART_H\n#define DRAGON_LAKE_ART_H\n\n"
                "#include <stdint.h>\n\n")
        for k, v in (("SKY_ROWS", SKY_ROWS), ("WATER_ROWS", WATER_ROWS),
                     ("GROUND_ROWS", GROUND_ROWS), ("WORLD_WIDTH", WORLD),
                     ("LINE_EXTRA", SCREEN_COLUMNS),
                     ("PALETTE_COUNT", len(PALETTES)),
                     ("SPRITE_SEGMENTS", len(s.segments)),
                     ("SPRITE_COUNT", len(s.table)), ("ANGLES", ANGLES),
                     ("BODY_SIZES", len(SEGMENTS))):
            f.write("#define ART_%s %d\n" % (k, v))
        f.write("/* Distance between body segments per size, 1/16 pixels. */\n"
                "#define ART_SPACING { %s }\n" % ", ".join(map(str, SPACING)))
        for name, index in s.names:
            f.write("#define SPR_%s %d\n" % (name, index))
        for k, v in (("SCROLL", SCROLL_CHARS), ("SMALL", SMALL_CHARS),
                     ("LOGO", LOGO)):
            f.write('#define ART_%s_CHARS "%s"\n' % (k, v))
        f.write("\ntypedef struct {\n    uint8_t segment;\n"
                "    uint16_t offset;\n    uint8_t width, height;\n"
                "    uint8_t origin_x;\n"
                "    uint8_t origin_y;       /* letters: advance */\n"
                "} art_sprite_t;\n\n#ifdef ART_TABLES\n"
                "static const art_sprite_t art_sprites[] = {\n")
        for row in s.table:
            f.write("    { %d, %5d, %3d, %3d, %3d, %3d },\n" % row)
        f.write("};\n\n/* Per ground row: period in pixels, and speed "
                "relative to the front (8.8). */\n"
                "static const uint16_t art_ground_rows[][2] = {\n")
        for row, scale in zip(ground, scales):
            f.write("    { %3d, %3d },\n" % (len(row), round(scale * 256)))
        f.write("};\n\n/* One turn is 256 steps, amplitude 127. */\n"
                "static const int8_t art_sine[256] = {\n")
        table(f, np.round(127 * np.sin(np.arange(256) * np.pi / 128)))
        f.write("};\n\n/* Formations of the balls. */\n"
                "static const int8_t __far art_shapes[][64][3] = {\n")
        for shape in make_shapes():
            f.write("{\n")
            table(f, shape.flatten())
            f.write("},\n")
        f.write("};\n#endif\n\n#endif\n")

    print({k: len(v) for k, v in files.items()}, len(s.table), "sprites")
    if "--preview" in sys.argv:
        preview(sys.argv[sys.argv.index("--preview") + 1], sky, water, ground,
                s.images)


def table(f, values):
    values = [int(v) for v in values]
    for i in range(0, len(values), 12):
        f.write("    " + " ".join("%d," % v for v in values[i:i + 12]) + "\n")


def make_shapes():
    """Sphere, torus, double helix, cube frame and knot, 64 points each."""
    i = np.arange(64)
    turn = 2 * np.pi
    y = 1 - (i + .5) / 32
    r = np.sqrt(1 - y * y)
    a = i * np.pi * (3 - 5 ** .5)
    sphere = np.stack([r * np.cos(a), y, r * np.sin(a)], 1) * 46

    u, v = (i // 8) * turn / 8, (i % 8 + (i // 8 % 2) * .5) * turn / 8
    ring = 36 + 15 * np.cos(v)
    torus = np.stack([ring * np.cos(u), 15 * np.sin(v), ring * np.sin(u)], 1)

    k = i // 2
    a = k * turn / 13 + (i % 2) * np.pi
    helix = np.stack([(k - 15.5) * 4.1, 26 * np.cos(a), 26 * np.sin(a)], 1)

    corners = [np.array([x, y, z]) for x in (-1, 1) for y in (-1, 1)
               for z in (-1, 1)]
    points = list(corners)
    edges = [(p, q) for n, p in enumerate(corners) for q in corners[n + 1:]
             if abs(p - q).sum() == 2]
    for n, (p, q) in enumerate(edges):
        count = 5 if n < 8 else 4
        points += [p + (q - p) * (j + 1) / (count + 1) for j in range(count)]
    cube = np.array(points[:64]) * 33

    a = i * turn / 64
    knot = np.stack([(2 + np.cos(3 * a)) * np.cos(2 * a),
                     (2 + np.cos(3 * a)) * np.sin(2 * a),
                     np.sin(3 * a) * 1.3], 1) * 16
    return [np.round(s) for s in (sphere, torus, helix, cube, knot)]


def preview(path, sky, water, ground, images):
    top = np.vstack([sky[:, :640], water[:, :640],
                     np.array([np.resize(r, WORLD) for r in ground])])
    top = np.tile(top, (1, 2))[:, :640]
    sheet = np.zeros((400, 640), np.uint8)
    x = y = line = 0
    for img in images:
        h, w = img.shape
        if x + w > 640:
            x, y, line = 0, y + line + 1, 0
        if y + h > 400:
            break
        sheet[y:y + h, x:x + w] = img
        x, line = x + w + 1, max(line, h)
    parts = []
    for p in PALETTES:
        parts.append(np.vstack([(p.astype(int) * 255 // 63)[top]]))
    both = np.vstack([np.hstack(parts[:2]), np.hstack(parts[2:]),
                      np.hstack([(PALETTES[0].astype(int) * 255 // 63)[sheet],
                                 (PALETTES[1].astype(int) * 255 // 63)[sheet]
                                 ])])
    Image.fromarray(both.astype(np.uint8)).save(path)


if __name__ == "__main__":
    main()
