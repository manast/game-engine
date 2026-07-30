/*
 * shmup_pack Demo - Vertical Scrolling Shmup with Camera System
 * 
 * Demonstrates:
 * - High-level game engine init (retro_game_init)
 * - Mode X tilemap system with vertical scroll mode
 * - CAMERA_MODE_SHMUP for auto-scroll + lateral follow
 * - Player ship sprite rendering (32×32 composite)
 * - 8-directional movement within screen bounds
 * - Level starts from bottom, scrolls upward
 * 
 * Based on Space Shooter Assets Pack by Slynyrd
 * 
 * Controls:
 *   Arrow Keys    - Move player ship
 *   ESC           - Exit
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "retro/keyboard.h"
#include "retro/vga.h"
#include "retro/modex_tilemap.h"
#include "retro/modex_sprite_blit.h"
#include "retro/modex_blit.h"
#include "retro/camera.h"
#include "retro/composite_actor.h"
#include "retro/sprite_batch.h"
#include "retro/viewport.h"
#include "retro/file_loader.h"
#include "retro/palette.h"
#include "retro/vram_cache.h"
#include "retro/compiled_sprite.h"

/*============================================================================
 * CONFIGURATION
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define TILE_SIZE        16

/* Map dimensions - narrow map for shmup, tall for scrolling */
#define MAP_WIDTH        22
#define MAP_HEIGHT       100     /* 1600 pixels tall */

/* Auto-scroll speed: 8.8 fixed point, negative = upward */
/* -512 = 2.0 px/frame */
#define SCROLL_SPEED     (-512)

/* Horizontal slack for camera follow (±2 tiles = ±32 pixels) */
#define HORIZONTAL_SLACK 32

/* Smooth camera follow on X */
#define CAMERA_X_MAX_STEP 2
#define CAMERA_X_SMOOTH_SHIFT 4  /* 1/16 easing */

/* Test mode: ship-driven scroll (camera follows ship; capped by base speed) */
#define SHIP_DRIVEN_SCROLL 1
#define BASE_SCROLL_FP     64   /* 0.25 px/frame in 8.8 fixed */

/* Use manual rendering instead of composite actor (for debugging) */
#define USE_MANUAL_RENDER 1

/* Use compiled sprites (self-modifying code) instead of VRAM cache blitting */
#define USE_COMPILED_SPRITES 0

/* Use RAM-based batch sprite drawing (faster than VRAM→VRAM for masked sprites) */
#define USE_RAM_SPRITES 1

/* Use RLE-encoded sprites (skip transparent pixels entirely) - SLOW, kept for reference */
#define USE_RLE_SPRITES 0

/* Use MASKED format sprites (jump-table dispatch, faster than RLE) */
#define USE_MASKED_SPRITES 1

/* VRAM layout constants - matching shmup_demo2 */
#define SCREEN_STRIDE    256     /* Wide stride for vertical scrolling */
#define VISIBLE_BYTES    96      /* 384 pixels / 4 planes */
#define TILES_X          24      /* Buffer tile columns */
#define BUFFER_PIXEL_ROWS 256    /* 16 tile rows = 64KB wrap */
#define TILE_CACHE       0x0060  /* Row 0, column 96 */
#define TILE_STRIDE_B    64      /* 16x16 tile = 64 bytes */

/* Sprite cache and scratch allocation (strided cache allocator) */
#define CACHE_START_COL  (TILE_CACHE + NUM_TILES * 4) /* After tile cache (4 cols per tile) */
#define CACHE_END_COL    256

/* COLOR0 sprites are stored as 16 bytes per row (16 columns), 16 rows tall */
#define SPRITE_COLS      16
#define SPRITE_ROWS      16

/* Per-plane scratch (packed): 5 bytes × 16 rows = 80 bytes per plane
 * We store 4 planes as 4 rows, same columns.
 */
#define SCRATCH_COLS     80
#define SCRATCH_ROWS     1

/* Asset files */
#define TILES_BIN        "ASSETS\\TILES.BIN"
#define TILES_PAL        "ASSETS\\TILES.PAL"
#define PLAYER_BIN       "ASSETS\\PLAYER.BIN"
#define PLAYER_PAL       "ASSETS\\PLAYER.PAL"
#define NUM_TILES        19

/* Palette banks - dynamically sized based on loaded palette */
#define TILES_BANK_START   0
#define PLAYER_BANK_START  16

/* Player ship is 32×32 = 4 quadrants of 16×16 */
#define PLAYER_WIDTH     32
#define PLAYER_HEIGHT    32
#define PLAYER_QUADS     4
#define PLAYER_SPEED     1  /* Pixel-perfect movement with precise RAM blitter */

/* Flame exhaust (16x16) centered under 32px ship */
#define FLAME_WIDTH      16
#define FLAME_HEIGHT     16
#define FLAME_OFFSET_X   8   /* Center 16px flame under 32px ship (must be 4-pixel aligned for batch) */
#define FLAME_OFFSET_Y   26  /* Overlaps with ship engines */

/* Fire palette bank (separate from player palette) */
#define FIRE_BANK_START   48
#define FIRE_COLOR_COUNT  8
#define FIRE_COLOR_START  (FIRE_BANK_START + 1)
#define FIRE_CYCLE_SPEED  3   /* Frames per palette step */

/* Tile indices - matches Ground_Tile spritesheet */
#define T_EMPTY          0
#define T_PLATFORM_TL    1
#define T_PLATFORM_T     2
#define T_PLATFORM_TR    3
#define T_PLATFORM_L     4
#define T_PLATFORM_C     5
#define T_PLATFORM_R     6
#define T_PLATFORM_BL    7
#define T_PLATFORM_B     8
#define T_PLATFORM_BR    9
#define T_SINGLE         10

/*============================================================================
 * GLOBAL STATE
 *============================================================================*/
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;
static retro_modex_tilemap_t g_tilemap;
static retro_camera_t g_camera;
static retro_viewport_t g_viewport;
static retro_composite_actor_t g_player_actor;
static retro_composite_actor_t g_flame_actor;

/* Strided VRAM cache allocator for sprite/scratch */
static retro_vram_cache_t g_cache;

/* Batch sprite renderer for optimized COLOR0 drawing */
#define MAX_BATCH_SPRITES 16
static retro_sprite_batch_entry_t g_batch_entries[MAX_BATCH_SPRITES];
static retro_sprite_batch_t g_sprite_batch;

/* Palette system */
static uint8_t g_base_palette[768];
static retro_palette_t g_palette;
static retro_palette_bank_t g_tiles_bank;
static retro_palette_bank_t g_player_bank;
static retro_palette_bank_t g_fire_bank;

