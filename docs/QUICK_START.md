# Retro Game Engine - Quick Start Guide

## Build Commands

```bash
# Set up environment
source exportVarsForDOS.sh

# Build engine library
wmake -f engine/makefile

# Build specific demo
wmake -f demos/modex_demo/makefile shmup2
wmake -f demos/modex_demo/makefile test_tilemap

# Output goes to build/bin/*.exe
```

## Core Architecture

### NO Double Buffering

This engine uses **single-page rendering** with raster beam racing:
1. Wait for VBLANK
2. Restore sprite backgrounds
3. Save new backgrounds  
4. Draw sprites
5. Stream tiles (off-screen)

**Never use page flipping or double buffering.**

### VGA Mode X (256 colors, 320×200)

- 4 planes at segment `0xA000`
- Each byte addresses 4 pixels (one per plane)
- Stride = bytes per scanline (varies by scroll mode)

## Scrolling Modes

### Horizontal Scroller (Stride 168)
- Unlimited horizontal scrolling
- Limited vertical (22-47 tile rows depending on cache)
- Uses horizontal mirroring
- Best for: Platformers, Metroidvanias

### Vertical Scroller (Stride 256 - Wide Interleaved)
- Unlimited vertical scrolling
- Limited horizontal (±32 pixel slack)
- 256×256 = 64KB = natural VGA wrap
- Best for: Shoot 'em ups, vertical arcade

```c
/* Vertical scroller constants */
#define SCREEN_STRIDE    256    /* Wide stride for 64KB wrap */
#define BUFFER_PIXEL_ROWS 256   /* 16 tile rows circular buffer */
```

## Main Loop Template

```c
#include "retro/keyboard.h"
#include "retro/vga.h"
#include "retro/modex_tilemap.h"
#include "retro/viewport.h"
#include "retro/actor.h"

/* Globals */
static retro_modex_tilemap_t g_tilemap;
static retro_viewport_t g_viewport;
static retro_actor_t g_player;
static uint8_t g_player_bg[256];  /* 16×16 sprite background */

int main(void) {
    /* 1. Initialize systems */
    retro_keyboard_init();
    modex_init();
    
    /* 2. Configure tilemap */
    retro_modex_tilemap_config_t config = {
        .map_width = MAP_WIDTH,
        .map_height = MAP_HEIGHT,
        .tile_size = 16,
        .screen_width = 320,
        .screen_height = 200,
        .screen_stride = SCREEN_STRIDE,
        .tile_cache_addr = TILE_CACHE,
        .buffer_pixel_rows = BUFFER_PIXEL_ROWS,
        .map_data = g_map
    };
    retro_modex_tilemap_init(&g_tilemap, &config);
    
    /* 3. Upload tiles to VRAM cache */
    for (i = 0; i < NUM_TILES; i++) {
        retro_modex_tilemap_upload_tile(&g_tilemap, i, tiles[i]);
    }
    
    /* 4. Initialize viewport and actor */
    retro_viewport_init(&g_viewport, scroll_x, scroll_y, 320, 200);
    retro_actor_init(&g_player, world_x, world_y, 16, 16, SPRITE_INDEX);
    
    /* 5. Draw initial tiles */
    retro_modex_tilemap_draw_initial(&g_tilemap);
    
    /* 6. Main loop */
    while (running) {
        retro_actor_update_t update_action;
        uint16_t new_vram;
        uint8_t x_offset;
        
        /* Poll input */
        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) break;
        
        /* Update game state */
        /* ... move player, update scroll ... */
        
        /* Update actor world position */
        g_player.world_x = scroll_x + screen_x;
        g_player.world_y = scroll_y + screen_y;
        
        /* Update viewport and tilemap */
        retro_viewport_set_position(&g_viewport, scroll_x, scroll_y);
        retro_modex_tilemap_set_scroll(&g_tilemap, scroll_x, scroll_y);
        
        /* Calculate sprite VRAM address */
        new_vram = retro_modex_tilemap_calc_sprite_vram(&g_tilemap,
                        g_player.world_x, g_player.world_y, &x_offset);
        
        /* Determine what rendering action is needed */
        update_action = retro_actor_update_visibility_ex(&g_player, 
                            &g_viewport, new_vram);
        
        /* Wait for VBLANK */
        retro_vga_wait_vsync();
        
        /* Apply hardware scroll */
        retro_modex_tilemap_apply_scroll(&g_tilemap);
        
        /* Stream new tiles FIRST */
        retro_modex_tilemap_stream_tiles(&g_tilemap);
        
        /* Check if tiles changed - force redraw if needed */
        if (update_action == ACTOR_UPDATE_NONE && 
            g_player.state == ACTOR_VISIBLE &&
            retro_modex_tilemap_tiles_streamed(&g_tilemap)) {
            update_action = ACTOR_UPDATE_MOVE;
        }
        
        /* RESTORE old background */
        if (g_player.was_visible && 
            (update_action == ACTOR_UPDATE_MOVE || 
             update_action == ACTOR_UPDATE_RESTORE)) {
            restore_sprite_bg(g_player.vram_addr, g_player_bg);
        }
        
        /* SAVE + DRAW */
        if (update_action == ACTOR_UPDATE_DRAW || 
            update_action == ACTOR_UPDATE_MOVE) {
            save_sprite_bg(new_vram, g_player_bg);
            draw_sprite(new_vram, sprite_data);
            g_player.vram_addr = new_vram;
        }
        
        /* Commit frame state */
        retro_actor_commit_ex(&g_player, &g_viewport);
        retro_modex_tilemap_commit_frame(&g_tilemap);
    }
    
    retro_keyboard_shutdown();
    modex_shutdown();
    return 0;
}
```

