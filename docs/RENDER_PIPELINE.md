# Render Pipeline System

## Overview

The Render Pipeline provides a **generic, testable page-flip sprite rendering system** that handles the critical render order required for glitch-free visuals:

1. **RESTORE** backgrounds (erase sprites from 2 frames ago)
2. **STREAM** tiles if scroll changed (draw new tiles)
3. **SAVE ALL** backgrounds (capture fresh tile data - all saves before any draws!)
4. **DRAW ALL** sprites in layer order (lower layers first)

This order ensures:
- Sprites are properly erased (no trails)
- New tiles aren't overwritten by stale background restores
- Overlapping sprites don't capture each other in background saves
- Fresh backgrounds capture only tile data

## Why This Order Matters

### Restore → Stream → Save → Draw

In page-flipped rendering, each page shows content from 2 frames ago. The naive order (stream → restore → save → draw) causes flickering because:

1. Tiles are streamed with new data
2. Old backgrounds (containing old tile data) are restored **over** the new tiles
3. This corrupts the freshly streamed tiles

The correct order (restore → stream → save → draw) ensures:
- Old sprites are erased first (revealing old tiles)
- New tiles are drawn over the erased areas
- New backgrounds capture the fresh tile data

### Save ALL Before Draw ANY

A subtle but critical detail: we must save **all** backgrounds before drawing **any** sprite. If we interleave saves and draws per-sprite:

```
❌ WRONG: save A, draw A, save B, draw B
   - If A and B overlap, B's background captures A's drawn pixels!
   - This causes trails when sprites move apart

✓ CORRECT: save A, save B, draw A, draw B
   - All backgrounds capture only tile data
   - No sprite captures another sprite
```

This is particularly important for composite sprites (e.g., player ship + exhaust flame) where parts overlap.

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/render_pipeline.h` | API header with full documentation |
| `engine/src/render/render_pipeline.c` | Implementation |
| `tests/test_render_pipeline.c` | Unit tests (14 tests) |

## Quick Start

```c
#include <retro/render_pipeline.h>

/* Initialization (once) */
retro_pageflip_t pageflip;
retro_render_pipeline_t pipeline;
int player_slot;
int bullet_slots[MAX_BULLETS];
int i;

retro_pageflip_init(&pageflip, SCREEN_STRIDE, BUFFER_ROWS);
retro_render_pipeline_init(&pipeline, &pageflip, SCREEN_STRIDE);

/* Define layers */
#define LAYER_BACKGROUND  0
#define LAYER_PLAYER     50
#define LAYER_BULLETS   100

/* Register one slot per sprite that can be visible simultaneously. */
player_slot = retro_render_pipeline_alloc_sprite(&pipeline,
                  player_scratch_p0, player_scratch_p1, LAYER_PLAYER);
for (i = 0; i < MAX_BULLETS; i++) {
    bullet_slots[i] = retro_render_pipeline_alloc_sprite(
        &pipeline,
        bullet_scratch_p0[i],
        bullet_scratch_p1[i],
        LAYER_BULLETS);
}

/* Set tile streaming callback */
retro_render_pipeline_set_tile_streamer(&pipeline, my_stream_tiles, NULL);

/* Game loop */
while (running) {
    /* Update game state... */
    
    /* Begin frame with current scroll position */
    retro_render_pipeline_begin_frame(&pipeline, scroll_x, scroll_y);
    
    /* Queue sprites for drawing */
    retro_render_pipeline_queue_sprite(&pipeline, player_slot,
                                        player_screen_x, player_screen_y,
                                        draw_player, &player_data);
    
    for (i = 0; i < num_bullets; i++) {
        retro_render_pipeline_queue_sprite(&pipeline, bullet_slots[i],
                                            bullets[i].screen_x, bullets[i].screen_y,
                                            draw_bullet, &bullets[i]);
    }
    
    /* Execute pipeline and flip */
    retro_render_pipeline_end_frame(&pipeline);
}
```

## API Reference

### Initialization

```c
void retro_render_pipeline_init(retro_render_pipeline_t *rp,
                                 retro_pageflip_t *pageflip,
                                 uint16_t screen_stride);
```

Initialize the render pipeline with a pageflip context and screen stride.

### Sprite Management

```c
int retro_render_pipeline_alloc_sprite(retro_render_pipeline_t *rp,
                                        uint16_t scratch_page0,
                                        uint16_t scratch_page1,
                                        uint8_t layer);
