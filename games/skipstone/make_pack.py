"""Packs everything in data/ into skip.pak, which the build appends to the program:

    python3 games/skipstone/make_pack.py

make_art.py runs it at its end. Run it yourself after make_music.py or
make_effects.py. It also writes src/packed.h for the loader and src/sky.asm
for the sky streamer. Use `--check` to verify all three outputs.
Add `--budget build/bin/skip.exe` to check the built game against one disk.

  data/label.bin     the picture for the start: a palette, then 320x200 pixels
  data/shared        sprites, shapes and effects that are always in memory
  data/stage1 ...    sky, scene, shapes, tune, sprites and second panorama
  data/stage5..8/demo.bin    two boss arenas with a padded lake
  data/ending.bin    two palettes, 512x200 harbour and the epilogue sprites

Each crossing and each reel has a contiguous run of entries. The campaign
skips the four reels when reading the ending.
"""
import argparse, glob, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'tools'))
import pack_assets
from make_floppy import FREE as DISK
from ring_strips import pack_strips

TARGET_STAGES = 8
TILE_BASE = 0xAD00      # after the two pages, master and streaming margin
TILE_BLOCK = 18432      # 256 planar 4x18 strips, loaded using the lake buffer
REACH_CHUNKS = 8


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def numbered(folder, name):
    return [read(f) for f in sorted(glob.glob(f'{folder}/{name}?.bin'))]