static uint8_t g_map[MAP_HEIGHT * MAP_WIDTH];
static uint8_t g_running = 1;

/* Tile data loaded to RAM first, then uploaded to VRAM after Mode X init */
static uint8_t g_tile_data[NUM_TILES][16][16];  /* 19 tiles × 256 bytes = 4864 bytes */

/* Player sprite data - 4 quadrants × 256 bytes (interleaved format for blit) */
static uint8_t g_player_data[PLAYER_QUADS * 256];
static uint8_t g_flame_sprite[FLAME_HEIGHT][FLAME_WIDTH];

#if USE_RAM_SPRITES
/* RAM sprite data - strided format for fast RAM→VRAM blit
 * Format: 16 bytes per row (sequential pixels), 16 rows = 256 bytes per sprite
 */
static uint8_t g_player_ram[PLAYER_QUADS][256];  /* 4 quadrants in RAM */
static uint8_t g_flame_ram[256];                 /* Flame in RAM */
#endif

#if USE_RLE_SPRITES
/* RLE-encoded sprite data
 * Format: 16-bit mask per row + only visible pixels (32-288 bytes total)
 */
static uint8_t g_player_rle[PLAYER_QUADS][288];  /* 4 quadrants RLE encoded */
static uint16_t g_player_rle_size[PLAYER_QUADS]; /* Actual size per quadrant */
static uint8_t g_flame_rle[288];                 /* Flame RLE encoded */
static uint16_t g_flame_rle_size;                /* Flame RLE size */
#endif

#if USE_MASKED_SPRITES
/* MASKED format sprite data (fixed 288 bytes: 32B masks + 256B pixels)
 * Format: 16 rows × 2-byte masks, then 16 rows × 16 pixels
 */
static uint8_t g_player_masked[PLAYER_QUADS][288];  /* 4 quadrants MASKED */
static uint8_t g_flame_masked[288];                 /* Flame MASKED */
#endif

#if USE_COMPILED_SPRITES
/* Compiled sprite code buffers (in RAM, ~850 bytes max per 16x16 sprite) */
static uint8_t g_player_code[PLAYER_QUADS][1024];  /* 4 quadrants × 1024 bytes each */
static compiled_sprite_t g_player_sprites[PLAYER_QUADS];
static uint8_t g_flame_code[1024];
static compiled_sprite_t g_flame_compiled;
#endif

/* Player state */
static int16_t g_player_x = 144;    /* Screen X (0-288 for 32px wide sprite) */
static int16_t g_player_y = 140;    /* Screen Y (0-168 for 32px tall sprite) */
static int16_t g_player_world_x = 0;  /* World X for camera tracking */
static int16_t g_player_world_y = 0;  /* World Y for camera tracking */
static int16_t g_player_target_x = 0; /* Camera target X (base-relative, no feedback) */
static int16_t g_camera_base_x = 0;   /* Fixed base X for shmup follow */
static int32_t g_scroll_y_fp = 0; /* 8.8 fixed scroll for ship-driven mode */
static int32_t g_camera_x_fp = 0; /* 8.8 fixed camera X for smooth follow */
static uint16_t g_player_vram[4];   /* VRAM addresses for each quadrant */
static uint8_t g_player_x_offset[4]; /* Sub-pixel X offset per quadrant */
static uint16_t g_sprite_cache[4];  /* VRAM addresses for sprite cache */
static uint16_t g_scratch_addr[4];  /* Scratch addresses for background saves */
static uint8_t g_player_visible = 0;
static uint16_t g_flame_cache = 0;
static uint16_t g_flame_scratch = 0;
static uint16_t g_flame_world_x = 0;
static uint16_t g_flame_world_y = 0;

/* Fire palette (6-bit VGA RGB) */
static const uint8_t g_fire_palette_base[FIRE_COLOR_COUNT][3] = {
    { 63, 63, 63 },  /* White hot */
    { 63, 56, 24 },  /* Pale yellow */
    { 63, 48,  0 },  /* Yellow */
    { 63, 36,  0 },  /* Yellow-orange */
    { 63, 24,  0 },  /* Orange */
    { 56, 12,  0 },  /* Deep orange */
    { 48,  6,  0 },  /* Red-orange */
    { 40,  0,  0 }   /* Red */
};

/* Composite definition for 32x32 player (4x 16x16 COLOR0 parts) */
static const retro_part_def_t g_player_parts[4] = {
    {  0,  0, VRAM_SIZE_16x16, 1, 0, PART_FLAG_COLOR0, 0, 0 },
    { 16,  0, VRAM_SIZE_16x16, 1, 0, PART_FLAG_COLOR0, 0, 0 },
    {  0, 16, VRAM_SIZE_16x16, 1, 0, PART_FLAG_COLOR0, 0, 0 },
    { 16, 16, VRAM_SIZE_16x16, 1, 0, PART_FLAG_COLOR0, 0, 0 }
};

static const retro_composite_def_t g_player_def = {
    "player",
    g_player_parts,
    4,
    PLAYER_WIDTH,
    PLAYER_HEIGHT,
    0,
    0,
    { 0, 0, 0 }
};

/* Flame exhaust composite (single 16x16 COLOR0 part) */
static const retro_part_def_t g_flame_parts[1] = {
    { 0, 0, VRAM_SIZE_16x16, 1, 0, PART_FLAG_COLOR0, 0, 0 }
};

static const retro_composite_def_t g_flame_def = {
    "flame",
    g_flame_parts,
    1,
    FLAME_WIDTH,
    FLAME_HEIGHT,
    0,
    0,
    { 0, 0, 0 }
};

static int16_t clamp_i16_local(int16_t val, int16_t min, int16_t max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}


/*============================================================================
 * PROCEDURAL MAP GENERATION
 * Creates a vertical shmup level with varied terrain zones.
 * 
 * Level structure (bottom to top, 100 rows total):
 *   Zone 1 (rows 0-19):   Open space - sparse asteroids
 *   Zone 2 (rows 20-39):  Asteroid field - dense obstacles
 *   Zone 3 (rows 40-59):  Platform corridor - narrow passages
 *   Zone 4 (rows 60-79):  Mixed zone - platforms and asteroids
 *   Zone 5 (rows 80-99):  Boss area - open with edge platforms
 *============================================================================*/
