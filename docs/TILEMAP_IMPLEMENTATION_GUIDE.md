# Mode 0Dh Tilemap Implementation

## Purpose

The files under `engine/src/tilemap/` implement the legacy 16-color
`retro/tilemap.h` API. They are separate from the production Mode X files under
`engine/src/modex/`.

This page records what the source does today and the gaps that matter before
changing or extending it. It is not a Mode X design guide.

## Ownership Map

| File | Responsibility |
|------|----------------|
| `engine/include/retro/tilemap.h` | Public Mode 0Dh types and functions |
| `engine/src/tilemap/tilemap.c` | Allocation, mode selection, CRTC stride, initial uploads |
| `engine/src/tilemap/tilemap_validate.c` | Dimension validation and mode recommendation |
| `engine/src/tilemap/tilemap_cache.c` | Planar conversion, upload, and cache offsets |
| `engine/src/tilemap/tilemap_draw.c` | Initial fill and dirty-tile redraw |
| `engine/src/tilemap/tilemap_horizontal.c` | Mirrored horizontal circular buffer |
| `engine/src/tilemap/tilemap_vertical.c` | Partial vertical update implementation |
| `engine/src/tilemap/tilemap_scroll.c` | Scroll state, CRTC/Pel Pan apply, update dispatch |

## Implemented Horizontal Layout

`tilemap_calculate_layout()` initializes horizontal mode with:

```text
stride             84 bytes
primary region     bytes 0-41
mirror region      bytes 42-83
buffer columns     21 tiles
buffer rows        14 tiles
cache base         0xF000
cache slots        128 planar tiles
```

The cache occupies 32 CPU-visible addresses per tile because the four 32-byte
planes share the same address range. Tile graphics are uploaded one VGA plane
at a time.

The mirror permits a 40-byte visible scanline to start near the end of the
42-byte logical row without reading the next scanline. New columns are copied
to both the primary and mirror regions.

## Horizontal Update Path

The public lifecycle reaches these internal operations:

```text
retro_tilemap_create()
  -> retro_tilemap_validate()
  -> tilemap_calculate_layout()
  -> retro_tilemap_upload_tile()

retro_tilemap_draw_full()
  -> tilemap_fill_buffer()

retro_tilemap_update()
  -> tilemap_update_scroll()
  -> tilemap_draw_column() / tilemap_draw_row_at_vram()

retro_tilemap_apply_scroll()
  -> retro_vga_set_scroll()
```

`retro_tilemap_apply_scroll()` is the synchronized display-register step. The
caller remains responsible for entering VBlank first.

## Known Contract Mismatches

These are current source limitations, not supported alternatives:

1. `retro/tilemap.h` describes horizontal mode as stride 42 in several places,
   while `tilemap_calculate_layout()` initializes stride 84.
2. `retro_tilemap_validate()` calculates some horizontal capacity values using
   42 bytes even though the runtime layout uses 84 bytes.
3. The validator can recommend `RETRO_SCROLL_MODE_VERTICAL` for a narrow, tall
   map.
4. `retro_tilemap_draw_full()` has no vertical fill implementation.
5. `retro_tilemap_update()` does not dispatch to `tilemap_update_vertical()`.
6. The public header describes ownership of source tile data imprecisely. The
   implementation uploads graphics during create but retains the caller-owned
   `map_data` pointer.

Until these are fixed together, reject any created instance whose mode is not
`RETRO_SCROLL_MODE_HORIZONTAL`.

## Safe Extension Order

To complete vertical Mode 0Dh support:

1. Define one verified stride, visible/slack width, circular row count, and
   cache layout.
2. Make the public header, validator, allocator, cache offsets, initial fill,
   update dispatch, CRTC calculation, and demos use that same layout.
3. Implement the vertical initial fill before enabling vertical selection.
4. Connect and test the vertical update path in `retro_tilemap_update()`.
5. Add host tests for selection and address calculations.
6. Add a DOSBox visual test that crosses the 64 KB address wrap.
7. Verify that cache columns can never enter the displayed window.

Do not copy the Mode X stride-256 interleaved-cache implementation directly.
Mode 0Dh uses eight pixels per address byte and Pel Pan values 0-7; Mode X uses
four pixels per address and Pel Pan values 0-3.

## Recommended New-Game Path

New 256-color games should initialize `retro_modex_tilemap_t` through
`retro_modex_tilemap_init()` with a layout owned by the game or demo. See:

- [Mode X Scrolling](MODE_X_SCROLLING.md) for stride 168 and stride 256;
- [Mode X Game Loop](MODEX_GAME_LOOP.md) for frame ordering;
- [Dual Scrolling Summary](DUAL_SCROLLING_SUMMARY.md) for architecture choice;
- [Demo Guide](DEMO_GUIDE.md) for working source references.