def pack_water(scene, art):
    """Precompute the original integer ripple shading for every sky index."""
    light = scene[:256]
    ripples = scene[256:art['WATER_BYTES']]
    if len(ripples) != 128 * art['WATER_ROWS'] or len(ripples) % 256:
        raise ValueError('Water table must end at a 256-byte boundary')
    stone = 24 * 8
    first = art['WATER_FIRST']

    def shade(value, ripple):
        if value < stone:
            level = min(stone - 1, max(0, value + ripple))
        else:
            level = min(255, max(stone, value + (ripple >> 1)))
        return first + (level >> 3)

    # Each ripple byte becomes the high byte of a lookup address. The
    # reflected pixel supplies the low byte, including for the stone ramp.
    pages = {}
    high = {}
    for r in sorted(set(ripples)):
        delta = r if r < 128 else r - 256
        page = bytes(shade(v, delta) for v in light)
        high[r] = pages.setdefault(page, len(ripples) // 256 + len(pages))
    water = bytes(high[r] for r in ripples) + b''.join(pages)
    if len(water) >= 65536:
        raise ValueError('Water table exceeds one segment')
    return water


def pack_sky(skies, scene, reach, art):
    """Keep the lake's source rows in RAM and cache four-pixel strips in VGA."""
    width = 4 * art['CHUNK_BYTES']
    height, chunks = art['SKY_ROWS'], art['CHUNKS']
    start = art['WATER_BYTES'] + 2 * art['GROUND_MOST']
    mirror = scene[start:start + art['WATER_ROWS']]
    if len(mirror) != art['WATER_ROWS']:
        raise ValueError('Incomplete reflection row table')
    # move_floor wraps once after subtracting the centre and the VGA
    # alignment (up to three bytes and three pixels). See scene_t.
    count = scene[start + len(mirror) + 5 * 7]
    if not art['GROUND_ROWS'] <= count <= art['GROUND_MOST']:
        raise ValueError('Invalid number of floor rows')
    periods = struct.unpack_from(f'<{count}H', scene, art['WATER_BYTES'])
    if any(p % 4 or p < 160 + 15 or p >= 32768 for p in periods):
        raise ValueError('Floor periods must be aligned and fit the signed wrap')
    raw = b''.join(skies)
    count = height * chunks
    numbers = struct.unpack_from(f'<{count}H', scene, len(scene) - 2 * count)
    rows = [raw[i * width:(i + 1) * width] for i in numbers]
    if any(len(row) != width for row in rows):
        raise ValueError('Bad sky row index')

    packed = pack_strips(rows, height, mirror, TILE_BASE, TILE_BLOCK)
    row_bytes = 500 * width
    skies = [packed.ram[i:i + row_bytes] for i in range(0, len(packed.ram), row_bytes)]
    # The two locations share one bank. Stage five also uses this
    # area for planar tiles during the descent and ascent.
    later = pack_reach(reach, width, height, mirror, chunks)
    skies[0] = skies[0].ljust(len(later.ram), b'\0')
    # Keep the word map after the ground texture. The row index is freed at load.
    scene = scene[art['WATER_BYTES']:-2 * count]
    scene += bytes(len(scene) & 1) + packed.offsets + packed.row_ids
    return skies, scene, packed, later


def pack_reach(reach, width, height, mirror, chunks):
    if len(reach) != width * height * REACH_CHUNKS or chunks < REACH_CHUNKS:
        raise ValueError('Expected eight chunks for the second panorama')
    later = pack_strips([reach[i:i + width] for i in range(0, len(reach), width)],
                        height, mirror, TILE_BASE, TILE_BLOCK)
    if len(later.ram) > 500 * width or len(later.offsets + later.row_ids) > TILE_BLOCK:
        raise ValueError('Second panorama does not fit the existing row or scratch memory')
    return later


def attract_sheets(sheets, ids, limit, stage):
    """Build a sequential subset for both fights. The regular enemies
    stay on disk. Preserve the projectile numbers and the two boss masks."""
    packed = [bytearray()]
    for sheet in sheets:
        i = 0
        while sheet[i:i+2] != b'\xff\xff':
            key, w, h = struct.unpack_from('<HBB', sheet, i)
            end = i + 8 + w*h
            enemy = ids['SPR_LATE_FOE'] <= key < ids['SPR_LATE_BOSS']
            lift = stage == 5 and ids['SPR_LIFT_WEIGHT'] <= key <= ids['SPR_LIFT_RIGHT']
            if not enemy and not lift:
                if len(packed[-1]) + end-i + 2 > limit:
                    packed.append(bytearray())
                packed[-1].extend(sheet[i:end])
            i = end
    return [bytes(buf)+b'\xff\xff' for buf in packed]


def collect(out):
    """All entries, and the text of packed.h."""
    data = os.path.join(out, 'data')
    art = {k: int(v) for k, v in re.findall(r'#define ART_(\w+) (\d+)',
                                         read(os.path.join(out, 'src', 'art.h')).decode())}
    ids = {k: int(v) for k, v in re.findall(r'#define (\w+) (\d+)',
                                         read(os.path.join(out, 'src', 'newart.h')).decode())}
    layout = None
    label = read(f'{data}/label.bin')
    # The first track doubles as title music. Read it once, ahead of the logo.
    entries = [(read(f'{data}/stage1/tune.rad'), 0), (label[:768], 0)] + [(label[i:i + 32000], 320) for i in (768, 32768)]
    stages, reels = [], []
    shared = len(entries)
    shared_shapes = read(f'{data}/shared/shapes.bin')
    sheets = numbered(f'{data}/shared', 'sprites')
    entries += [(read(f'{data}/shared/effects.pcm'), 1)]
    entries += [(s, 0) for s in sheets]
    entries.append((shared_shapes, 0))
    shapes = tunes = 0
    for folder in sorted(glob.glob(f'{data}/stage*'), key=lambda f: int(f.rsplit('stage')[-1])):
        skies, foes = numbered(folder, 'sky'), numbered(folder, 'sprites')
        shape, tune = read(f'{folder}/shapes.bin'), read(f'{folder}/tune.rad')
        scene = read(f'{folder}/scene.bin')
        water = pack_water(scene, art)
        cave = len(stages) + 1 == 5
        if cave:
            # The gallery replaces the lift tiles in the same 64K bank.
            start = art['WATER_BYTES'] + 2 * art['GROUND_MOST']
            gallery = pack_reach(read(f'{folder}/gallery.bin'), 4 * art['CHUNK_BYTES'],
                                 art['SKY_ROWS'], scene[start:start + art['WATER_ROWS']],
                                 art['CHUNKS'])
        reach = read(f'{folder}/reach.bin')
        skies, scene, sky, later = pack_sky(skies, scene, reach, art)
        if cave:
            skies[0] = skies[0].ljust(64000, b'\0')
        current, step = sky.assembly('sky'), sky.step
        if layout is not None and current != layout:
            raise ValueError('All stages must share the same reflection rows')
        layout = current
        first = len(entries)
        entries += [(s, 4 * art['CHUNK_BYTES']) for s in skies]
        entries += [(water, 256), (scene, 0), (shape, 0)] + [(s, 0) for s in foes]
        track = 0
        if stages:
            track = len(entries)
            entries.append((tune, 0))
        stages.append((first, len(skies), len(foes), track, len(entries),
                       len(sky.blocks), len(later.blocks)))
        entries += [(s, step) for s in sky.blocks]
        if cave:
            dive = read(f'{folder}/dive.bin')
            screen = art['SKY_ROWS'] + art['WATER_ROWS'] + art['GROUND_ROWS']
            size = 42*2*((2*1280+screen)//8)
            tiles = dive[size:]
            if not 0 < len(tiles) <= 64000 or len(tiles)%64 or any(
                    a%64 or a >= len(tiles) for a, in struct.iter_unpack('<H', dive[:size])):
                raise ValueError('Invalid lift tile or map')
            entries += [(tiles, 8), (dive[:size], 84)]
        entries += [(later.ram, 4 * art['CHUNK_BYTES']), (later.offsets + later.row_ids, 0)]
        entries += [(s, step) for s in later.blocks]
        if cave:
            gallery_entry = len(entries)
            entries += [(gallery.ram, 4 * art['CHUNK_BYTES']),
                        (gallery.offsets + gallery.row_ids, 0)]
            entries += [(s, step) for s in gallery.blocks]
        shapes, tunes = max(shapes, len(shape)), max(tunes, len(tune))
        if len(stages) >= 5:
            demo = read(f'{folder}/demo.bin')
            size = 384*104 + 448*52
            if len(demo) != 2*size:
                raise ValueError('Expected two attract arenas')
            # Keep scene_t, two lighting states and the campaign floor.
            # The strip and reflection maps are unused in a framed shot.
            base = 2*art['GROUND_MOST'] + art['WATER_ROWS'] + 5*7 + 2
            if scene[base-1] != 4:
                raise ValueError('Expected four lighting states')
            stop = len(scene) - len(sky.offsets) - len(sky.row_ids)
            deck = scene[:base-1] + bytes([2]) + scene[base:base+768] + scene[base+3*768:stop]
            if len(deck) > art['SHEET_BYTES']:
                raise ValueError('Reel floor exceeds the sheet buffer')
            actors = attract_sheets(foes, ids, art['SHEET_BYTES'], len(stages))
            reels.append([(demo[:size], 384), (demo[size:], 384), (shape, 0)] +
                         [(s,0) for s in actors] + [(tune,0), (deck,0)])
    # Keep each reel sequential, independent of the playable locations.
    reel_at = []
    for group in reels:
        reel_at.append((len(entries), len(group)-5))
        entries.extend(group)
    ending = read(f'{data}/ending.bin')
    first_end = len(entries)
    half = 512 * 100
    end = 1536 + 2 * half
    if not 0 < len(ending) - end <= art['SHEET_BYTES']:
        raise ValueError('Invalid ending panorama or sprite sheet')
    entries += [(ending[:1536], 0), (ending[1536:1536+half], 512),
                (ending[1536+half:end], 512), (ending[end:], 0)]
    if len(stages) != TARGET_STAGES or len(entries) > 255:
        raise ValueError('Expected eight crossings and byte-sized pack indices')
    # Shape 0 is no shape.
    header = f'''/* Generated by make_pack.py */
#define PACK_ENTRIES {len(entries)}
#define PACK_ENDING {first_end}
#define PACK_GALLERY {gallery_entry}
#define GALLERY_BLOCKS {len(gallery.blocks)}
#define DEMO_REELS {len(reels)}
#define PACK_TITLE 0          /* first crossing and title tune */
#define PACK_LABEL 1          /* palette, upper and lower half */
#define PACK_SHARED {shared}         /* effects, sheets, then the shared shapes */
#define PACK_SHARED_SHEETS {len(sheets)}
#define STAGES {len(stages)}
#define SHAPE_WORDS {1 + (len(shared_shapes) + shapes) // 2}
#define TUNE_MOST {tunes}
#define SKIES_MOST {max(s[1] for s in stages)}
#define SKY_TILE_BASE {TILE_BASE}U
#define SKY_TILE_BLOCK {TILE_BLOCK}U
#define SKY_STEP {step}
#define REACH_CHUNKS {REACH_CHUNKS}
#ifdef PACK_TABLES
static const struct {{ uint8_t first, sheets; }} pack_reels[DEMO_REELS] = {{
''' + ''.join('    { %d, %d },\n' % r for r in reel_at) + '''};
/* The first stage shares the title track. */
static const struct { uint8_t first, skies, sheets, tune, tiles, blocks, later; } pack_stages[STAGES] = {
''' + ''.join('    { %d, %d, %d, %d, %d, %d, %d },\n' % s for s in stages) + '};\n#endif\n'
    return entries, stages, header, layout, reel_at[0][0]


def disk_budget(program, pack):
    """Reserve a cluster for scores. Account for the entire DOS executable."""
    data = read(program)
    if not data.endswith(pack):
        print('Rebuild Skipstone first. The executable contains a different pack.')
        return 1
    free = DISK - 512 - ((len(data) + 511) // 512) * 512
    print(f'{len(data):,} bytes in the executable, {free:,} free after scores')
    return int(free < 0)


def main(out=HERE, check=False, budget=None):
    entries, stages, header, layout, first_demo = collect(out)
    path = os.path.join(out, 'data', 'skip.pak')
    generated = {'packed.h': header, 'sky.asm': layout}
    if check or budget:
        pack = read(path)
        same = pack_assets.read_pack(pack) == [e for e, _ in entries]
        same = same and all(read(os.path.join(out, 'src', k)) == v.encode()
                            for k, v in generated.items())
        print('Skipstone pack and headers are up to date' if same else 'Run make_pack.py')
        if not same:
            return 1
        return disk_budget(budget, pack) if budget else 0
    if not pack_assets.zopfli:
        print('Without the zopfli module the pack gets larger: pip install zopfli')
    sizes = pack_assets.write_pack(path, entries)
    for name, text in generated.items():
        with open(os.path.join(out, 'src', name), 'w') as f:
            f.write(text)
    ends = [s[0] for s in stages] + [first_demo]
    show = lambda name, a, b: print('%-8s %7d -> %7d bytes' % (
        name, sum(len(e) for e, _ in entries[a:b]), sum(sizes[a:b])))
    show('shared', 0, ends[0])
    for i in range(len(stages)):
        show(f'stage {i + 1}', ends[i], ends[i + 1])
    show('demos', ends[-1], len(entries)-4)
    show('ending', len(entries)-4, len(entries))
    size = os.path.getsize(path)
    print('skip.pak has %d bytes, a diskette %d' % (size, DISK))
    return 0


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Build or verify the Skipstone asset pack.')
    parser.add_argument('--check', action='store_true', help='verify generated files')
    parser.add_argument('--budget', metavar='EXE', help='verify files and report disk space')
    sys.exit(main(**vars(parser.parse_args())))