static void generate_map(void) {
    int x, y;
    int platform_x, platform_w;
    uint8_t seed = 42;
    int zone;
    
    memset(g_map, T_EMPTY, sizeof(g_map));
    
    for (y = 0; y < MAP_HEIGHT; y++) {
        /* Determine zone (0=bottom/start, 4=top/end) - 20 rows per zone */
        zone = y / 20;
        if (zone > 4) zone = 4;
        
        seed = (seed * 17 + y) & 0xFF;
        
        switch (zone) {
        case 0:
            /* Zone 1: Open space - very sparse obstacles */
            if ((seed & 0x3F) == 0) {
                x = seed % (MAP_WIDTH - 2) + 1;
                g_map[y * MAP_WIDTH + x] = T_SINGLE;
            }
            break;
            
        case 1:
            /* Zone 2: Asteroid field - dense single tiles */
            if ((seed & 0x0F) == 0) {
                x = seed % (MAP_WIDTH - 2) + 1;
                g_map[y * MAP_WIDTH + x] = T_SINGLE;
            }
            /* Occasional cluster */
            if ((y % 8) == 0 && (seed & 0x1F) < 8) {
                x = (seed % (MAP_WIDTH - 4)) + 2;
                g_map[y * MAP_WIDTH + x] = T_SINGLE;
                g_map[y * MAP_WIDTH + x + 1] = T_SINGLE;
                if (y + 1 < MAP_HEIGHT) {
                    g_map[(y+1) * MAP_WIDTH + x] = T_SINGLE;
                }
            }
            break;
            
        case 2:
            /* Zone 3: Corridor - platforms from sides, narrow center passage */
            /* Left wall with gaps */
            if ((y % 12) < 8) {
                g_map[y * MAP_WIDTH + 0] = T_PLATFORM_L;
                g_map[y * MAP_WIDTH + 1] = T_PLATFORM_C;
                g_map[y * MAP_WIDTH + 2] = T_PLATFORM_R;
            }
            /* Right wall with gaps (offset from left) */
            if (((y + 6) % 12) < 8) {
                g_map[y * MAP_WIDTH + MAP_WIDTH - 3] = T_PLATFORM_L;
                g_map[y * MAP_WIDTH + MAP_WIDTH - 2] = T_PLATFORM_C;
                g_map[y * MAP_WIDTH + MAP_WIDTH - 1] = T_PLATFORM_R;
            }
            /* Occasional center obstacle */
            if ((y % 20) == 10) {
                x = MAP_WIDTH / 2 - 1;
                g_map[y * MAP_WIDTH + x] = T_SINGLE;
                g_map[y * MAP_WIDTH + x + 1] = T_SINGLE;
            }
            break;
            
        case 3:
            /* Zone 4: Mixed - floating platforms and asteroids */
            /* Platforms every ~15 rows */
            if ((y % 15) >= 10 && (y % 15) <= 12) {
                seed = (seed * 13 + 7) & 0xFF;
                platform_x = (seed % (MAP_WIDTH - 6)) + 1;
                platform_w = 3 + (seed % 3);
                
                if ((y % 15) == 10) {
                    /* Top row */
                    g_map[y * MAP_WIDTH + platform_x] = T_PLATFORM_TL;
                    for (x = 1; x < platform_w - 1; x++) {
                        g_map[y * MAP_WIDTH + platform_x + x] = T_PLATFORM_T;
                    }
                    g_map[y * MAP_WIDTH + platform_x + platform_w - 1] = T_PLATFORM_TR;
                } else if ((y % 15) == 11) {
                    /* Middle row */
                    g_map[y * MAP_WIDTH + platform_x] = T_PLATFORM_L;
                    for (x = 1; x < platform_w - 1; x++) {
                        g_map[y * MAP_WIDTH + platform_x + x] = T_PLATFORM_C;
                    }
                    g_map[y * MAP_WIDTH + platform_x + platform_w - 1] = T_PLATFORM_R;
                } else {
                    /* Bottom row */
                    g_map[y * MAP_WIDTH + platform_x] = T_PLATFORM_BL;
                    for (x = 1; x < platform_w - 1; x++) {
                        g_map[y * MAP_WIDTH + platform_x + x] = T_PLATFORM_B;
                    }
                    g_map[y * MAP_WIDTH + platform_x + platform_w - 1] = T_PLATFORM_BR;
                }
            }
            /* Scattered asteroids */
            if ((seed & 0x1F) == 0) {
                x = seed % (MAP_WIDTH - 2) + 1;
                if (g_map[y * MAP_WIDTH + x] == T_EMPTY) {
                    g_map[y * MAP_WIDTH + x] = T_SINGLE;
                }
            }
            break;
            
        case 4:
            /* Zone 5: Boss area - open center, edge decorations */
            /* Decorative borders at very top */
            if (y >= MAP_HEIGHT - 5) {
                g_map[y * MAP_WIDTH + 0] = T_PLATFORM_R;
                g_map[y * MAP_WIDTH + 1] = T_SINGLE;
                g_map[y * MAP_WIDTH + MAP_WIDTH - 2] = T_SINGLE;
                g_map[y * MAP_WIDTH + MAP_WIDTH - 1] = T_PLATFORM_L;
            }
            /* Occasional side obstacles */
            else if ((y % 10) == 5) {
                g_map[y * MAP_WIDTH + 2] = T_SINGLE;
                g_map[y * MAP_WIDTH + MAP_WIDTH - 3] = T_SINGLE;
            }
            break;
        }
    }
}




/*============================================================================
 * LOAD ASSETS FROM DISK
 *============================================================================*/
static int load_assets(void) {
    file_load_error_t err;
    uint32_t bytes_read;
    
    /* Load tiles to RAM buffer (will upload to VRAM after Mode X init) */
    printf("Loading tiles from %s...\n", TILES_BIN);
    err = file_load_raw(TILES_BIN, (uint8_t *)g_tile_data, sizeof(g_tile_data), &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Error loading tiles: %d\n", err);
        return 0;
    }
    printf("  Loaded %lu bytes (%d tiles)\n", bytes_read, (int)(bytes_read / 256));
    
    /* Palettes are loaded later via palette banking */
    
    /* Load player sprite */
    printf("Loading player sprite from %s...\n", PLAYER_BIN);
    err = file_load_raw(PLAYER_BIN, g_player_data, sizeof(g_player_data), &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Error loading player sprite: %d\n", err);
        return 0;
    }
    printf("  Loaded %lu bytes (%d quadrants)\n", bytes_read, (int)(bytes_read / 256));
    
    return 1;
}

/*============================================================================
 * MODE X INITIALIZATION (matching shmup_demo2 exactly)
 *============================================================================*/