## Actor Update Actions

| Action | When | What To Do |
|--------|------|------------|
| `ACTOR_UPDATE_NONE` | No change | Skip rendering |
| `ACTOR_UPDATE_DRAW` | Entering screen | Save bg, draw sprite |
| `ACTOR_UPDATE_MOVE` | Moved/scrolled | Restore old, save new, draw |
| `ACTOR_UPDATE_RESTORE` | Exiting screen | Restore background only |

## Actor Coordinate Modes (Shmup Pattern)

The engine supports two coordinate modes for different game types:

```c
typedef enum {
    ACTOR_COORD_WORLD,   /* Position is world coords, scrolls with camera */
    ACTOR_COORD_SCREEN   /* Position is screen coords, fixed on screen */
} retro_actor_coord_mode_t;
```

### ACTOR_COORD_SCREEN (Standard for Shmups)
- **Player, enemies, bullets, pickups**: Don't move when camera scrolls
- Position stored as screen-relative coordinates
- World position calculated as: `screen_pos + camera_pos`

```c
/* Initialize player with screen-relative coordinates */
retro_actor_init(&player, screen_x, screen_y, 16, 16, SPRITE_IDX);
retro_actor_set_coord_mode(&player, ACTOR_COORD_SCREEN);

/* In game loop - just update screen position directly */
player.world_x = player_screen_x;  /* Actually screen coords */
player.world_y = player_screen_y;

/* Get world position for VRAM calculation */
int16_t world_x, world_y;
retro_actor_get_world_pos(&player, &viewport, &world_x, &world_y);
new_vram = retro_modex_tilemap_calc_sprite_vram(&tilemap, world_x, world_y, &x_offset);
```

### ACTOR_COORD_WORLD (Default)
- **Ground objects, environmental hazards**: Scroll with background
- Usually better implemented as animated tiles instead
- Position stored as world coordinates

## Sprite Background Save/Restore

16×16 sprite = 4 bytes × 16 rows × 4 planes = **256 bytes**

```c
/* Save from VRAM to RAM buffer */
static void save_sprite_bg(uint16_t vram_addr, uint8_t *buffer) {
    uint8_t plane, row, col;
    uint8_t *dst = buffer;
    
    for (plane = 0; plane < 4; plane++) {
        /* Select read plane */
        outp(VGA_GRAPH_INDEX, 0x04);
        outp(VGA_GRAPH_DATA, plane);
        
        for (row = 0; row < 16; row++) {
            uint16_t src = vram_addr + (row * SCREEN_STRIDE);
            for (col = 0; col < 4; col++) {
                *dst++ = g_vram[src + col];
            }
        }
    }
}

/* Restore from RAM buffer to VRAM */
static void restore_sprite_bg(uint16_t vram_addr, const uint8_t *buffer) {
    uint8_t plane, row, col;
    const uint8_t *src = buffer;
    
    for (plane = 0; plane < 4; plane++) {
        /* Select write plane */
        outp(VGA_SEQ_INDEX, 0x02);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        for (row = 0; row < 16; row++) {
            uint16_t dst = vram_addr + (row * SCREEN_STRIDE);
            for (col = 0; col < 4; col++) {
                g_vram[dst + col] = *src++;
            }
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}
```

## Keyboard Input

```c
#include "retro/keyboard.h"

retro_keyboard_init();      /* Install INT 9h handler */

/* In loop: */
retro_keyboard_update();    /* Poll key states */
if (retro_key_down(KEY_LEFT)) { /* move left */ }
if (retro_key_down(KEY_SPACE)) { /* shoot */ }

retro_keyboard_shutdown();  /* MUST call before exit! */
```

