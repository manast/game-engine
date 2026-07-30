# Composite Actor System

## Purpose

Composite actors assemble up to eight independently animated sprite parts into
one logical actor. Use them for 32x32 characters built from 16x16 quadrants,
ships with exhaust, enemies with destructible parts, and bosses whose sections
need distinct frames or draw order.

The system owns:

- part offsets and render order;
- actor and per-part animation state;
- world-space or screen-space placement;
- visibility and clipping;
- independent background state for two render pages;
- masked, COLOR0, opaque, VRAM, and RAM sprite selection;
- integration with the sprite batch renderer.

Headers:

```c
#include <retro/composite_actor.h>
#include <retro/composite_types.h>
```

## Static Definitions

`retro_part_def_t` describes one reusable part. `retro_composite_def_t`
describes the complete actor and must remain alive as long as any instance uses
it.

```c
static const retro_part_def_t tank_parts[] = {
    { 0,  0, VRAM_SIZE_16x16, 1, 0,
      PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, 10,
      PART_DRAW_DEFAULT },
    { 16, 0, VRAM_SIZE_16x16, 1, 0,
      PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, 10,
      PART_DRAW_DEFAULT },
    { 0, 16, VRAM_SIZE_16x16, 1, 0,
      PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, 10,
      PART_DRAW_DEFAULT },
    { 16, 16, VRAM_SIZE_16x16, 1, 0,
      PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, 10,
      PART_DRAW_DEFAULT }
};

static const retro_composite_def_t tank_def = {
    "tank",
    tank_parts,
    4,
    32, 32,
    16, 16,
    { 0, 0, 0 }
};
```

Part flags select storage and behavior:

| Flag or mode | Meaning |
|--------------|---------|
| `PART_FLAG_OPTIONAL` | Part can be enabled or disabled at runtime |
| `PART_FLAG_ANIM_LOOP` | Default animation repeats |
| `PART_FLAG_ANIM_PINGPONG` | Default animation reverses at each end |
| `PART_FLAG_BEHIND` | Part sorts behind peers at the same Y |
| `PART_FLAG_COLOR0` | Color index zero is transparent; no explicit mask |
| `PART_FLAG_RAM_SPRITE` | Pixel source is a far RAM pointer |
| `PART_DRAW_OPAQUE` | Every source pixel is drawn, including color zero |

Masked VRAM parts use neither `PART_FLAG_COLOR0` nor
`PART_FLAG_RAM_SPRITE`. Opaque is a data guarantee: every reachable frame must
be completely solid.

## Initialization

Initialize the runtime instance, set its stride, then bind every part's pixel
source and two page-specific background stores.

```c
retro_composite_actor_t tank;

if (retro_composite_init(&tank, &tank_def, NULL) != 0) {
    /* Handle invalid definition. */
}

retro_composite_set_stride(&tank, screen_stride);
retro_composite_set_position(&tank, world_x, world_y);
```

Composite actors default to world coordinates. Use
`retro_composite_set_coord_mode()` with `ACTOR_COORD_SCREEN` for fixed UI or
screen-space effects.

## VRAM Parts

For a sprite stored in a VRAM cache, supply one shared sprite base and one
scratch address per render page:

```c
retro_composite_set_part_cache(&tank,
                               part_index,
                               sprite_cache,
                               page0_scratch,
                               page1_scratch);
```

The two scratch slots are mandatory for page flipping. Returning to a page two
frames later requires the background captured from that same page.

`retro_composite_bind_part()` and `retro_composite_bind_part_sheet()` can
combine cache lookup with scratch allocation when the game's VRAM layout uses
the corresponding allocators.

## RAM COLOR0 Parts

The production page-flipped demos keep COLOR0 pixels in plane-major RAM and
use per-page VRAM background slots:

```c
retro_composite_set_part_ram_vram_bg(&tank,
                                     part_index,
                                     quadrant_pixels,
                                     page0_background,
                                     page1_background);
```

Alternatively, `retro_composite_set_part_ram()` accepts two 320-byte far RAM
background buffers. Define RAM parts with both `PART_FLAG_RAM_SPRITE` and
`PART_FLAG_COLOR0`.

Convert disk-planar COLOR0 data once during loading:

```c
retro_sprite_planar_to_strided(source,
                               destination,
                               quadrant_count * 256U,
                               palette_offset);
```

The output is plane-major RAM data consumed by the batch renderer. Do not pass
row-major tiles or masked 320-byte sprite records to this path.

## Animation

Each animation state provides one `retro_part_anim_t` per part:

```c
static const retro_part_anim_t idle_parts[] = {
    { 0, 1, 0, 0 },
    { 0, 2, 4, PART_FLAG_ANIM_LOOP }
};

static const retro_anim_state_def_t states[] = {
    { "idle", idle_parts, 0, 0, 0, 0 }
};

static const retro_anim_set_t animations = {
    states,
    1,
    0
};
```

Pass `&animations` to `retro_composite_init()`. Change states with
`retro_composite_set_state()`, force one part with
`retro_composite_set_part_frame()`, and remove destructible parts with
`retro_composite_set_part_enabled()`.