static void modex_init(void)
{
    union REGS regs;
    
    /* Set Mode 13h first via BIOS */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Disable Chain-4 (enable planar mode) */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Set 256-color shift mode in GC Mode register */
    outp(VGA_GRAPH_INDEX, 0x05);
    outp(VGA_GRAPH_DATA, 0x40);
    
    /* Disable odd/even mode in GC Misc register */
    outp(VGA_GRAPH_INDEX, 0x06);
    outp(VGA_GRAPH_DATA, 0x05);
    
    /* Clear all VRAM */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);  /* All planes */
    _fmemset(g_vram, 0, 0xFFFF);
    
    /* Disable doubleword mode */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    
    /* Enable byte mode */
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set stride to 256 bytes (128 in CRTC terms) for vertical scroll mode */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, SCREEN_STRIDE / 2);  /* 256/2 = 128 */
}

static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/* Apply palettes from disk using palette banking (called after Mode X init) */
static int apply_palettes(void) {
    int8_t err;
    uint8_t i;
    
    /* Prepare base palette buffer */
    memset(g_base_palette, 0, sizeof(g_base_palette));
    
    /* Initialize palette system with a cleared base */
    retro_palette_init(&g_palette, g_base_palette);
    
    /* Reserve palette banks */
    err = retro_palette_bank_alloc_at(&g_palette, TILES_BANK_START,
                                      RETRO_PALETTE_BANK_16, &g_tiles_bank);
    if (err != RETRO_PALETTE_OK) {
        return 0;
    }
    err = retro_palette_bank_alloc_at(&g_palette, PLAYER_BANK_START,
                                      RETRO_PALETTE_BANK_16, &g_player_bank);
    if (err != RETRO_PALETTE_OK) {
        return 0;
    }
    err = retro_palette_bank_alloc_at(&g_palette, FIRE_BANK_START,
                                      RETRO_PALETTE_BANK_16, &g_fire_bank);
    if (err != RETRO_PALETTE_OK) {
        return 0;
    }
    
    /* Load palettes directly into their banks (also updates work palette) */
    err = retro_palette_bank_load(&g_palette, TILES_PAL, &g_tiles_bank);
    if (err != RETRO_PALETTE_OK) {
        return 0;
    }
    err = retro_palette_bank_load(&g_palette, PLAYER_PAL, &g_player_bank);
    if (err != RETRO_PALETTE_OK) {
        return 0;
    }

    /* Initialize fire palette entries (shared for flame and other effects) */
    for (i = 0; i < FIRE_COLOR_COUNT; i++) {
        uint16_t idx = (uint16_t)(FIRE_COLOR_START + i) * 3;
        g_palette.work_palette[idx + 0] = g_fire_palette_base[i][0];
        g_palette.work_palette[idx + 1] = g_fire_palette_base[i][1];
        g_palette.work_palette[idx + 2] = g_fire_palette_base[i][2];
    }

    /* Keep base palette in sync for effects */
    memcpy(g_base_palette, g_palette.work_palette, sizeof(g_base_palette));
    
    /* Apply to VGA */
    retro_palette_upload(&g_palette);
    
    return 1;
}

/* Update flame palette cycling (rotate flame colors in reverse) */
static void update_flame_palette(uint16_t frame) {
    uint8_t i;
    uint8_t shift = (uint8_t)((frame / FIRE_CYCLE_SPEED) % FIRE_COLOR_COUNT);
    for (i = 0; i < FIRE_COLOR_COUNT; i++) {
        uint8_t src = (uint8_t)((i + FIRE_COLOR_COUNT - shift) % FIRE_COLOR_COUNT);
        uint16_t idx = (uint16_t)(FIRE_COLOR_START + i) * 3;
        g_palette.work_palette[idx + 0] = g_fire_palette_base[src][0];
        g_palette.work_palette[idx + 1] = g_fire_palette_base[src][1];
        g_palette.work_palette[idx + 2] = g_fire_palette_base[src][2];
        g_base_palette[idx + 0] = g_palette.work_palette[idx + 0];
        g_base_palette[idx + 1] = g_palette.work_palette[idx + 1];
        g_base_palette[idx + 2] = g_palette.work_palette[idx + 2];
    }
}

/* Build compact raptor-style flame sprite (COLOR0, 0=transparent) */
static void build_flame_sprite(void) {
    int x, y, dist;
    const int cx = 6;  /* Center X */
    const uint8_t c0 = (uint8_t)(FIRE_COLOR_START + 0);  /* White hot */
    const uint8_t c1 = (uint8_t)(FIRE_COLOR_START + 1);  /* Pale yellow */
    const uint8_t c2 = (uint8_t)(FIRE_COLOR_START + 2);  /* Yellow */
    const uint8_t c3 = (uint8_t)(FIRE_COLOR_START + 3);  /* Yellow-orange */
    const uint8_t c4 = (uint8_t)(FIRE_COLOR_START + 4);  /* Orange */
    const uint8_t c5 = (uint8_t)(FIRE_COLOR_START + 5);  /* Deep orange */
    const uint8_t c6 = (uint8_t)(FIRE_COLOR_START + 6);  /* Red-orange */
    const uint8_t c7 = (uint8_t)(FIRE_COLOR_START + 7);  /* Red */

    /* Compact plume: narrow, ~10px tall, centered */
    /* Row: half-width of outer envelope (0 = transparent row) */
    static const int8_t plume_hw[16] = {
        0, 1, 1, 2, 3, 3, 2, 2, 2, 2, 1, 1, 0, 0, 0, 0
    };
    /* Mach diamond brightness (0=hottest, higher=cooler) */
    static const uint8_t diamond_heat[16] = {
        0, 0, 0, 1, 2, 3, 2, 1, 2, 3, 4, 5, 0, 0, 0, 0
    };

    memset(g_flame_sprite, 0, sizeof(g_flame_sprite));

    for (y = 0; y < 12; y++) {
        int hw = plume_hw[y];
        uint8_t base_heat = diamond_heat[y];
        uint8_t color;

        if (hw == 0) continue;

        for (x = cx - hw; x <= cx + hw; x++) {
            if (x < 0 || x >= 16) continue;

            dist = (x < cx) ? (cx - x) : (x - cx);

            /* Radial falloff: hotter in center, cooler at edges */
            {
                uint8_t heat = base_heat;
                if (dist >= hw) {
                    heat += 2;
                } else if (dist >= 1) {
                    heat += 1;
                }
                if (heat > 7) heat = 7;
                switch (heat) {
                    case 0: color = c0; break;
                    case 1: color = c1; break;
                    case 2: color = c2; break;
                    case 3: color = c3; break;
                    case 4: color = c4; break;
                    case 5: color = c5; break;
                    case 6: color = c6; break;
                    default: color = c7; break;
                }
                g_flame_sprite[y][x] = color;
            }
        }
    }
}