Key constants: `KEY_UP`, `KEY_DOWN`, `KEY_LEFT`, `KEY_RIGHT`, `KEY_SPACE`, `KEY_ESC`, `KEY_A`-`KEY_Z`, `KEY_W`, `KEY_A`, `KEY_S`, `KEY_D`

## Tile Format (Mode X, 16×16)

Tiles stored as 64 bytes (4 bytes/row × 16 rows):
```
Row 0:  [B0][B1][B2][B3]  ← 4 bytes = 16 pixels
Row 1:  [B0][B1][B2][B3]
...
Row 15: [B0][B1][B2][B3]
```

## Sprite Format (Mode X, 16×16 with mask)

Interleaved mask+pixel per plane = 320 bytes total:
```
Plane 0: [mask0,pix0,mask1,pix1] × 16 rows = 64 bytes
Plane 1: [mask0,pix0,mask1,pix1] × 16 rows = 64 bytes
Plane 2: [mask0,pix0,mask1,pix1] × 16 rows = 64 bytes
Plane 3: [mask0,pix0,mask1,pix1] × 16 rows = 64 bytes
+ 64 bytes mask overhead = 320 bytes
```

## VRAM Layout - Vertical Scroller (Stride 256)

```
Each scanline (256 bytes):
[0-95: Visible + slack] [96-255: Interleaved tile cache]

256 rows × 256 bytes = 64KB = natural VGA wrap
Cache per row: 160 bytes
Total cache: ~40KB
```

## VGA Ports Quick Reference

```c
/* Sequencer */
#define VGA_SEQ_INDEX   0x3C4
#define VGA_SEQ_DATA    0x3C5
/* Index 2: Map Mask (plane write enable) */

/* Graphics Controller */  
#define VGA_GRAPH_INDEX 0x3CE
#define VGA_GRAPH_DATA  0x3CF
/* Index 4: Read Map Select (plane read) */
/* Index 5: Mode (Write Mode 0/1/2/3) */
/* Index 8: Bit Mask */

/* CRTC */
#define VGA_CRTC_INDEX  0x3D4
#define VGA_CRTC_DATA   0x3D5
/* Index 0x0C/0x0D: Start Address Hi/Lo */
/* Index 0x13: Offset (stride/2) */

/* Input Status (for vsync) */
#define VGA_STATUS      0x3DA
/* Bit 3: Vertical retrace active */
```

## Fixed-Point Scrolling

For smooth sub-pixel scrolling:
```c
int32_t scroll_y_fixed;  /* 16.16 fixed point */
#define SCROLL_SPEED 32768  /* 0.5 pixels/frame */

scroll_y_fixed -= SCROLL_SPEED;
scroll_y = (int16_t)(scroll_y_fixed >> 16);
```

## Camera Follow (Smooth)

```c
/* Dead zone: center 40% of screen (96-224) */
int16_t dead_zone_left = 96;
int16_t dead_zone_right = 224;
int16_t player_center = player_x + 8;

if (player_center < dead_zone_left && scroll_x > 0) {
    scroll_x -= 1;  /* Smooth 1 px/frame */
} else if (player_center > dead_zone_right && scroll_x < max_scroll_x) {
    scroll_x += 1;
}
```

## Common Mistakes

1. **Drawing sprites BEFORE tile streaming** - Background save captures sprite pixels instead of tiles
2. **Always restore/save/draw every frame** - Causes flickering; only act when `update_action` says to
3. **Using kbhit()/getch()** - Causes input lag; use `retro_keyboard_*` instead
4. **Forgetting retro_keyboard_shutdown()** - Leaves INT 9h hooked, crashes DOS
5. **Page flipping / double buffering** - Not supported; use single-page with beam racing
6. **Wrong stride for scroll mode** - Horizontal=168, Vertical=256

## Reference Demos

| Demo | Location | Features |
|------|----------|----------|
| test_tilemap | `demos/modex_demo/src/test_tilemap.c` | Horizontal scroll, enemies, projectiles |
| shmup_demo2 | `demos/modex_demo/src/shmup_demo2.c` | Vertical scroll, auto-scroll, player ship |
| frame_demo | `demos/modex_demo/src/frame_demo.c` | Clean architecture reference |

## Documentation

- [AGENTS.md](../AGENTS.md) - Full development guidelines
- [docs/MODEX_ARCHITECTURE.md](MODEX_ARCHITECTURE.md) - Mode X scroll/sprite subsystems
- [docs/COLLISION_SYSTEM.md](COLLISION_SYSTEM.md) - Collision detection API
- [docs/CAMERA_SYSTEM.md](CAMERA_SYSTEM.md) - Camera follow modes