The limits are eight parts and sixteen animation states per actor.

## Page-Aware Frame Order

For direct composite rendering, calculate and render the hidden page selected
by the owning page-flip system:

```c
retro_composite_update(&tank, render_page, &viewport, &tilemap);

retro_composite_restore(&tank, render_page);
stream_tiles_for_page(render_page);
retro_composite_save_backgrounds(&tank, render_page);
retro_composite_draw(&tank, render_page);
retro_composite_commit(&tank, render_page);
```

With multiple overlapping actors, restore in reverse draw order, then save all
actors before drawing any actor:

```text
restore actor N ... restore actor 0
stream fresh tiles
save actor 0 ... save actor N
draw actor 0 ... draw actor N
commit actor 0 ... commit actor N
```

`retro_composite_render()` combines save and draw for one actor. Use it only
when no later actor can overlap and capture that actor in its saved background.

Commit the page that was rendered, not the page currently displayed.

## Batch Rendering

Use the sprite batch renderer when composite parts share a frame with other
sprites. After `retro_composite_update()`, a simple page-aware path can call:

```c
retro_composite_add_to_batch(&tank, render_page, &batch);
```

Custom page layouts often calculate each part's new address themselves and
call `retro_composite_part_add_to_batch()`. That function keeps the old address
for restoration while accepting the new address, X offset, and vertical clip
for the current page.

When a part leaves the viewport or is disabled, call
`retro_composite_part_restore()` for each page whose background is still
saved. Execute the batch in the renderer's required restore, stream, save, and
draw order. See [Sprite Batch](SPRITE_BATCH.md) and
[Mode X Game Loop](MODEX_GAME_LOOP.md).

## Horizontal Mirroring

`retro_composite_set_flip()` and `retro_composite_set_part_flip()` mirror part
placement. Pixel mirroring still requires a compatible pixel source.

### Masked VRAM Parts

For masked VRAM parts, prepare a cache in the layout expected by
`modex_sprite_blit_aligned_mirror_strided()` and bind it explicitly:

```c
retro_composite_set_part_mirror(&tank, part_index, mirror_cache);
retro_composite_set_flip(&tank, 1, 0);
```

The composite renderer uses `mirror_cache` only when horizontal flip resolves
true. It falls back to the normal cache if no mirror address was bound.

Do not assume `VRAM_ASSET_SPRITE_MIRROR` currently produces this cache. The
asset manager's mirrored size, upload, and offset rules are internally
inconsistent and are not used by production demos.

### RAM COLOR0 Parts

For a 32x32 COLOR0 actor, precompute the opposite direction once:

```c
static uint8_t RETRO_FAR right_pixels[4][256];
static uint8_t RETRO_FAR left_pixels[4][256];

retro_sprite_planar_to_strided(source,
                               (uint8_t RETRO_FAR *)right_pixels,
                               4U * 256U,
                               0);
retro_sprite_mirror_32x32((const uint8_t RETRO_FAR *)right_pixels,
                          (uint8_t RETRO_FAR *)left_pixels);
```

Bind the four right- or left-facing quadrant pointers with
`retro_composite_set_part_ram_vram_bg()` when the facing state changes. The
mirroring helper swaps left/right quadrants and reverses pixels within each
quadrant. It does no per-frame VGA work.

## Opaque Parts

Set `draw_mode` to `PART_DRAW_OPAQUE` for a solid RAM or VRAM COLOR0-format
part. The batch renderer then uses the maskless opaque path. Keep these rules:

1. Every pixel in every frame is part of the sprite.
2. The source has 256 COLOR0-format bytes per 16x16 frame, not a 320-byte
   masked record.
3. Background save and restore still run normally.
4. A part that ever needs transparency must stay on the COLOR0 or masked path.

## Coordinate and Visibility Rules

- World-space actors subtract the viewport camera position.
- Screen-space actors ignore camera movement.
- Actor-wide flip mirrors part offsets within `bounding_width` and
  `bounding_height`.
- Each page stores its own VRAM address, clip rows, X offset, and saved flag.
- Call `retro_composite_invalidate_backgrounds()` if external drawing makes a
  page's saved backgrounds unusable.

## Practical Checklist

Before rendering a composite actor:

1. Keep its definition and animation tables alive.
2. Set the stride used by the owning VRAM layout.
3. Bind every visible part to a source and two page-specific backgrounds.
4. Use the correct masked, COLOR0, RAM, or opaque data contract.
5. Update the hidden page before building render work.
6. Restore in reverse order and save all overlapping sprites before drawing.
7. Commit only after the page is complete.
8. Restore both pages before permanently removing an actor.

Working references:

- `demos/modex_demo/src/demo_1942.c` for custom page-aware RAM composites;
- `demos/modex_demo/src/shmup_pageflip.c` for disk loading and RAM mirroring;
- `engine/include/retro/composite_actor.h` for the complete public API;
- `tests/test_composite_actor.c` for host-side lifecycle behavior.