/*============================================================================
 * SPRITE VRAM UPLOAD
 * Upload player sprite quadrants to VRAM cache (strided storage)
 * Remaps palette indices to player bank.
 *============================================================================*/
static void upload_player_sprite(void) {
    int i, j;
    uint8_t remapped[16][16];
    uint8_t bank_offset = g_player_bank.start_index;
    
    /* Initialize cache allocator for sprite/scratch region */
    retro_vram_cache_init(&g_cache, SCREEN_STRIDE, CACHE_START_COL, CACHE_END_COL, BUFFER_PIXEL_ROWS);

#if !USE_COMPILED_SPRITES && !USE_RAM_SPRITES
    /* Allocate cache addresses for each quadrant (16x16 COLOR0) */
    for (i = 0; i < PLAYER_QUADS; i++) {
        g_sprite_cache[i] = retro_vram_cache_alloc(&g_cache, SPRITE_COLS, SPRITE_ROWS);
    }
#endif

    /* Flame sprite cache - always allocate (composite actor uses VRAM) */
    g_flame_cache = retro_vram_cache_alloc(&g_cache, SPRITE_COLS, SPRITE_ROWS);
    
    /* Upload each 16×16 quadrant to VRAM cache with palette remapping
     * Source data is COLOR0 planar format (256 bytes):
     *   [plane0 64][plane1 64][plane2 64][plane3 64]
     */
    for (i = 0; i < PLAYER_QUADS; i++) {
        const uint8_t *src = &g_player_data[i * 256];
        uint8_t remapped_planar[256];  /* For compiled sprites */

        /* Remap palette indices and convert planar -> row/col */
        for (j = 0; j < 256; j++) {
            uint8_t pixel = src[j];
            if (pixel != 0) {
                pixel = (uint8_t)(pixel + bank_offset);
            }
            
            /* Store remapped planar for compiled sprite */
            remapped_planar[j] = pixel;

            {
                uint8_t plane = (uint8_t)(j / 64);
                uint8_t in_plane = (uint8_t)(j % 64);
                uint8_t row = (uint8_t)(in_plane / 4);
                uint8_t byte_col = (uint8_t)(in_plane % 4);
                uint8_t col = (uint8_t)(byte_col * 4 + plane);
                remapped[row][col] = pixel;
            }
        }
        
#if USE_RAM_SPRITES
        /* Copy strided format to RAM sprite buffer */
        for (j = 0; j < 256; j++) {
            g_player_ram[i][j] = remapped[j / 16][j % 16];
        }
#endif

#if USE_RLE_SPRITES
        /* Encode sprite to RLE format */
        {
            uint8_t strided[256];
            for (j = 0; j < 256; j++) {
                strided[j] = remapped[j / 16][j % 16];
            }
            g_player_rle_size[i] = sprite_encode_rle(
                (const uint8_t __far *)strided,
                (uint8_t __far *)g_player_rle[i],
                0);  /* Transparent color = 0 */
        }
#endif

#if USE_MASKED_SPRITES
        /* Encode sprite to MASKED format (fixed 288 bytes) */
        {
            uint8_t strided[256];
            for (j = 0; j < 256; j++) {
                strided[j] = remapped[j / 16][j % 16];
            }
            sprite_encode_masked(
                (const uint8_t __far *)strided,
                (uint8_t __far *)g_player_masked[i],
                0);  /* Transparent color = 0 */
        }
#endif

#if USE_COMPILED_SPRITES
        /* Compile sprite to executable code */
        retro_compile_sprite(&g_player_sprites[i], remapped_planar, 
                            g_player_code[i], COMPILED_SPRITE_16x16);
        printf("  Quad %d: %u bytes, code[0]=%Fp buf=%Fp\n", 
               i, g_player_sprites[i].total_size,
               (void __far *)g_player_sprites[i].code[0],
               (void __far *)g_player_code[i]);
#elif !USE_RAM_SPRITES
        modex_upload_sprite_16x16_color0_strided(
            g_sprite_cache[i],
            (const uint8_t (*)[16])remapped,
            SCREEN_STRIDE
        );
#endif
    }
    
    /* Initialize scratch addresses for background saves (packed per-plane) */
    for (i = 0; i < PLAYER_QUADS; i++) {
        g_scratch_addr[i] = retro_vram_cache_alloc(&g_cache, SCRATCH_COLS, SCRATCH_ROWS);
    }

    /* Flame scratch slot (single 16x16 part) */
    g_flame_scratch = retro_vram_cache_alloc(&g_cache, SCRATCH_COLS, SCRATCH_ROWS);

    /* Build and upload flame sprite (COLOR0) */
    build_flame_sprite();
#if USE_COMPILED_SPRITES
    {
        /* Convert flame sprite to planar format for compilation */
        uint8_t flame_planar[256];
        int row, col, plane;
        for (plane = 0; plane < 4; plane++) {
            for (row = 0; row < 16; row++) {
                for (col = 0; col < 4; col++) {
                    flame_planar[plane * 64 + row * 4 + col] = 
                        g_flame_sprite[row][col * 4 + plane];
                }
            }
        }
        retro_compile_sprite(&g_flame_compiled, flame_planar,
                            g_flame_code, COMPILED_SPRITE_16x16);
    }
#else
    modex_upload_sprite_16x16_color0_strided(
        g_flame_cache,
        (const uint8_t (*)[16])g_flame_sprite,
        SCREEN_STRIDE
    );
#endif

#if USE_RLE_SPRITES
    /* Encode flame to RLE (already in row-major format) */
    {
        uint8_t strided[256];
        int row, col;
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 16; col++) {
                strided[row * 16 + col] = g_flame_sprite[row][col];
            }
        }
        g_flame_rle_size = sprite_encode_rle(
            (const uint8_t __far *)strided,
            (uint8_t __far *)g_flame_rle,
            0);
    }
#endif

#if USE_MASKED_SPRITES
    /* Encode flame sprite to MASKED format */
    {
        uint8_t strided[256];
        int row, col;
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 16; col++) {
                strided[row * 16 + col] = g_flame_sprite[row][col];
            }
        }
        sprite_encode_masked(
            (const uint8_t __far *)strided,
            (uint8_t __far *)g_flame_masked,
            0);
    }
#endif
}

/*============================================================================
 * PLAYER SPRITE RENDERING
 * Uses tilemap API to calculate correct VRAM address for screen position
 *============================================================================*/

/* Previous VRAM addresses for restore (manual rendering) */
static uint16_t g_prev_player_vram[4];
static uint8_t g_player_bg_saved = 0;

