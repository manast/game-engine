# Dual Scrolling Architecture

## Scope

The engine has two production Mode X scrolling layouts for 320x200x256 games.
Choose the layout from the game's dominant scroll direction and configure
`retro_modex_tilemap_t` explicitly. The owning demo is the authority for its
VRAM map and frame order.

Do not confuse these Mode X paths with `retro/tilemap.h`. That header belongs
to the separate 16-color Mode 0Dh subsystem, whose 42-byte and 80-byte strides
are not interchangeable with Mode X addresses, assets, or blitters.

## Current Mode X Layouts

| Property | Horizontal | Vertical |
|----------|------------|----------|
| Reference | [`test_tilemap.c`](../demos/modex_demo/src/test_tilemap.c) | [`shmup_demo2.c`](../demos/modex_demo/src/shmup_demo2.c) |
| Screen stride | 168 bytes | 256 bytes |
| Visible/slack width | 84-byte primary region plus an 84-byte mirror | 96 bytes: 320 visible pixels plus 64 pixels of slack |
| Circular buffer | 21 tile columns | 256 pixel rows, or 16 tile rows |
| Unlimited axis | Horizontal | Vertical |
| Constrained axis | Map and VRAM-layout dependent vertical range | Narrow map, normally 22 tiles with 32-pixel side slack |
| Cache placement | Packed region above the scroll buffer | Interleaved in columns 96-255 of each 256-byte row |
| Typical game | Platformer or side scroller | Vertical shooter |

## Horizontal Mode

A horizontal Mode X scroller uses a 21-tile, 336-pixel circular row. Each
84-byte primary row is duplicated immediately into an 84-byte mirror:

```text
168-byte row
+------------------------------+------------------------------+
| bytes 0-83: primary          | bytes 84-167: mirror         |
| 21 tiles / 336 pixels        | copy of the primary region   |
+------------------------------+------------------------------+
```

The mirror lets the VGA read an 80-byte visible window near the circular
boundary without crossing into the next scanline. Tile streaming updates both
the changed primary column and its mirror.

The reference demo uses these core values:

```c
#define SCREEN_STRIDE 168
#define TILES_X       21
#define PRIMARY_BYTES 84
#define TILE_STRIDE_B 64
```

Cache, sprite, and background-save addresses are part of the owning game's
VRAM plan. Recalculate all of them before changing map height, cache size, or
split-screen ownership.

## Vertical Mode

The vertical Mode X layout uses a 256-byte stride. The first 96 bytes of each
row provide a 384-pixel display region; columns 96-255 hold interleaved tile,
sprite, and scratch data.

```text
256-byte row
+------------------------------+---------------------------------------+
| bytes 0-95: display + slack  | bytes 96-255: interleaved cache       |
| 384 pixels                   | never selected as visible columns     |
+------------------------------+---------------------------------------+
```

A 256-row circular buffer occupies exactly one 64 KB CPU-visible VGA address
space:

$$
256\ \text{bytes per row} \times 256\ \text{rows} = 65{,}536\ \text{bytes}
$$

This gives natural vertical address wrapping while the cache remains in the
unused columns of every row. The reference demo uses a 22-tile-wide map inside
the 24-tile display/slack region.

```c
#define SCREEN_STRIDE     256
#define VISIBLE_BYTES     96
#define TILES_X           24
#define BUFFER_PIXEL_ROWS 256
#define TILE_CACHE        0x0060
```

Interleaved assets advance by the screen stride between source rows. Use the
strided cache and blitter APIs used by `shmup_demo2.c`; packed horizontal-cache
addresses cannot be substituted directly.

## Selection Rules

Choose horizontal mode when the world is wide and its vertical range fits the
planned scroll buffer and cache. Choose vertical mode when the world is tall
and can remain narrow enough for the 384-pixel display/slack region.

For a large world in both dimensions, use rooms, area transitions, or a new
explicit VRAM layout. There is no generic Mode X layout that provides unlimited
scrolling on both axes while also preserving the current cache and sprite
contracts.

## Frame Ownership

Both layouts can be used by a single-page renderer, and specialized demos may
build page-aware variants. Rendering mode is a separate decision from scroll
direction.

For the canonical single-page order:

1. Poll input and update gameplay.
2. Set the new tilemap scroll state.
3. Wait for VBlank.
4. Apply CRTC start address and Pel Pan during VBlank.
5. Stream newly exposed tiles only after applying the scroll.
6. Restore, save, and draw sprites according to the owning demo's beam order.
7. Commit tilemap and sprite frame state.

A page-flipped or hybrid game instead completes the hidden page before
presentation and must keep independent per-page tile and sprite state. See the
[Render Pipeline](RENDER_PIPELINE.md) and [Parallax Demo](PARALLAX_DEMO.md).

## API Boundary

Use these APIs for current 256-color Mode X games:

- [`retro/modex_tilemap.h`](../engine/include/retro/modex_tilemap.h) for tilemap state, scrolling, streaming, and sprite address calculations.
- [`retro/modex_blit.h`](../engine/include/retro/modex_blit.h) for packed and interleaved tile transfers.
- [`retro/vram_assets.h`](../engine/include/retro/vram_assets.h) and [`retro/vram_cache.h`](../engine/include/retro/vram_cache.h) for cache ownership.
- [`retro/pageflip.h`](../engine/include/retro/pageflip.h) for custom page-aware layouts.

The legacy [`retro/tilemap.h`](../engine/include/retro/tilemap.h) API targets
Mode 0Dh. Its implementation exists under `engine/src/tilemap/`, but it is not
the starting point for the Mode X demos documented above.

## Related Reading

- [Mode X Architecture](MODEX_ARCHITECTURE.md)
- [Mode X Scrolling](MODE_X_SCROLLING.md)
- [Mode X Game Loop](MODEX_GAME_LOOP.md)
- [VRAM Cache](VRAM_CACHE.md)
- [Game Authoring Guide](GAME_AUTHORING_GUIDE.md)
