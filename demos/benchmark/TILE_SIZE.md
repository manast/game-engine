# Choosing a Mode X tile size

Use **16×16** as the general starting point for opaque scrolling maps. It
had the lowest average cost in these tests and divides both the 336-pixel
horizontal ring and the 256-row vertical ring evenly. The existing engine
tilemap already uses 16×16. The other shapes are benchmark variants.

**8×8** is useful when a whole row or column must arrive in one frame and
that frame is near its deadline. A 320-pixel vertical row cost 64.53 µs
with 8×8 or 108.39 µs with 16×16. The smaller row arrives twice as often.
With the same map extent, 8×8 also needs four times as many tile IDs.

For a dedicated horizontal game, narrow columns reduce the work on an
update frame. Short tiles do the same for vertical games. Skipstone's
[4×18 strips](../../games/skipstone/FLOPPY.md) are specific to its master
background, lake reflection and four-phase uploader.

## Running the benchmark

From the repository root, build with `bash build.sh bench`. Run
`build/bin/tilesize.exe` under DOS in a writable directory. To create a
1.44 MB data disk, run the following command and launch `TILESIZE` from
the disk after booting DOS.

```sh
python3 tools/make_floppy.py build/TILES.IMG build/bin/tilesize.exe
```

The program prints two representative cases and writes all 126 comparisons
to `TILES.CSV`. Run it on each target VGA card before committing to a frame
budget. The numbers below are from the web player's DOSBox at fixed cycle
settings. Cycle settings do not identify a physical CPU or a video bus.

## Work per scrolling pixel and cost of a complete edge

At 26,000 cycles, for one page. H160 means a 160-pixel-high column, V320
a 320-pixel-wide row. All times are in microseconds. The columns headed
µs/px divide the edge time by the distance scrolled before the next update,
which is the tile width for H and the tile height for V.

| Tile | H160 edge | H µs/px | V320 edge | V µs/px |
| --- | ---: | ---: | ---: | ---: |
| 4×8 | 28.43 | 7.11 | 75.29 | 9.41 |
| 4×16 | 25.70 | 6.43 | 124.60 | 7.79 |
| 4×18 | 25.63 | 6.41 | 136.89 | 7.61 |
| 8×8 | 46.86 | 5.86 | 64.53 | 8.07 |
| 8×16 | 44.14 | 5.52 | 113.77 | 7.11 |
| 8×18 | 44.35 | 5.54 | 126.13 | 7.01 |
| 16×8 | 83.74 | 5.23 | 59.16 | 7.40 |
| 16×16 | 81.09 | 5.07 | 108.39 | 6.77 |
| 16×18 | 81.78 | 5.11 | 120.69 | 6.71 |

## Results across playfield sizes

The three average columns show µs per 1,000 newly exposed pixels. For each
case, divide the complete edge time by the requested span times the tile's
scroll distance, then multiply by 1,000. Extra pixels copied for padding and
the mirror count as overhead. Average the spans in each direction and give
each direction half the weight. This is one way of comparing mixed workloads.
A game with one scrolling direction should use the cases for that direction.

The last two columns show the largest median update in µs over all 14 spans
at 26,000 cycles. A group is the largest batch of whole tiles when the edge
is spread evenly across updates at two pixels per page update. For example,
a 16×16 column covering 160 rows needs ten tiles. Spread across eight updates,
the busiest one copies two tiles. This option requires enough off-screen space
and advance knowledge of scrolling. It includes a new VGA setup per group.

| Tile | 26,000 avg | 6,000 avg | 4,000 avg | Largest edge | Largest group |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4×8 | 37.45 | 153.31 | 228.20 | 89.47 | 25.77 |
| 4×16 | 33.26 | 135.86 | 202.18 | 148.55 | 22.56 |
| 4×18 | 32.94 | 134.59 | 200.30 | 163.36 | 22.77 |
| 8×8 | 31.16 | 129.87 | 193.78 | 76.55 | 22.56 |
| 8×16 | 29.05 | 121.44 | 181.29 | 135.63 | 20.95 |
| 8×18 | 28.97 | 121.14 | 180.86 | 150.44 | 22.77 |
| 16×8 | 28.04 | 118.16 | 176.59 | 103.57 | 20.95 |
| 16×16 | 26.96 | 114.23 | 170.84 | 129.14 | 20.11 |
| 16×18 | 26.99 | 114.43 | 171.15 | 143.94 | 21.93 |

## What the timer covers

- Horizontal spans are 72, 124, 128, 136, 144, 160, 168, 176, 192 and 200
  rows. Each packed source feeds two destinations at stride 168 with one
  VGA read per four pixels. The mirror starts 84 addresses after the primary.
- Vertical spans are 320, 336, 352 and 384 pixels. Interleaved sources and
  destination use stride 256. A separate readback tests the 64 KiB wrap.
- Each variant uses the same unrolled assembly pattern, contiguous synthetic
  8-bit map IDs in traversal order, 128 cached tiles and a 16-bit address
  table. Every call includes map and address lookups, setting all planes,
  switching to Write Mode 1, copying whole tiles and restoring Write Mode 0.
  Each case checks every copied pixel in all four planes against a CPU model.
- The timer measures seven batches of twelve updates. The median batch time
  divided by twelve is `edge_us` or `group_us`. The latter times the largest
  group in isolation. `us_per_pixel` uses the full edge time. Results exclude
  asset loading, cache replacement, collision, sprites, page flips and VBlank.
  They describe the benchmark kernels. Production games have their own map
  organization, blitters and frame schedules.