static void save_player_background_manual(void) {
    int q, plane;
    
    for (q = 0; q < 4; q++) {
        modex_save_bg_latch(g_player_vram[q], g_scratch_addr[q], SCREEN_STRIDE);
    }
    modex_restore_all_planes();
    g_player_bg_saved = 1;
}

static void restore_player_background_manual(void) {
    int q, plane;
    
    if (!g_player_bg_saved) return;
    
    for (q = 0; q < 4; q++) {
        modex_restore_bg_latch(g_prev_player_vram[q], g_scratch_addr[q], SCREEN_STRIDE);
    }
    modex_restore_all_planes();
    g_player_bg_saved = 0;
}

static void draw_player_sprite_manual(void) {
    int q;
    int plane;

#if USE_COMPILED_SPRITES
    /* Debug: print sprite info on first draw */
    static int debug_printed = 0;
    if (!debug_printed) {
        printf("\n=== COMPILED SPRITE DEBUG ===\n");
        for (q = 0; q < 4; q++) {
            printf("Quad %d: struct=%Fp, code[0]=%Fp, size=%u\n",
                   q, (void __far *)&g_player_sprites[q],
                   (void __far *)g_player_sprites[q].code[0],
                   g_player_sprites[q].total_size);
            printf("  First bytes: %02X %02X %02X %02X %02X\n",
                   g_player_sprites[q].code[0][0],
                   g_player_sprites[q].code[0][1],
                   g_player_sprites[q].code[0][2],
                   g_player_sprites[q].code[0][3],
                   g_player_sprites[q].code[0][4]);
        }
        printf("=== END DEBUG ===\n");
        debug_printed = 1;
    }
    
    /* Draw each quadrant using compiled sprite code */
    for (q = 0; q < 4; q++) {
        retro_draw_compiled_sprite(&g_player_sprites[q], 
                                   g_player_vram[q], SCREEN_STRIDE);
    }
#elif USE_MASKED_SPRITES
    /* Draw all 4 quadrants using MASKED batch draw (jump-table dispatch) */
    {
        static retro_batch_draw_masked_desc_t masked_descs[4];
        for (q = 0; q < 4; q++) {
            masked_descs[q].dest_vram = g_player_vram[q];
            masked_descs[q].src_masked = (uint8_t __far *)g_player_masked[q];
        }
        modex_batch_draw_masked_ram(
            (retro_batch_draw_masked_desc_t __far *)masked_descs,
            4,              /* count */
            SCREEN_STRIDE   /* dest stride */
        );
    }
#elif USE_RLE_SPRITES
    /* Draw all 4 quadrants using RLE batch draw (skips transparent pixels) */
    {
        static retro_batch_draw_rle_desc_t rle_descs[4];
        for (q = 0; q < 4; q++) {
            rle_descs[q].dest_vram = g_player_vram[q];
            rle_descs[q].src_rle = g_player_rle[q];
        }
        modex_batch_draw_rle_ram(
            (retro_batch_draw_rle_desc_t __far *)rle_descs,
            4,              /* count */
            SCREEN_STRIDE   /* dest stride */
        );
    }
#elif USE_RAM_SPRITES
    /* Draw all 4 quadrants using precise RAM→VRAM batch draw (handles x_offset) */
    {
        static retro_batch_draw_ram_precise_desc_t ram_descs[4];
        for (q = 0; q < 4; q++) {
            ram_descs[q].dest_vram = g_player_vram[q];
            ram_descs[q].x_offset = g_player_x_offset[q];
            ram_descs[q].rows = 0;
            ram_descs[q].src_ram = g_player_ram[q];
        }
        modex_batch_draw_color0_ram_clipped(
            (retro_batch_draw_ram_precise_desc_t __far *)ram_descs,
            4,              /* count */
            SCREEN_STRIDE,  /* dest stride */
            16              /* src stride (16 bytes per row in RAM) */
        );
    }
#else
    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (q = 0; q < 4; q++) {
            modex_sprite_blit_plane_color0_strided(g_player_vram[q], g_sprite_cache[q],
                                                  SCREEN_STRIDE, SCREEN_STRIDE,
                                                  g_player_x_offset[q], plane);
        }
    }
    modex_restore_all_planes();
#endif
}

static void commit_player_manual(void) {
    int q;
    for (q = 0; q < 4; q++) {
        g_prev_player_vram[q] = g_player_vram[q];
    }
}

static void update_player_vram_addresses(void) {
    /* Calculate VRAM address for each 16×16 quadrant.
     * Use WORLD coordinates to avoid screen→VRAM rounding artifacts.
     * World = screen + camera, so the sprite stays locked to the same
     * screen Y while the scroll changes.
     */
    retro_modex_tilemap_calc_sprite_vram_quads(
        &g_tilemap,
        g_player_world_x,
        g_player_world_y,
        g_player_vram,
        g_player_x_offset);
}

/*============================================================================
 * MAIN
 *============================================================================*/
int main(void) {
    retro_modex_tilemap_config_t tilemap_config;
    int16_t max_scroll_x, max_scroll_y;
    int16_t dx, dy;
    int16_t cam_start_x, cam_start_y;
    int16_t player_start_x, player_start_y;
    int i;
    uint16_t frame = 0;
    
    printf("Shmup Pack Demo - Vertical Scrolling Shooter\n");
    printf("=============================================\n\n");
    
    /* Load assets from disk (while still in text mode) */
    if (!load_assets()) {
        printf("Failed to load assets!\n");
        return 1;
    }
    
    /* Generate procedural map */
    printf("Generating level (%dx%d tiles)...\n", MAP_WIDTH, MAP_HEIGHT);
    generate_map();
    
    /* Initialize Mode X directly (matching shmup_demo2) */
    printf("Initializing Mode X...\n");
    retro_keyboard_init();
    modex_init();
    if (!apply_palettes()) {
        printf("Failed to load palettes!\n");
        modex_shutdown();
        return 1;
    }
    
    /* Explicitly set CRTC Start Address to 0 (after Mode 13h, should be 0, but verify) */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, 0x00);  /* High byte = 0 */
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, 0x00);  /* Low byte = 0 */
    
    /* Configure tilemap for VERTICAL scroll mode (matching shmup_demo2) */
    memset(&tilemap_config, 0, sizeof(tilemap_config));
    tilemap_config.map_width = MAP_WIDTH;
    tilemap_config.map_height = MAP_HEIGHT;
    tilemap_config.tile_size = TILE_SIZE;
    tilemap_config.screen_width = SCREEN_WIDTH;
    tilemap_config.screen_height = SCREEN_HEIGHT;
    tilemap_config.screen_stride = SCREEN_STRIDE;
    tilemap_config.tile_cache_addr = TILE_CACHE;
    tilemap_config.tile_stride = TILE_STRIDE_B;
    tilemap_config.buffer_tiles_x = TILES_X;
    tilemap_config.primary_bytes = SCREEN_STRIDE;  /* Disable mirroring */
    tilemap_config.buffer_pixel_rows = BUFFER_PIXEL_ROWS;
    tilemap_config.map_data = g_map;
    
    /* Initialize tilemap */
    retro_modex_tilemap_init(&g_tilemap, &tilemap_config);
    retro_modex_tilemap_get_max_scroll(&g_tilemap, &max_scroll_x, &max_scroll_y);
    
    /* Upload tiles from RAM buffer to VRAM */
    {
        int tile;
        for (tile = 0; tile < NUM_TILES; tile++) {
            retro_modex_tilemap_upload_tile(&g_tilemap, tile, g_tile_data[tile]);
        }
    }
    
    /* Initialize camera for SHMUP mode */
    retro_camera_init(&g_camera, SCREEN_WIDTH, SCREEN_HEIGHT);
    retro_camera_set_bounds(&g_camera, 0, 0, 
                            max_scroll_x + SCREEN_WIDTH, 
                            max_scroll_y + SCREEN_HEIGHT);
    
    /* Configure camera */