```

Allocate a sprite slot. Returns slot index or -1 if full.

- `scratch_page0/1`: VRAM addresses for background save buffers (one per page)
- `layer`: Draw order (0 = bottom, 255 = top). Higher layers draw on top.

```c
void retro_render_pipeline_free_sprite(retro_render_pipeline_t *rp, int slot);
```

Free a sprite slot for reuse.

```c
retro_render_sprite_t *retro_render_pipeline_get_sprite(retro_render_pipeline_t *rp,
                                                         int slot);
```

Get direct access to a sprite's internal state.

### Tile Streaming

```c
typedef void (*retro_tile_stream_fn)(int page,
                                      int16_t old_scroll_x, int16_t old_scroll_y,
                                      int16_t new_scroll_x, int16_t new_scroll_y,
                                      void *user_data);

void retro_render_pipeline_set_tile_streamer(retro_render_pipeline_t *rp,
                                              retro_tile_stream_fn fn,
                                              void *user_data);
```

Set the tile streaming callback. Called automatically when scroll changes.

### Frame Rendering

```c
void retro_render_pipeline_begin_frame(retro_render_pipeline_t *rp,
                                        int16_t scroll_x,
                                        int16_t scroll_y);
```

Begin a new frame. Call first before queuing sprites.

```c
int retro_render_pipeline_queue_sprite(retro_render_pipeline_t *rp,
                                        int slot,
                                        int16_t screen_x,
                                        int16_t screen_y,
                                        retro_sprite_draw_fn draw_fn,
                                        void *user_data);
```

Queue a sprite for drawing. The pipeline calculates the VRAM address automatically.

```c
void retro_render_pipeline_end_frame(retro_render_pipeline_t *rp);
```

Execute the full pipeline (restore, stream, save, draw) and flip pages.

### Draw Callback

```c
typedef void (*retro_sprite_draw_fn)(uint16_t vram_addr, void *user_data);
```

Your draw function receives the VRAM address and any user data you provided.

Example:
```c
void draw_player(uint16_t vram_addr, void *user_data) {
    player_t *player = (player_t *)user_data;
    
    /* Use the appropriate blitter */
    modex_sprite_blit_aligned_strided(vram_addr, 
                                       player->sprite_cache[player->frame],
                                       SCREEN_STRIDE, SCREEN_STRIDE);
}
```

### Manual Control

For advanced use cases, you can execute pipeline stages individually:

```c
void retro_render_pipeline_restore_all(retro_render_pipeline_t *rp);
void retro_render_pipeline_stream_tiles(retro_render_pipeline_t *rp);
void retro_render_pipeline_save_and_draw_all(retro_render_pipeline_t *rp);
void retro_render_pipeline_flip(retro_render_pipeline_t *rp);
```

## Layer System

Sprites are drawn in layer order:
- Lower layers are drawn first (background)
- Higher layers are drawn last (on top)

The current implementation restores active slots in descending slot order. If
sprites can overlap, allocate lower layers before higher layers so descending
slot order reverses their draw order. For more complex lifetime and layering
rules, use the sprite batch API, whose owning renderer can build an explicit
reverse restore order.

Typical layer assignments:
```c
#define LAYER_BACKGROUND     0
#define LAYER_GROUND_ITEMS  10
#define LAYER_ENEMIES       20
#define LAYER_PLAYER        50
#define LAYER_PROJECTILES  100
#define LAYER_EFFECTS      150
#define LAYER_UI           200
```

## Configuration

Default limits can be overridden before including the header:

```c
#define RENDER_PIPELINE_MAX_SPRITES 128  /* Default: 64 */
#define RENDER_PIPELINE_MAX_DRAWS 128    /* Default: 64 */
#include "retro/render_pipeline.h"
```

## Memory Usage

The pipeline uses static allocation only (no malloc):

| Component | Size |
|-----------|------|
| Base structure | ~20 bytes |
| Per sprite slot | 14 bytes |
| Per draw command | 10 bytes |

Default configuration (64 sprites, 64 draws):
- Total: ~20 + 64×14 + 64×10 = **1,556 bytes**

## Integration with Existing Code

The render pipeline works with the existing pageflip module:

```c
/* Use the same pageflip for both pipeline and direct access */
retro_pageflip_t pageflip;
retro_pageflip_init(&pageflip, SCREEN_STRIDE, BUFFER_ROWS);

retro_render_pipeline_t pipeline;
retro_render_pipeline_init(&pipeline, &pageflip, SCREEN_STRIDE);

/* You can still use pageflip directly for scroll tracking */
retro_pageflip_set_page_scroll(&pageflip, page, scroll_x, scroll_y);
```

## Testing

Run the unit tests:
```bash
./test.sh render_pipeline
```

The test suite covers:
- Initialization and state clearing
- Sprite allocation, freeing, and reuse
- Layer-based sorting
- Tile streaming callbacks
- Full pipeline execution order
- Page flipping
