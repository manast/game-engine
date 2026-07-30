# Mode X Graphics Design

## Purpose

This document gives the lower-level design background for the current Mode X
renderer. Public headers and working demos are authoritative when an older
design note disagrees with them.

## Addressing Model

Mode X is a 256-color unchained VGA mode. The CPU sees one 64 KB address space,
while VGA Read Map Select and Map Mask choose among four planes. For the
standard 80-byte stride:

```text
plane  = x & 3
offset = y * 80 + (x >> 2)
```

The same formula uses the owning layout's stride for scrolling or custom page
maps. One address contains one pixel from each plane, so a 16x16 planar image
contains 64 address bytes per plane and 256 source bytes in total.

## Initialization Ownership

Use the standard initializer for the built-in 320x200 or 320x240 two-page
layout:

```c
retro_modex_error_t error;

error = retro_modex_init(MODEX_HEIGHT_200, NULL);
```

Use the extended initializer when the game owns a custom stride and VRAM map:

```c
error = retro_modex_init_ex(MODEX_HEIGHT_200, 256, NULL);
```

`retro_modex_init_ex()` configures Mode X and the CRTC stride; it does not prove
that the caller's pages, cache, scratch, split screen, and tile buffer are
non-overlapping. The owning game must calculate that layout.

`retro_game_init()` is a higher-level alternative for common single-page
static, horizontal, and vertical configurations. Do not combine its ownership
with manual Mode X and keyboard initialization.

## Presentation Architectures

The engine supports several presentation strategies. None is globally
preferred; the VRAM budget and frame contract decide.

| Strategy | Ownership | Reference |
|----------|-----------|-----------|
| Standard two-page drawing | Built-in pages from `retro_modex_init()` | `demos/starter_game/src/main.c` |
| Single-page raster-aware scrolling | Restore, stream, save, and draw before the beam | `demos/modex_demo/src/test_tilemap.c` |
| Explicit page-flipped scrolling | Independent tile and sprite state per page | `demos/modex_demo/src/demo_1942.c` |
| Hybrid page flip plus fixed split | Page-flipped upper field and Line Compare lower bands | `demos/modex_demo/src/parallax_demo.c` |

Page flipping prevents presentation of a partially rendered page, but it does
not make old page contents clean. Restore prior sprites or redraw their
backgrounds before presenting that page again.

## Sprite Data Contracts

The optimized renderer has three distinct transparency contracts:

| Contract | Meaning | Typical API |
|----------|---------|-------------|
| Masked | Explicit mask controls covered pixels | `modex_sprite_blit_aligned()` |
| COLOR0 | Palette index zero is transparent | `retro_sprite_batch_add_ram()` |
| Opaque | Every pixel is copied, including index zero | `retro_sprite_batch_add_opaque()` |

These contracts are not flags that can be exchanged on the same cache data.
The source layout and blitter must agree. Fully solid parts should use the
opaque path; sprites with holes or transparent borders must use masked or
COLOR0 rendering.

For arbitrary X positions, use the precise sprite and background helpers in
`retro/modex_sprite_blit.h` or the sprite batch. Aligned sprites remain the
fastest path because they avoid cross-address spill handling.

## Page Flipping

For the default stride-256 page map:

```c
retro_pageflip_t pageflip;

retro_pageflip_init(&pageflip, 256, 256);

while (running) {
    int draw_page = retro_pageflip_get_draw_page(&pageflip);

    render_hidden_page(draw_page);
    retro_pageflip_flip(&pageflip, scroll_x, scroll_y);
}
```

Custom layouts use `retro_pageflip_init_custom()`. Each rendered page needs
its own tile streaming trackers, sprite addresses, background slots, and drawn
flags.

## Hardware State Rules

1. Apply display start and logical Pel Pan during VBlank.
2. Keep Graphics Controller Mode bit 6 set in 256-color Mode X.
3. Restore the expected write mode and plane selection after low-level VGA
   operations.
4. Use Write Mode 1 for VRAM-to-VRAM background and tile copies.
5. Treat every custom stride or split position as a complete VRAM redesign.
6. Keep 16-bit code and data segments below 64 KB.

## Current API Map

- `retro/modex.h`: initialization, standard pages, simple primitives, and the
  high-level sprite registry.
- `retro/modex_tilemap.h`: current Mode X scrolling and page-aware streaming.
- `retro/modex_sprite_blit.h`: optimized sprite upload, draw, and background
  primitives.
- `retro/sprite_batch.h`: batched restore, save, masked, COLOR0, and opaque
  rendering.
- `retro/pageflip.h`: explicit page ownership and presentation.
- `retro/vram_assets.h` and `retro/vram_cache.h`: asset and scratch ownership.

Continue with [Mode X Scrolling](MODE_X_SCROLLING.md),
[Sprite Blitting](MODEX_SPRITE_BLITTING.md), and the
[Render Pipeline](RENDER_PIPELINE.md).