#if SHIP_DRIVEN_SCROLL
    retro_camera_set_mode(&g_camera, CAMERA_MODE_MANUAL);
#else
    /* SHMUP mode: auto-scroll Y, follow X within slack */
    retro_camera_set_mode(&g_camera, CAMERA_MODE_SHMUP);
    retro_camera_set_shmup(&g_camera,
                           SCROLL_SPEED,        /* 8.8 fixed, negative = up */
                           HORIZONTAL_SLACK,    /* ±32px horizontal follow */
                           0,                   /* No vertical slack (auto-scroll) */
                           8,                   /* Follow speed (1-16) */
                           1);                  /* scroll_vertical=1 */
#endif
    
    /* Calculate proper starting positions for vertical shmup */
    retro_camera_calc_shmup_start(&g_camera,
                                  max_scroll_x, max_scroll_y,
                                  PLAYER_WIDTH, PLAYER_HEIGHT,
                                  &cam_start_x, &cam_start_y,
                                  &player_start_x, &player_start_y);
    
    /* Apply camera starting position */
    retro_camera_set_position(&g_camera, cam_start_x, cam_start_y);
    
    /* Player starts at helper-provided location (align X to 4-pixel boundary) */
    g_player_x = player_start_x & ~3;
    g_player_y = player_start_y;

#if SHIP_DRIVEN_SCROLL
    /* In ship-driven mode, start centered on screen */
    g_player_x = ((SCREEN_WIDTH - PLAYER_WIDTH) / 2) & ~3;
    g_player_y = (SCREEN_HEIGHT - PLAYER_HEIGHT) / 2;
#endif
    
    /* Calculate initial world position for rendering
     * World = screen + camera
     */
    g_player_world_x = g_player_x + cam_start_x;
    g_player_world_y = g_player_y + cam_start_y;

    /* Initialize fixed-point scroll for ship-driven mode */
    g_scroll_y_fp = ((int32_t)cam_start_y) << 8;
    g_camera_x_fp = ((int32_t)cam_start_x) << 8;

    /* Fixed base X for shmup follow (prevents feedback when camera moves) */
    g_camera_base_x = cam_start_x;
    g_player_target_x = g_player_x + g_camera_base_x;
    
    /* Set up camera tracking - track player's base-relative X only
     * Offset centers the sprite (we track left edge but want center)
     */
    retro_camera_set_target(&g_camera, &g_player_target_x, NULL);
    retro_camera_set_offset(&g_camera, PLAYER_WIDTH / 2, PLAYER_HEIGHT / 2);

    /* Initialize viewport for composite rendering */
    retro_viewport_init(&g_viewport, g_camera.x, g_camera.y, SCREEN_WIDTH, SCREEN_HEIGHT);
    
    /* Draw initial tilemap at starting position */
    retro_modex_tilemap_set_scroll_fixed(&g_tilemap,
                                         ((int32_t)cam_start_x) << 8,
                                         ((int32_t)cam_start_y) << 8);
    retro_modex_tilemap_draw_initial(&g_tilemap);
    
    /* Apply initial scroll to hardware (set CRTC start address) */
    retro_modex_tilemap_apply_scroll(&g_tilemap);
    
    /* Upload player sprite to VRAM cache */
    upload_player_sprite();

    /* Initialize composite player actor */
    retro_composite_init(&g_player_actor, &g_player_def, NULL);
    retro_composite_set_stride(&g_player_actor, SCREEN_STRIDE);
    retro_composite_set_part_cache(&g_player_actor, 0, g_sprite_cache[0],
                                   g_scratch_addr[0], g_scratch_addr[0]);
    retro_composite_set_part_cache(&g_player_actor, 1, g_sprite_cache[1],
                                   g_scratch_addr[1], g_scratch_addr[1]);
    retro_composite_set_part_cache(&g_player_actor, 2, g_sprite_cache[2],
                                   g_scratch_addr[2], g_scratch_addr[2]);
    retro_composite_set_part_cache(&g_player_actor, 3, g_sprite_cache[3],
                                   g_scratch_addr[3], g_scratch_addr[3]);

    /* Initialize flame actor */
    retro_composite_init(&g_flame_actor, &g_flame_def, NULL);
    retro_composite_set_stride(&g_flame_actor, SCREEN_STRIDE);
    retro_composite_set_part_cache(&g_flame_actor, 0, g_flame_cache,
                                   g_flame_scratch, g_flame_scratch);
    
    /* Initialize batch sprite renderer with packed scratch (stride=4) */
    retro_sprite_batch_init(&g_sprite_batch, g_batch_entries, 
                            MAX_BATCH_SPRITES, SCREEN_STRIDE, SCREEN_STRIDE);
    
    /* Clear keyboard state before entering main loop */
    retro_keyboard_clear();
    
    /* Main loop */
    while (g_running) {
        /* Poll keyboard */
        retro_keyboard_update();
        
        /* Handle input */
        if (retro_key_down(KEY_ESC)) {
            g_running = 0;
        }
        
        /* Player movement */
        dx = 0;
        dy = 0;

        if (retro_key_down(KEY_LEFT)) {
            dx = -PLAYER_SPEED;
        } else if (retro_key_down(KEY_RIGHT)) {
            dx = PLAYER_SPEED;
        }
        if (retro_key_down(KEY_UP)) {
            dy = -PLAYER_SPEED;
        }
        if (retro_key_down(KEY_DOWN)) {
            dy = PLAYER_SPEED;
        }

        /* 
         * HYBRID COORDINATE SYSTEM
         * X Axis: WORLD DOMINANT
         *   The ship moves in world space. The camera follows the ship.
         *   This decouples camera movement from ship movement loops.
         * 
         * Y Axis: SCREEN DOMINANT
         *   The ship moves in screen space. The camera scrolls automatically.
         *   This keeps the ship fixed on screen while the level scrolls.
         */

        /* Y Axis Update (Screen Dominant) */
        {
            int16_t new_y = g_player_y + dy;
            int16_t min_y = 0;
            int16_t max_y = SCREEN_HEIGHT - PLAYER_HEIGHT;

            if (new_y < min_y) new_y = min_y;
            if (new_y > max_y) new_y = max_y;
            g_player_y = new_y;
        }

        /* X Axis Update (World Dominant) */
        {
            g_player_world_x += dx;  /* dx is already 4-pixel aligned (PLAYER_SPEED=4) */
            
            /* Clamp to MAP bounds (allow player to reach edges of the level) */
            /* We account for the player width so we don't go off the right edge */
            {
                int16_t min_x = 0;
                int16_t max_x = ((max_scroll_x + SCREEN_WIDTH) - PLAYER_WIDTH) & ~3;
                
                if (g_player_world_x < min_x) g_player_world_x = min_x;
                if (g_player_world_x > max_x) g_player_world_x = max_x;
            }
        }

    #if SHIP_DRIVEN_SCROLL
            /* Ship-driven scroll */
            {
                int16_t target_camera_x;
                int16_t center_offset = (SCREEN_WIDTH - PLAYER_WIDTH) / 2;
                
                /* Y: fixed base scroll speed upward */
                g_scroll_y_fp -= BASE_SCROLL_FP;
                if (g_scroll_y_fp < 0) {
                    g_scroll_y_fp = 0;
                }
                g_camera.y = (int16_t)(g_scroll_y_fp >> 8);

                /* X: Camera follows World X position PRECISELY (1:1 lock)
                 * 
                 * The camera purely tracks the ship center to keep it in the middle of screen.
                 * No easing, no deadzone/slack. This eliminates vibration and lag.
                 * When map edges are reached, clamping handles it naturally.
                 */
                target_camera_x = g_player_world_x - center_offset;
                
                /* Clamp target to valid scroll range */
                if (target_camera_x < 0) target_camera_x = 0;
                if (target_camera_x > max_scroll_x) target_camera_x = max_scroll_x;
                
                /* Direct assignment - solid lock */
                g_camera.x = target_camera_x;
                g_camera_x_fp = (int32_t)g_camera.x << 8;
            }
    #else
        /* Update camera target from player screen X using fixed base */
        g_player_target_x = g_player_x + g_camera_base_x;

        /* Update camera (auto-scrolls vertically, follows horizontally) */
        retro_camera_update(&g_camera);
        g_scroll_y_fp = ((int32_t)g_camera.y) << 8;
    #endif

        /* Clamp camera to prevent scrolling past level start */
        if (g_camera.y < 0) {
            g_camera.y = 0;
            /* Level complete - camera reached top! */
        }

        /* Update derived coordinates */
        g_player_world_y = g_player_y + g_camera.y;
        
        /* Update Screen X from World X for rendering logic */
        g_player_x = g_player_world_x - g_camera.x;

        /* World position already tracked separately (no camera feedback loop) */
        
        /* Update tilemap scroll from camera - use fixed-point values directly
         * to maintain sub-pixel synchronization between camera and tilemap */
        retro_modex_tilemap_set_scroll_fixed(&g_tilemap,
                             g_camera_x_fp,
                             g_scroll_y_fp);

#if USE_MANUAL_RENDER
        /* Manual rendering: update VRAM addresses for all quadrants */
        update_player_vram_addresses();
#else
        /* Update composite actor position and VRAM addresses */
        retro_composite_set_position(&g_player_actor, g_player_world_x, g_player_world_y);
    g_flame_world_x = (uint16_t)(g_player_world_x + FLAME_OFFSET_X);
    g_flame_world_y = (uint16_t)(g_player_world_y + FLAME_OFFSET_Y);
    retro_composite_set_position(&g_flame_actor, g_flame_world_x, g_flame_world_y);
        retro_viewport_set_position(&g_viewport, g_camera.x, g_camera.y);
        retro_composite_update(&g_player_actor, &g_viewport, &g_tilemap);
    retro_composite_update(&g_flame_actor, &g_viewport, &g_tilemap);
#endif

    /* Advance flame palette cycle */
    update_flame_palette(frame++);

        /* Wait for vblank */
        retro_vga_wait_vsync();

    /* Upload palette changes during vblank */
    retro_palette_upload(&g_palette);

        /* Apply hardware scroll (CRTC now has new value) */
        retro_modex_tilemap_apply_scroll(&g_tilemap);

        /* Stream new tiles (draws off-screen) */
        retro_modex_tilemap_stream_tiles(&g_tilemap);

#if USE_MANUAL_RENDER
        /* Manual sprite rendering with per-plane save/restore */
        restore_player_background_manual();
        save_player_background_manual();
        draw_player_sprite_manual();
        commit_player_manual();
#else
        /* Overlap-safe rendering using batch renderer:
         * The batch renderer handles all 3 phases optimally:
         * 1. Restore all backgrounds (single Write Mode 1 setup)
         * 2. Save all backgrounds (still in Write Mode 1)
         * 3. Draw all sprites with batch blitter (only 5 VGA port writes!)
         */
        retro_sprite_batch_clear(&g_sprite_batch);
        
        /* Add both composites to batch - automatically uses COLOR0 batch blitter */
        retro_composite_add_to_batch(&g_flame_actor, &g_sprite_batch);
        retro_composite_add_to_batch(&g_player_actor, &g_sprite_batch);
        
        /* Execute all batched operations */
        retro_sprite_batch_execute(&g_sprite_batch);

        retro_composite_commit(&g_flame_actor);
        retro_composite_commit(&g_player_actor);
#endif
        
        /* Commit frame state for next iteration */
        retro_modex_tilemap_commit_frame(&g_tilemap);
    }
    
    /* Cleanup */
    retro_keyboard_shutdown();
    modex_shutdown();
    
    printf("Demo complete!\n");
    return 0;
}

/* EOF */
