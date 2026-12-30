/*
 * shmup_pageflip.c - Page-Flipped Vertical Scroller Demo
 * 
 * EXPERIMENTAL: Dual-page + mirrored scroll architecture
 * 
 * Key differences from shmup_demo2:
 * - Page flipping instead of race-the-beam
 * - Each page has primary + mirror regions for horizontal wrap
 * - Full 16ms to render (no beam racing!)
 * - Same smart save/restore (just per-page scratch)
 * - Sprites stored in RAM (tiles in VRAM cache)
 * 
 * VRAM Layout (stride 1024):
 * Per scanline:
 *   [Page A Primary 0-87] [Page A Mirror 88-175]
 *   [Page B Primary 176-263] [Page B Mirror 264-351]
 *   [Cache/Scratch 352-1023]
 * 
 * 88 bytes = 352 pixels = 320 visible + 32 slack
 * 256 rows × 1024 stride = 262,144 bytes (exactly 256KB)
 * 
 * Controls:
 *   Arrow keys - Move ship
 *   Space      - Fire
 *   ESC        - Exit
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <malloc.h>

#include "retro/cpu.h"
#include "retro/keyboard.h"
#include "retro/vga.h"
#include "retro/modex.h"
#include "retro/modex_blit.h"
#include "retro/modex_sprite_blit.h"
#include "retro/modex_tilemap.h"
#include "retro/vram_cache.h"
#include "retro/palette.h"
#include "retro/file_loader.h"
#include "retro/sprite_batch.h"
#include "retro/camera.h"
#include "retro/composite_types.h"
#include "retro/composite_actor.h"
#include "retro/actor.h"
#include "retro/pageflip.h"
#include "retro/projectile.h"
#include "retro/spawn.h"
#include "retro/path.h"
#include "retro/viewport.h"
#include "retro/shmup_collide.h"
#include "retro/sprite_load.h"
#include "retro/pageflip_sprite.h"
#include "retro/bullet_pattern.h"
#include "retro/rad_player.h"
#include "retro/splitscreen.h"
#include "retro/font.h"

/*============================================================================
 * WIDE STRIDE DUAL-PAGE CONSTANTS
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    256     /* Wide stride, same as shmup_demo2 */
#define TILE_SIZE        16

/* Split screen HUD - height MUST be a multiple of TILE_SIZE (16) so the
 * circular scroll buffer stays tile-aligned and tiles never wrap into the HUD. */
#define HUD_HEIGHT       32      /* 4 rows of 8x8 text */
#define GAME_HEIGHT      (SCREEN_HEIGHT - HUD_HEIGHT)   /* 168 visible game lines */
#define BUFFER_ROWS      256  /* Full 256 rows = 64KB exact wrap */

/*
 * VRAM Layout (256-byte stride, dual pages side by side):
 *
 * Per scanline:
 *   [Cache: 0-79] [Page A: 80-167] [Page B: 168-255]
 *
 * Pages are placed AFTER the HUD columns (0-79) so that when the VGA
 * wraps at 64KB (256×256 = 64KB), the display reads page data, never
 * HUD data.  The HUD occupies rows 0-31 of columns 0-79 only.
 * Cache data (tiles and scratch) starts at row 32 via allocator row bounds.
 *
 * Each page = 88 bytes = 352 pixels = 22 tiles:
 *   - 20 tiles visible (320 pixels)
 *   - +1 tile left slack  (for scroll_x % 16 != 0)
 *   - +1 tile right slack (for partial tile on right)
 *
 * Cache = 80 bytes per row (columns 0-79, rows 32-255)
 *
 * 256 rows × 256 stride = 64KB exactly (natural VGA wrap)
 */
#define PAGE_A_COL       80      /* Page A starts after HUD/cache columns */
#define PAGE_B_COL       168     /* Page B starts after Page A */
#define PAGE_WIDTH       88      /* 352 pixels = 88 bytes = 22 tiles */

/* VRAM cache allocator region - tiles and scratch share one shelf allocator.
 * Cache occupies columns 0-79; rows 0-31 are reserved by the allocator. */
#define CACHE_START_COL  0       /* Cache starts at column 0 */
#define CACHE_END_COL    80      /* Cache ends before Page A */
#define MAX_TILES        48      /* Maximum tiles we might need */

/* Sprite dimensions */
#define PLAYER_WIDTH     32
#define PLAYER_HEIGHT    32
#define PLAYER_QUADS     4
#define PLAYER_SPEED     1

/* DEBUG: Set to 1 to disable ALL sprite rendering (bare scrolling only).
 * Use this to isolate whether black lines come from tile streaming alone
 * or from sprite background save/restore. */
#define DISABLE_SPRITES  0

/* DEBUG: Set to 1 to disable the split-screen HUD (full-screen scrolling).
 * Use this to isolate whether black lines are caused by the VGA Line Compare
 * split-screen interaction with the scrolling tile buffer. */
#define DISABLE_SPLITSCREEN  0

/* DEBUG: Set to 1 to fill ALL VRAM with color 0xFF (shown as bright magenta)
 * at init. Any UNDRAWN region then appears magenta instead of black, so we
 * can tell whether "black lines" are undrawn buffer rows (they turn magenta)
 * or actively-wrong writes / display misreads (they stay black). */
#define DEBUG_FILL_VRAM  0

/* DEBUG: Verify tile cache and both page copies plane-by-plane, print a text
 * report, and exit before gameplay. */
#define VERIFY_TILE_VRAM  0

#define FLAME_WIDTH      16
#define FLAME_HEIGHT     16
#define FLAME_OFFSET_X   9    /* Ship center (16) - flame center (7) = 9 */
#define FLAME_OFFSET_Y   26

/* Per-sprite VRAM background slot dimensions. */
#define SCRATCH_COLS     5
#define SCRATCH_ROWS     16

/* Fire palette cycling (same indices as shmup_pack) */
#define FIRE_BANK_START   48
#define FIRE_COLOR_COUNT  8
#define FIRE_COLOR_START  FIRE_BANK_START
#define FIRE_CYCLE_SPEED  3

/* Blue flame palette for front exhaust (modern thruster look) */
#define BLUE_FIRE_BANK_START   56
#define BLUE_FIRE_COLOR_COUNT  8
#define BLUE_FIRE_COLOR_START  BLUE_FIRE_BANK_START

/* Front flame offset (positioned at ship's nose, pointing up) */
#define FRONT_FLAME_OFFSET_X   9    /* Ship center (16) - flame center (7) = 9 */
#define FRONT_FLAME_OFFSET_Y  -14   /* Nozzle at row 15, -14 puts it at player_y + 1 */

/* Asset files (same as shmup_pack) */
#define TILES_BIN        "ASSETS\\TILES.BIN"
#define TILES_PAL        "ASSETS\\TILES.PAL"
#define STARS_BIN        "ASSETS\\STARS.BIN"
#define STARS_PAL        "ASSETS\\STARS.PAL"
#define PLAYER_BIN       "ASSETS\\PLAYER.BIN"
#define PLAYER_TILT_BIN  "ASSETS\\PLAYERT.BIN"  /* Tilted sideways sprite */
#define PLAYER_PAL       "ASSETS\\PLAYER.PAL"
#define BULLET_BIN       "ASSETS\\BULLET.BIN"   /* Bullet sprite */
#define ENEMY1_BIN       "ASSETS\\ENEMY1.BIN"   /* Air Unit 4 enemy (32x32, 2 frames) */
#define ENEMY1_PAL       "ASSETS\\ENEMY1.PAL"   /* Enemy palette */
#define EXPLODE_BIN      "ASSETS\\EXPLODE.BIN"  /* Explosion sprite (32x32, 8 frames) */
#define EXPLODE_PAL      "ASSETS\\EXPLODE.PAL"  /* Explosion palette */

/* Player art uses local indices 0-17, requiring a 32-color aligned bank. */
#define PLAYER_BANK_START  128

/* Starfield tileset palette bank */
#define STARS_BANK_START   32

/* Enemy palette bank - 16 colors starting at index 64 */
#define ENEMY1_BANK_START  64
#define ENEMY1_BANK_SIZE   16

/* Explosion palette bank - 16 colors starting at index 80 */
#define EXPLODE_BANK_START 80
#define EXPLODE_BANK_SIZE  16

/* Generated cockpit HUD palette - 16 colors starting at index 96 */
#define HUD_BANK_START     96

/* Explosion sprite dimensions (32x32, 8 animation frames) */
#define EXPLODE_QUADS      4       /* 4 quadrants per frame */
#define EXPLODE_FRAMES     8       /* 8 animation frames */
#define EXPLODE_ANIM_SPEED 2       /* Ticks per animation frame (~28ms @ 70fps) */

/* Enemy sprite dimensions (32x32, same as player but 2 animation frames) 
 * NOTE: These MUST be defined before the composite actor definition below */
#define ENEMY_WIDTH      32
#define ENEMY_HEIGHT     32
#define ENEMY_QUADS      4       /* 4 quadrants per frame */
#define ENEMY_FRAMES     2       /* 2 animation frames */
#define ENEMY_ANIM_SPEED 70      /* Ticks per animation frame (~1000ms @ 70fps) */

/* Maximum concurrent enemies */
#define MAX_ENEMIES      8

/*============================================================================
 * ENEMY COMPOSITE ACTOR DEFINITION
 * 
 * Enemy is a 32x32 sprite composed of 4 × 16x16 quadrants.
 * Animation states:
 *   STATE_ALIVE (0)     - Normal animation, loops
 *   STATE_EXPLODING (1) - Explosion animation, plays once
 *   STATE_DEAD (2)      - Ready for deactivation
 *============================================================================*/
#define ENEMY_STATE_ALIVE     0
#define ENEMY_STATE_EXPLODING 1
#define ENEMY_STATE_DEAD      2

/* Enemy part definitions: 4 quadrants of a 32x32 sprite
 * Uses RAM sprites (PART_FLAG_RAM_SPRITE) for faster RAM→VRAM blitting */
static const retro_part_def_t g_enemy_parts[] = {
    { .offset_x =  0, .offset_y =  0, .size = VRAM_SIZE_16x16, 
      .frame_count = ENEMY_FRAMES + EXPLODE_FRAMES,  /* 2 alive + 8 explosion */
      .anim_speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, .z_order = 0 },
    { .offset_x = 16, .offset_y =  0, .size = VRAM_SIZE_16x16,
      .frame_count = ENEMY_FRAMES + EXPLODE_FRAMES,
      .anim_speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, .z_order = 0 },
    { .offset_x =  0, .offset_y = 16, .size = VRAM_SIZE_16x16,
      .frame_count = ENEMY_FRAMES + EXPLODE_FRAMES,
      .anim_speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, .z_order = 0 },
    { .offset_x = 16, .offset_y = 16, .size = VRAM_SIZE_16x16,
      .frame_count = ENEMY_FRAMES + EXPLODE_FRAMES,
      .anim_speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE, .z_order = 0 },
};

/* Enemy composite definition */
static const retro_composite_def_t g_enemy_def = {
    .name = "enemy",
    .parts = g_enemy_parts,
    .part_count = 4,
    .bounding_width = 32,
    .bounding_height = 32,
    .origin_x = 0,
    .origin_y = 0
};

/* Animation: Part frame ranges per state */
/* STATE_ALIVE: Frames 0-1 (enemy animation) */
static const retro_part_anim_t g_enemy_alive_anims[] = {
    { .start_frame = 0, .frame_count = ENEMY_FRAMES, .speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP },
    { .start_frame = 0, .frame_count = ENEMY_FRAMES, .speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP },
    { .start_frame = 0, .frame_count = ENEMY_FRAMES, .speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP },
    { .start_frame = 0, .frame_count = ENEMY_FRAMES, .speed = ENEMY_ANIM_SPEED, .flags = PART_FLAG_ANIM_LOOP },
};

/* STATE_EXPLODING: Frames 2-9 (explosion animation, plays once) */
static const retro_part_anim_t g_enemy_explode_anims[] = {
    { .start_frame = ENEMY_FRAMES, .frame_count = EXPLODE_FRAMES, .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
    { .start_frame = ENEMY_FRAMES, .frame_count = EXPLODE_FRAMES, .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
    { .start_frame = ENEMY_FRAMES, .frame_count = EXPLODE_FRAMES, .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
    { .start_frame = ENEMY_FRAMES, .frame_count = EXPLODE_FRAMES, .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
};

/* STATE_DEAD: No frames (invisible, awaiting cleanup) */
static const retro_part_anim_t g_enemy_dead_anims[] = {
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
};

/* Animation state definitions */
static const retro_anim_state_def_t g_enemy_states[] = {
    { .name = "alive",     .part_anims = g_enemy_alive_anims,
      .duration = 0,       /* Infinite - external trigger to explode */
      .next_state = ENEMY_STATE_ALIVE, .flags = 0 },
    { .name = "exploding", .part_anims = g_enemy_explode_anims,
      .duration = EXPLODE_FRAMES * EXPLODE_ANIM_SPEED,  /* Duration of explosion */
      .next_state = ENEMY_STATE_DEAD, .flags = 0 },     /* Auto-transition to DEAD */
    { .name = "dead",      .part_anims = g_enemy_dead_anims,
      .duration = 0,       /* Infinite - external cleanup */
      .next_state = ENEMY_STATE_DEAD, .flags = 0 },
};

/* Complete animation set for enemy */
static const retro_anim_set_t g_enemy_anims = {
    .states = g_enemy_states,
    .state_count = 3,
    .default_state = ENEMY_STATE_ALIVE
};

/* Map dimensions - 22 tiles wide for ±16px horizontal scroll */
#define MAP_WIDTH        22      /* 352 pixels = 320 visible + ±16 scroll */
#define MAP_HEIGHT       256     /* 4096 pixels tall (longer level) */
#define TILES_X          22      /* Buffer tile columns (matches map width) */

/*============================================================================
 * PRODUCTION TILESET - Ground_Tile industrial structures
 *============================================================================*/
#define GROUND_TILE_COUNT 19
#define STAR_TILE_COUNT    6
#define NUM_TILES         (GROUND_TILE_COUNT + STAR_TILE_COUNT)
#define GROUND_DATA_BYTES ((uint32_t)GROUND_TILE_COUNT * TILE_SIZE * TILE_SIZE)
#define STAR_DATA_BYTES   ((uint32_t)STAR_TILE_COUNT * TILE_SIZE * TILE_SIZE)
#define TILE_DATA_BYTES   (GROUND_DATA_BYTES + STAR_DATA_BYTES)

/* Ground_Tile.png is a complete industrial deck kit. */
#define T_FRAME_NW          0
#define T_FRAME_N           1
#define T_FRAME_NE          2
#define T_FRAME_W           3
#define T_FRAME_CENTER      4
#define T_FRAME_E           5
#define T_FRAME_SW          6
#define T_FRAME_S           7
#define T_FRAME_SE          8
#define T_REACTOR_CORE      9
#define T_POWER_BUS        10
#define T_ENERGY_DIAGONAL  11
#define T_PANEL_A          12
#define T_PANEL_B          13
#define T_PANEL_C          14
#define T_PANEL_D          15
#define T_BULKHEAD_H       16
#define T_BULKHEAD_V_WIDE  17
#define T_BULKHEAD_V       18
#define T_SPACE_A          19
#define T_SPACE_B          20
#define T_SPACE_C          21
#define T_SPACE_DENSE      22
#define T_SPACE_VOID       23
#define T_SPACE_E          24

static uint8_t __far (*g_tile_data)[16][16] = NULL;
static uint16_t g_tile_cache[NUM_TILES];
static uint16_t g_ground_tileset_vram;
static uint16_t g_star_tileset_vram;
static const uint8_t g_star_animation_ticks[STAR_TILE_COUNT] = {
    12, 9, 6, 3, 0, 7
};
static const uint8_t g_star_animation_phase[STAR_TILE_COUNT] = {
    0, 3, 7, 11, 0, 13
};
static retro_palette_bank_t g_ground_palette_bank;
static retro_palette_bank_t g_star_palette_bank;
static retro_palette_bank_t g_player_palette_bank;
static retro_palette_bank_t g_effect_palette_bank;
static retro_palette_bank_t g_enemy_palette_bank;
static retro_palette_bank_t g_explosion_palette_bank;
static retro_palette_bank_t g_hud_palette_bank;

static int load_tile_assets(void)
{
    file_load_error_t err;
    uint32_t bytes_read = 0;

    g_tile_data = (uint8_t __far (*)[16][16])_fmalloc(TILE_DATA_BYTES);
    if (!g_tile_data) {
        printf("ERROR: Cannot allocate tile data\n");
        return 0;
    }

    err = file_load_raw(TILES_BIN, g_tile_data, GROUND_DATA_BYTES, &bytes_read);
    if (err != FILE_LOAD_OK || bytes_read != GROUND_DATA_BYTES) {
        printf("ERROR: Failed to load %s (%lu/%lu bytes)\n",
               TILES_BIN, bytes_read, GROUND_DATA_BYTES);
        _ffree(g_tile_data);
        g_tile_data = NULL;
        return 0;
    }

    bytes_read = 0;
    err = file_load_raw(STARS_BIN, g_tile_data + GROUND_TILE_COUNT,
                        STAR_DATA_BYTES, &bytes_read);
    if (err != FILE_LOAD_OK || bytes_read != STAR_DATA_BYTES) {
        printf("ERROR: Failed to load %s (%lu/%lu bytes)\n",
               STARS_BIN, bytes_read, STAR_DATA_BYTES);
        _ffree(g_tile_data);
        g_tile_data = NULL;
        return 0;
    }

    return 1;
}

/*============================================================================
 * FIRE PALETTE (from shmup_pack)
 *============================================================================*/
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

/* Blue/cyan flame palette for front retro-thrusters (modern sci-fi look) */
static const uint8_t g_blue_fire_palette_base[BLUE_FIRE_COLOR_COUNT][3] = {
    { 63, 63, 63 },  /* White core */
    { 48, 56, 63 },  /* Pale cyan */
    { 32, 48, 63 },  /* Light cyan */
    { 16, 40, 63 },  /* Cyan */
    {  8, 32, 56 },  /* Blue-cyan */
    {  4, 24, 48 },  /* Medium blue */
    {  2, 16, 40 },  /* Deep blue */
    {  0,  8, 32 }   /* Dark blue */
};

static const uint8_t g_hud_palette_base[16][3] = {
    {  0,  0,  0 },  /* Black separator */
    {  2,  5,  8 },  /* Display well */
    {  4,  9, 13 },  /* Recessed panel */
    {  6, 13, 18 },  /* Console shell */
    {  9, 17, 22 },  /* Dark bevel */
    { 14, 25, 30 },  /* Mid bevel */
    { 24, 39, 43 },  /* Highlight bevel */
    {  5, 18, 21 },  /* Grid line */
    {  0, 20, 24 },  /* Cyan shadow */
    {  0, 42, 48 },  /* Cyan status */
    { 24, 59, 63 },  /* Cyan highlight */
    { 24,  8,  2 },  /* Warning shadow */
    { 53, 20,  3 },  /* Warning orange */
    { 63, 43, 10 },  /* Warning amber */
    { 31, 37, 39 },  /* Muted label */
    { 63, 63, 63 }   /* Text white */
};

/*============================================================================
 * SPRITE DATA - Loaded from disk, stored in RAM for RAM→VRAM blitting
 * 
 * RAM sprites are faster than VRAM cache for masked sprites because:
 * - RAM reads are instant (no VGA latch delays)
 * - Only VRAM writes needed (no read-modify-write)
 * - Better cache locality in RAM
 *============================================================================*/

/*============================================================================
 * SHARED SPRITE LOAD BUFFER
 * Reused for all disk-loaded sprites. Convert immediately, then reuse.
 * Largest sprite: explosion = 4 quads × 8 frames × 256 bytes = 8KB
 *============================================================================*/
#define SPRITE_LOAD_BUFFER_SIZE (EXPLODE_QUADS * 256 * EXPLODE_FRAMES)
static uint8_t __far g_sprite_load_buffer[SPRITE_LOAD_BUFFER_SIZE];

/* Player sprite - strided format for RAM→VRAM batch blitter (16 bytes per row) */
static uint8_t __far g_player_ram[PLAYER_QUADS][256];                /* Center/forward sprite */
static uint8_t __far g_player_ram_tilt_mid[PLAYER_QUADS][256];       /* Right-tilted intermediate (frame 0) */
static uint8_t __far g_player_ram_tilt_full[PLAYER_QUADS][256];      /* Right-tilted full (frame 1) */
static uint8_t __far g_player_ram_tilt_mid_mirror[PLAYER_QUADS][256];  /* Left-tilted intermediate (mirrored) */
static uint8_t __far g_player_ram_tilt_full_mirror[PLAYER_QUADS][256]; /* Left-tilted full (mirrored) */

/* Ship tilt animation - uses engine's actor tilt system.
 * tilt_visual ranges -2 to +2: -2=full left, -1=mid left, 0=center, +1=mid right, +2=full right */
static retro_actor_tilt_t g_player_tilt;
#define TILT_STEP_DELAY 3  /* Frames between each tilt step */

/* Flame sprites (procedural, 3 frames for animation) - kept in DGROUP since they're built in code */
#define FLAME_FRAMES 3
#define FLAME_ANIM_SPEED 4  /* Frames between animation changes */
static uint8_t (*g_flame_sprite)[16][16];  /* malloc'd to save DGROUP */
static uint8_t __far g_flame_ram[FLAME_FRAMES][256];  /* Final strided format */
static uint8_t g_flame_anim_frame = 0;
static uint8_t g_flame_anim_timer = 0;

/* Front flame sprites (blue, points upward for braking, 3 frames) */
static uint8_t (*g_front_flame_sprite)[16][16];  /* malloc'd to save DGROUP */
static uint8_t __far g_front_flame_ram[FLAME_FRAMES][256];  /* Final strided format */

/* Bullet sprite (RAM-based) - uses shared load buffer, only _ram is kept */
static uint8_t __far g_bullet_ram[256];            /* Converted to strided format */

/* Enemy sprite (32x32 with 2 animation frames) - uses shared load buffer */
static uint8_t __far g_enemy1_ram[ENEMY_FRAMES][ENEMY_QUADS][256];     /* Strided format per frame */

/* Explosion sprite (32x32 with 8 animation frames) - uses shared load buffer */
static uint8_t __far g_explode_ram[EXPLODE_FRAMES][EXPLODE_QUADS][256];     /* Strided format per frame */


/* Bullet pool configuration - using engine's projectile system */
#define MAX_BULLETS       16
#define BULLET_SPEED      -6   /* Negative = upward in world Y */
#define FIRE_COOLDOWN     8    /* Frames between shots */

/* Enemy bullet configuration - uses bullet pattern system */
#define MAX_ENEMY_BULLETS 16
#define ENEMY_FIRE_RATE   90   /* Frames between enemy shots (1.5s at 60fps) */
#define ENEMY_BULLET_SPEED 2   /* Pixels/frame downward (slower than player bullets) */

/* Projectile pool replaces manual bullet_t array */
static retro_projectile_pool_t g_projectile_pool;
static uint8_t g_fire_cooldown = 0;

/* Enemy bullet pool - separate from player bullets */
static retro_projectile_pool_t g_enemy_bullet_pool;

/* Shared sideband allocator for tile frames and sprite backgrounds. */
static retro_vram_cache_t g_vram_cache;

static uint16_t alloc_sprite_bg_vram(void)
{
    uint16_t background = retro_vram_cache_alloc(
        &g_vram_cache, SCRATCH_COLS, SCRATCH_ROWS);

    if (background == VRAM_CACHE_INVALID) {
        printf("ERROR: VRAM sprite background cache exhausted\n");
        exit(1);
    }
    return background;
}

/* Palette system */
static retro_palette_t g_palette_sys;
static uint8_t *g_base_palette;  /* malloc'd to save DGROUP */

/* Player position:
 * screen_x/y = position on screen (0-288 for 32px wide sprite)
 * world_x/y = position in world coordinates (for projectile spawning)
 * For shmups, screen_y is the primary vertical control; world_y is derived.
 */
static int16_t g_player_screen_x = 140;
static int16_t g_player_screen_y = 140;
static int16_t g_player_world_x = 0;  /* World X for scroll centering */
static int16_t g_player_world_y = 0;  /* World Y (derived from screen_y + clamped scroll) */

/* Vertical movement state for exhaust flame switching */
static int8_t g_vertical_move = 0;  /* -1=up (forward), 0=neutral, 1=down (backward) */

/*============================================================================
 * MAP DATA
 *============================================================================*/
static uint8_t *g_map;  /* Dynamically allocated to keep DGROUP under 64KB */

/*============================================================================
 * PAGE FLIP STATE - using engine's pageflip system
 *============================================================================*/
static retro_pageflip_t g_pageflip;

/* Tilemap state (used for tile cache management) */
static retro_modex_tilemap_t g_tilemap;

/* Camera system */
static retro_camera_t g_camera;

/* Viewport for visibility culling */
static retro_viewport_t g_viewport;

/* Spawn manager for enemies */
static retro_spawn_manager_t g_spawn_manager;

/* Enemy composite actors - replacing separate enemy/explosion systems */
static retro_composite_actor_t *g_enemy_actors;

/* Shmup collision detection (SoA, brute-force AABB) */
static retro_shmup_collider_t g_collider;

/* Per-part clip tracking now lives inside retro_part_instance_t (clip_top[page], clip_bottom[page]) */

/* Sprite batch for efficient rendering (4 plane switches total!)
 * ALL sprites (player, flames, enemies, bullets) go through this batch. */
static retro_sprite_batch_t g_sprite_batch;
/* Batch capacity needs room for: enemies(MAX*4) + player(4) + bullets(MAX) + enemy_bullets(MAX) */
#define BATCH_VRAM_CAPACITY  32
#define BATCH_RAM_CAPACITY   (MAX_ENEMIES * ENEMY_QUADS + PLAYER_QUADS + MAX_BULLETS + MAX_ENEMY_BULLETS)
static retro_sprite_batch_entry_t *g_batch_entries;
static retro_sprite_batch_entry_ram_t *g_batch_ram_entries;

/* HUD state */
static retro_text_state_t g_hud_text;
static uint32_t g_score = 0;
static uint32_t g_hud_score = 0xFFFFFFFFUL;  /* Force initial draw */
#define HUD_BLACK_COLOR       (HUD_BANK_START + 0)
#define HUD_BG_COLOR          (HUD_BANK_START + 1)
#define HUD_PANEL_COLOR       (HUD_BANK_START + 2)
#define HUD_SHELL_COLOR       (HUD_BANK_START + 3)
#define HUD_EDGE_DARK_COLOR   (HUD_BANK_START + 4)
#define HUD_EDGE_COLOR        (HUD_BANK_START + 5)
#define HUD_EDGE_LIGHT_COLOR  (HUD_BANK_START + 6)
#define HUD_GRID_COLOR        (HUD_BANK_START + 7)
#define HUD_CYAN_DARK_COLOR   (HUD_BANK_START + 8)
#define HUD_CYAN_COLOR        (HUD_BANK_START + 9)
#define HUD_CYAN_LIGHT_COLOR  (HUD_BANK_START + 10)
#define HUD_WARNING_DARK      (HUD_BANK_START + 11)
#define HUD_WARNING_COLOR     (HUD_BANK_START + 12)
#define HUD_WARNING_LIGHT     (HUD_BANK_START + 13)
#define HUD_MUTED_COLOR       (HUD_BANK_START + 14)
#define HUD_FG_COLOR          (HUD_BANK_START + 15)
#define SCORE_PER_KILL 100

/* Combined enemy+explosion RAM sprite data for composite actors.
 * Layout: [quad][frame][256 bytes] - QUAD FIRST so frames are contiguous per part!
 * This allows composite actor to do: sprite_ram + (frame * 256)
 * FAR memory to save DGROUP (4*10*256 = 10KB!) */
#define TOTAL_ENEMY_FRAMES (ENEMY_FRAMES + EXPLODE_FRAMES)  /* 2 + 8 = 10 */
static uint8_t __far g_enemy_combined_ram[ENEMY_QUADS][TOTAL_ENEMY_FRAMES][256];

/* Per-enemy spawn base coordinates (saved at spawn time, not re-looked up) */
static int16_t g_enemy_spawn_x[MAX_ENEMIES];    /* Base X from spawn definition */
static int16_t g_enemy_spawn_y[MAX_ENEMIES];    /* Base Y from spawn definition */

/* Path templates for enemy movement */
static retro_path_t g_enemy_paths[MAX_ENEMIES];  /* Runtime path state per enemy */

/* Path keyframe data (static level data) 
 * NOTE: Paths are RELATIVE to spawn position, so Y=0 means at spawn_y.
 * Spawn_y = -32 places enemy above screen, path then moves it down. */
/* Path 0: Straight down */
static const retro_path_keyframe_t g_path0_keyframes[] = {
    {   0,   0,   0 },    /* Start at spawn position */
    {   0, 280, 180 }     /* End below screen (3 seconds at 60fps) */
};

/* Path 1: Diagonal left-to-right */
static const retro_path_keyframe_t g_path1_keyframes[] = {
    {   0,   0,   0 },    /* Start at spawn position */
    { 160, 132,  90 },    /* Move to center */
    { 320, 280, 180 }     /* Exit bottom-right */
};

/* Path 2: Sine wave pattern (zigzag) */
static const retro_path_keyframe_t g_path2_keyframes[] = {
    {   0,   0,   0 },    /* Start at spawn position */
    { -80,  82,  45 },    /* Zigzag left (relative to spawn_x) */
    {  80, 132,  90 },    /* Zigzag right */
    { -80, 182, 135 },    /* Zigzag left */
    {  80, 232, 180 },    /* Zigzag right */
    {   0, 280, 225 }     /* Exit center-bottom */
};

/* Spawn definitions - enemies triggered at specific scroll positions.
 * For upward-scrolling shmup (scroll_y decreases from max toward 0):
 * - trigger_y = max_scroll_y - distance_from_start
 * - max_scroll_y = MAP_HEIGHT * TILE_SIZE - GAME_HEIGHT = 256*16-168 = 3928
 * - Spawns MUST be sorted in DESCENDING order (highest trigger_y first)
 * - Scroll speed is 0.5 px/frame @ 70fps = 35 px/sec
 *   So 50px = ~1.4s, 100px = ~2.9s, etc. */
static const retro_spawn_def_t g_level_spawns[] = {
    /* trigger_y, spawn_x, spawn_y, enemy_type, path_id, flags, delay */
    /* Distance: 50px (~1.4s) → trigger_y = 3846 */
    { 3846,  160, -32,  0, 0, 0, 0 },   /* First enemy, straight down */
    /* Distance: 100px (~2.9s) → trigger_y = 3796 */
    { 3796,   80, -32,  0, 1, 0, 0 },   /* Diagonal entry left */
    { 3796,  240, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },  /* Diagonal entry right */
    /* Distance: 175px (~5s) → trigger_y = 3721 */
    { 3721,  160, -32,  0, 2, 0, 0 },   /* Zigzag pattern */
    /* Distance: 250px (~7s) → trigger_y = 3646 */
    { 3646,   60, -32,   0, 0, 0, 0 },   /* Wave of straight-down enemies */
    { 3646,  144, -80,   0, 0, 0, 0 },   /* 48px above first */
    { 3646,  228, -128,  0, 0, 0, 0 },   /* 96px above first */
    /* Distance: 350px (~10s) → trigger_y = 3546 */
    { 3546,   60, -32,  0, 2, 0, 0 },   /* Zigzag left side */
    { 3546,  260, -32,  0, 2, SPAWN_FLAG_MIRROR_X, 0 },  /* Zigzag right side */
    /* Distance: 450px (~13s) → trigger_y = 3446 */
    { 3446,  160, -32,  0, 1, 0, 0 },   /* More diagonal entries */
    /* Distance: 550px (~16s) → trigger_y = 3346 */
    { 3346,   60, -32,   0, 0, 0, 0 },   /* Another wave */
    { 3346,  144, -80,   0, 0, 0, 0 },   /* 48px above first */
    { 3346,  228, -128,  0, 0, 0, 0 },   /* 96px above first */
    /* Distance: 650px (~19s) → trigger_y = 3246 */
    { 3246,  160, -32,  0, 2, 0, 0 },   /* Final zigzag */
};
#define NUM_SPAWNS (sizeof(g_level_spawns) / sizeof(g_level_spawns[0]))

/* Player sprite state for batch rendering (per quad, per page) */
static retro_pageflip_sprite_t g_player_state[PLAYER_QUADS];

/* Flame sprite state for batch rendering (per page) */
static retro_pageflip_sprite_t g_flame_state;
static retro_pageflip_sprite_t g_front_flame_state;

/* Bullet state for batch rendering (per bullet, per page) */
static retro_pageflip_sprite_t g_bullet_state[MAX_BULLETS];

/* Enemy bullet state for batch rendering (per bullet, per page) */
static retro_pageflip_sprite_t g_enemy_bullet_state[MAX_ENEMY_BULLETS];

/* Helper function to get current player sprite for a given quad */
static uint8_t __far *get_current_player_sprite(int quad_index)
{
    switch (g_player_tilt.tilt_visual) {
        case 2:
            return g_player_ram_tilt_full[quad_index];
        case 1:
            return g_player_ram_tilt_mid[quad_index];
        case -1:
            return g_player_ram_tilt_mid_mirror[quad_index];
        case -2:
            return g_player_ram_tilt_full_mirror[quad_index];
        default:  /* 0 = center */
            return g_player_ram[quad_index];
    }
}

/* Scroll position (shared between pages, but sync'd during streaming) */
static int16_t g_scroll_x = 0;
static int16_t g_scroll_y = 0;
static int32_t g_scroll_x_fp = 0;  /* 8.8 fixed-point for sub-pixel scroll */
static int32_t g_scroll_y_fp = 0;  /* 8.8 fixed-point for sub-pixel scroll */

/* 8.8 fixed-point scroll speed (0.5 px/frame = 0x0080) */
#define SCROLL_SPEED_FP  0x0020  /* 0.125 px/frame - slow for debug */

/*============================================================================
 * VRAM POINTER
 *============================================================================*/
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

#if VERIFY_TILE_VRAM
typedef struct {
    uint32_t mismatches;
    uint16_t first_addr;
    uint8_t first_plane;
    uint8_t first_expected;
    uint8_t first_actual;
} tile_vram_verify_t;

static tile_vram_verify_t g_verify_cache;
static tile_vram_verify_t g_verify_page_before_hud[2];
static tile_vram_verify_t g_verify_page_after_hud[2];

static void record_vram_mismatch(tile_vram_verify_t *result,
                                 uint16_t addr, uint8_t plane,
                                 uint8_t expected, uint8_t actual)
{
    if (result->mismatches == 0) {
        result->first_addr = addr;
        result->first_plane = plane;
        result->first_expected = expected;
        result->first_actual = actual;
    }
    result->mismatches++;
}

static void verify_tile_cache(tile_vram_verify_t *result)
{
    uint8_t plane;
    int tile, row, byte_col;

    memset(result, 0, sizeof(*result));
    outp(0x3CE, 0x05); outp(0x3CF, 0x40);  /* Read Mode 0 */

    for (plane = 0; plane < 4; plane++) {
        outp(0x3CE, 0x04); outp(0x3CF, plane);
        for (tile = 0; tile < NUM_TILES; tile++) {
            int storage_rows =
                (tile >= GROUND_TILE_COUNT) ? TILE_SIZE * 2 : TILE_SIZE;
            uint8_t palette_offset =
                (tile >= GROUND_TILE_COUNT)
                    ? g_star_palette_bank.start_index : 0;

            for (row = 0; row < storage_rows; row++) {
                for (byte_col = 0; byte_col < 4; byte_col++) {
                    uint16_t addr = g_tile_cache[tile] +
                        (uint16_t)row * SCREEN_STRIDE + byte_col;
                    uint8_t expected = (uint8_t)(
                        g_tile_data[tile][row & (TILE_SIZE - 1)]
                                   [byte_col * 4 + plane] + palette_offset);
                    uint8_t actual = g_vram[addr];
                    if (actual != expected) {
                        record_vram_mismatch(result, addr, plane,
                                             expected, actual);
                    }
                }
            }
        }
    }

    outp(0x3CE, 0x04); outp(0x3CF, 0x00);
}

static void verify_tile_page(int page, tile_vram_verify_t *result)
{
    uint16_t page_col;
    uint8_t plane;
    int left_tile, right_tile, top_tile, bottom_tile;
    int map_row, map_col, row, byte_col;

    memset(result, 0, sizeof(*result));
    page_col = retro_pageflip_get_page_col(&g_pageflip, page);
    left_tile = g_scroll_x >> 4;
    right_tile = (g_scroll_x + SCREEN_WIDTH) >> 4;
    top_tile = g_scroll_y >> 4;
    bottom_tile = (g_scroll_y + GAME_HEIGHT) >> 4;
    if (right_tile >= MAP_WIDTH) right_tile = MAP_WIDTH - 1;
    if (bottom_tile >= MAP_HEIGHT) bottom_tile = MAP_HEIGHT - 1;

    outp(0x3CE, 0x05); outp(0x3CF, 0x40);  /* Read Mode 0 */
    for (plane = 0; plane < 4; plane++) {
        outp(0x3CE, 0x04); outp(0x3CF, plane);
        for (map_row = top_tile; map_row <= bottom_tile; map_row++) {
            uint16_t buf_pixel_y =
                (uint16_t)((map_row * TILE_SIZE) % BUFFER_ROWS);
            int buf_col = left_tile % TILES_X;

            for (map_col = left_tile; map_col <= right_tile; map_col++) {
                uint8_t tile_idx = g_map[map_row * MAP_WIDTH + map_col];
                uint8_t palette_offset =
                    (tile_idx >= GROUND_TILE_COUNT)
                        ? g_star_palette_bank.start_index : 0;
                uint8_t phase = 0;
                uint16_t tile_dest = page_col +
                    (uint16_t)(buf_col + map_col - left_tile) * 4 +
                    buf_pixel_y * SCREEN_STRIDE;

                if (g_tilemap.tile_animation_lookup[tile_idx] != 0) {
                    phase = g_tilemap.tile_animations[
                        g_tilemap.tile_animation_lookup[tile_idx] - 1]
                            .current_frame;
                }

                for (row = 0; row < TILE_SIZE; row++) {
                    for (byte_col = 0; byte_col < 4; byte_col++) {
                        uint16_t addr = tile_dest +
                            (uint16_t)row * SCREEN_STRIDE + byte_col;
                        uint8_t expected = (uint8_t)(
                            g_tile_data[tile_idx]
                                       [(row + phase) & (TILE_SIZE - 1)]
                                       [byte_col * 4 + plane] +
                            palette_offset);
                        uint8_t actual = g_vram[addr];
                        if (actual != expected) {
                            record_vram_mismatch(result, addr, plane,
                                                 expected, actual);
                        }
                    }
                }
            }
        }
    }

    outp(0x3CE, 0x04); outp(0x3CF, 0x00);
}

static void print_vram_verify(FILE *stream, const char *label,
                              const tile_vram_verify_t *result)
{
    fprintf(stream, "%-17s mismatches=%lu", label, result->mismatches);
    if (result->mismatches != 0) {
        fprintf(stream, " first=%04X plane=%u expected=%02X actual=%02X",
                result->first_addr, result->first_plane,
                result->first_expected, result->first_actual);
    }
    fprintf(stream, "\n");
}
#endif

/*============================================================================
 * LEVEL 1 MAP - THE AEGIS ARRAY
 *
 * Gameplay travels from row 255 toward row 0. The level begins on a launch
 * deck, crosses damaged orbital works and a live power causeway, tightens
 * into a reactor trench, then opens into a fortified boss arena.
 *============================================================================*/
static void map_set_tile(int x, int y, uint8_t tile)
{
    if ((unsigned)x < MAP_WIDTH && (unsigned)y < MAP_HEIGHT) {
        g_map[y * MAP_WIDTH + x] = tile;
    }
}

static void map_fill_rect(int x, int y, int width, int height, uint8_t tile)
{
    int px, py;

    for (py = y; py < y + height; py++) {
        for (px = x; px < x + width; px++) {
            map_set_tile(px, py, tile);
        }
    }
}

static void map_hline(int x, int y, int width, uint8_t tile)
{
    int px;

    for (px = x; px < x + width; px++) {
        map_set_tile(px, y, tile);
    }
}

static void map_vline(int x, int y, int height, uint8_t tile)
{
    int py;

    for (py = y; py < y + height; py++) {
        map_set_tile(x, py, tile);
    }
}

static void map_frame(int x, int y, int width, int height, uint8_t center)
{
    int px, py;

    if (width < 2 || height < 2) return;

    if (width > 2 && height > 2) {
        map_fill_rect(x + 1, y + 1, width - 2, height - 2, center);
    }

    map_set_tile(x, y, T_FRAME_NW);
    map_set_tile(x + width - 1, y, T_FRAME_NE);
    map_set_tile(x, y + height - 1, T_FRAME_SW);
    map_set_tile(x + width - 1, y + height - 1, T_FRAME_SE);

    for (px = x + 1; px < x + width - 1; px++) {
        map_set_tile(px, y, T_FRAME_N);
        map_set_tile(px, y + height - 1, T_FRAME_S);
    }
    for (py = y + 1; py < y + height - 1; py++) {
        map_set_tile(x, py, T_FRAME_W);
        map_set_tile(x + width - 1, py, T_FRAME_E);
    }
}

static void map_reactor_module(int x, int y)
{
    map_set_tile(x,     y,     T_FRAME_NW);
    map_set_tile(x + 1, y,     T_FRAME_N);
    map_set_tile(x + 2, y,     T_FRAME_NE);
    map_set_tile(x,     y + 1, T_FRAME_W);
    map_set_tile(x + 1, y + 1, T_REACTOR_CORE);
    map_set_tile(x + 2, y + 1, T_FRAME_E);
    map_set_tile(x,     y + 2, T_FRAME_SW);
    map_set_tile(x + 1, y + 2, T_FRAME_S);
    map_set_tile(x + 2, y + 2, T_FRAME_SE);
}

static void map_diagonal(int x, int y, int count, int step_x, int step_y)
{
    int i;

    for (i = 0; i < count; i++) {
        map_set_tile(x, y, T_ENERGY_DIAGONAL);
        x += step_x;
        y += step_y;
    }
}

static void generate_map(void)
{
    int x, y;
    uint8_t detail;

    /* Sparse space beneath the authored structures, with restrained variation. */
    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            detail = (uint8_t)((x * 11 + y * 7 + (x >> 1) + (y >> 2)) & 31);
            if (detail < 18) {
                g_map[y * MAP_WIDTH + x] = T_SPACE_VOID;
            } else if (detail < 24) {
                g_map[y * MAP_WIDTH + x] = T_SPACE_A;
            } else if (detail < 28) {
                g_map[y * MAP_WIDTH + x] = T_SPACE_B;
            } else if (detail < 31) {
                g_map[y * MAP_WIDTH + x] = T_SPACE_E;
            } else {
                g_map[y * MAP_WIDTH + x] = T_SPACE_C;
            }
        }
    }

    /* Stage 1, rows 224-255: launch deck and illuminated flight lane. */
    map_fill_rect(7, 224, 8, 32, T_PANEL_A);
    map_frame(0, 224, 6, 32, T_FRAME_CENTER);
    map_frame(16, 224, 6, 32, T_FRAME_CENTER);
    map_vline(6, 224, 32, T_BULKHEAD_V_WIDE);
    map_vline(15, 224, 32, T_BULKHEAD_V_WIDE);
    map_vline(8, 224, 32, T_BULKHEAD_V);
    map_vline(13, 224, 32, T_BULKHEAD_V);
    map_reactor_module(1, 230);
    map_reactor_module(18, 230);
    map_reactor_module(1, 247);
    map_reactor_module(18, 247);
    map_hline(9, 228, 4, T_POWER_BUS);
    map_hline(9, 236, 4, T_POWER_BUS);
    map_hline(9, 244, 4, T_POWER_BUS);
    map_hline(9, 252, 4, T_POWER_BUS);
    map_hline(0, 223, 8, T_BULKHEAD_H);
    map_hline(14, 223, 8, T_BULKHEAD_H);
    map_hline(8, 223, 6, T_POWER_BUS);

    /* Stage 2, rows 200-223: service apron and paired generator halls. */
    map_frame(0, 201, 7, 22, T_FRAME_CENTER);
    map_frame(15, 201, 7, 22, T_FRAME_CENTER);
    map_fill_rect(8, 200, 6, 23, T_PANEL_A);
    map_vline(7, 200, 23, T_BULKHEAD_V_WIDE);
    map_vline(14, 200, 23, T_BULKHEAD_V_WIDE);
    map_reactor_module(2, 211);
    map_reactor_module(17, 204);
    map_hline(8, 203, 6, T_POWER_BUS);
    map_hline(8, 211, 6, T_POWER_BUS);
    map_hline(8, 219, 6, T_POWER_BUS);
    map_diagonal(8, 217, 4, 1, -1);
    map_diagonal(13, 209, 4, -1, -1);
    map_hline(0, 200, 8, T_BULKHEAD_H);
    map_hline(14, 200, 8, T_BULKHEAD_H);

    /* Stage 3, rows 160-199: shattered shipyard with broken conduits. */
    map_hline(0, 198, 7, T_BULKHEAD_H);
    map_hline(10, 198, 5, T_BULKHEAD_H);
    map_hline(18, 198, 4, T_BULKHEAD_H);
    map_vline(5, 180, 18, T_BULKHEAD_V);
    map_vline(16, 160, 16, T_BULKHEAD_V_WIDE);
    map_reactor_module(1, 185);
    map_reactor_module(12, 177);
    map_reactor_module(18, 164);
    map_hline(6, 191, 5, T_POWER_BUS);
    map_hline(0, 173, 7, T_POWER_BUS);
    map_hline(11, 166, 5, T_POWER_BUS);
    map_diagonal(6, 196, 6, 1, -1);
    map_diagonal(15, 181, 5, -1, -1);
    map_diagonal(7, 169, 4, 1, -1);
    map_hline(0, 160, 5, T_BULKHEAD_H);
    map_hline(8, 160, 6, T_BULKHEAD_H);
    map_hline(18, 160, 4, T_BULKHEAD_H);

    /* Stage 4, rows 120-159: live power causeway and reactor relays. */
    map_vline(3, 120, 40, T_BULKHEAD_V);
    map_vline(18, 120, 40, T_BULKHEAD_V);
    map_hline(4, 124, 14, T_POWER_BUS);
    map_hline(4, 136, 14, T_POWER_BUS);
    map_hline(4, 148, 14, T_POWER_BUS);
    map_hline(4, 158, 14, T_POWER_BUS);
    map_reactor_module(0, 145);
    map_reactor_module(19, 133);
    map_reactor_module(9, 126);
    map_diagonal(4, 155, 6, 1, -1);
    map_diagonal(17, 143, 6, -1, -1);
    map_diagonal(4, 131, 6, 1, -1);
    map_hline(0, 159, 4, T_BULKHEAD_H);
    map_hline(18, 159, 4, T_BULKHEAD_H);

    /* Stage 5, rows 72-119: alternating reactor trench chicanes. */
    map_frame(0, 104, 5, 16, T_FRAME_CENTER);
    map_frame(17, 104, 5, 16, T_FRAME_CENTER);
    map_reactor_module(1, 110);
    map_reactor_module(18, 105);
    map_hline(0, 115, 5, T_POWER_BUS);
    map_hline(17, 108, 5, T_POWER_BUS);

    map_frame(0, 88, 7, 16, T_FRAME_CENTER);
    map_frame(18, 88, 4, 16, T_FRAME_CENTER);
    map_reactor_module(2, 94);
    map_reactor_module(18, 89);
    map_diagonal(7, 100, 4, 1, -1);
    map_hline(0, 103, 7, T_BULKHEAD_H);
    map_hline(18, 103, 4, T_BULKHEAD_H);

    map_frame(0, 72, 4, 16, T_FRAME_CENTER);
    map_frame(15, 72, 7, 16, T_FRAME_CENTER);
    map_reactor_module(0, 79);
    map_reactor_module(17, 74);
    map_diagonal(14, 84, 4, -1, -1);
    map_hline(0, 87, 4, T_BULKHEAD_H);
    map_hline(15, 87, 7, T_BULKHEAD_H);
    map_hline(0, 71, 6, T_BULKHEAD_H);
    map_hline(16, 71, 6, T_BULKHEAD_H);

    /* Stage 6, rows 40-71: fortified command approach. */
    map_frame(0, 40, 6, 32, T_FRAME_CENTER);
    map_frame(16, 40, 6, 32, T_FRAME_CENTER);
    map_vline(6, 40, 32, T_BULKHEAD_V_WIDE);
    map_vline(15, 40, 32, T_BULKHEAD_V_WIDE);
    map_reactor_module(1, 45);
    map_reactor_module(18, 45);
    map_reactor_module(1, 60);
    map_reactor_module(18, 60);
    map_hline(0, 54, 6, T_POWER_BUS);
    map_hline(16, 54, 6, T_POWER_BUS);
    map_hline(0, 66, 6, T_POWER_BUS);
    map_hline(16, 66, 6, T_POWER_BUS);
    map_diagonal(7, 67, 4, 1, -1);
    map_diagonal(14, 67, 4, -1, -1);
    map_hline(0, 40, 8, T_BULKHEAD_H);
    map_hline(14, 40, 8, T_BULKHEAD_H);
    map_hline(8, 40, 6, T_POWER_BUS);

    /* Final arena, rows 10-39: broad sightlines framed by defense pylons. */
    map_fill_rect(4, 10, 14, 30, T_PANEL_A);
    map_vline(0, 10, 30, T_BULKHEAD_V_WIDE);
    map_vline(21, 10, 30, T_BULKHEAD_V_WIDE);
    map_vline(2, 10, 30, T_BULKHEAD_V);
    map_vline(19, 10, 30, T_BULKHEAD_V);
    map_reactor_module(1, 15);
    map_reactor_module(18, 15);
    map_reactor_module(1, 28);
    map_reactor_module(18, 28);
    map_hline(3, 34, 4, T_POWER_BUS);
    map_hline(15, 34, 4, T_POWER_BUS);
    map_diagonal(4, 38, 4, 1, -1);
    map_diagonal(17, 38, 4, -1, -1);
    map_hline(0, 39, 7, T_BULKHEAD_H);
    map_hline(15, 39, 7, T_BULKHEAD_H);
    map_hline(7, 39, 8, T_POWER_BUS);

    /* Command gate, rows 0-9: the visual lock at the end of Level 1. */
    map_frame(4, 0, 14, 9, T_FRAME_CENTER);
    map_fill_rect(7, 2, 8, 5, T_BULKHEAD_V);
    map_vline(7, 1, 7, T_BULKHEAD_V_WIDE);
    map_vline(10, 1, 7, T_BULKHEAD_V);
    map_vline(14, 1, 7, T_BULKHEAD_V_WIDE);
    map_set_tile(10, 4, T_REACTOR_CORE);
    map_set_tile(11, 4, T_REACTOR_CORE);
    map_hline(0, 9, 6, T_BULKHEAD_H);
    map_hline(16, 9, 6, T_BULKHEAD_H);
    map_hline(6, 9, 10, T_POWER_BUS);
}

/*============================================================================
 * PALETTE + SPRITE BUILD (shmup_pack style)
 *============================================================================*/
static void init_palette_system(void)
{
    uint16_t i;
    int8_t err;
    
    memset(g_base_palette, 0, 768);

    retro_palette_init(&g_palette_sys, g_base_palette);

    err = retro_palette_bank_alloc_at(&g_palette_sys, 0,
                                      RETRO_PALETTE_BANK_16,
                                      &g_ground_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate ground palette bank\n");
    } else if (retro_palette_bank_load(&g_palette_sys, TILES_PAL,
                                       &g_ground_palette_bank) != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to load %s\n", TILES_PAL);
    }

    err = retro_palette_bank_alloc_at(&g_palette_sys, STARS_BANK_START,
                                      RETRO_PALETTE_BANK_8,
                                      &g_star_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate star palette bank\n");
    } else if (retro_palette_bank_load(&g_palette_sys, STARS_PAL,
                                       &g_star_palette_bank) != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to load %s\n", STARS_PAL);
    }

    err = retro_palette_bank_alloc_at(&g_palette_sys, PLAYER_BANK_START,
                                      RETRO_PALETTE_BANK_32,
                                      &g_player_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate player palette bank\n");
    } else if (retro_palette_bank_load(&g_palette_sys, PLAYER_PAL,
                                       &g_player_palette_bank) != RETRO_PALETTE_OK) {
        printf("Warning: Failed to load %s\n", PLAYER_PAL);
    }

    err = retro_palette_bank_alloc_at(&g_palette_sys, FIRE_BANK_START,
                                      RETRO_PALETTE_BANK_16,
                                      &g_effect_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate effect palette bank\n");
    }

    /* Orange fire palette entries (rear exhaust) */
    for (i = 0; i < FIRE_COLOR_COUNT; i++) {
        retro_palette_set_color(&g_palette_sys, (uint8_t)(FIRE_COLOR_START + i),
                                g_fire_palette_base[i][0],
                                g_fire_palette_base[i][1],
                                g_fire_palette_base[i][2]);
    }

    /* Blue fire palette entries (front exhaust) */
    for (i = 0; i < BLUE_FIRE_COLOR_COUNT; i++) {
        retro_palette_set_color(&g_palette_sys, (uint8_t)(BLUE_FIRE_COLOR_START + i),
                                g_blue_fire_palette_base[i][0],
                                g_blue_fire_palette_base[i][1],
                                g_blue_fire_palette_base[i][2]);
    }

    err = retro_palette_bank_alloc_at(&g_palette_sys, ENEMY1_BANK_START,
                                      RETRO_PALETTE_BANK_16,
                                      &g_enemy_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate enemy palette bank\n");
    } else if (retro_palette_bank_load(&g_palette_sys, ENEMY1_PAL,
                                       &g_enemy_palette_bank) != RETRO_PALETTE_OK) {
        printf("Warning: Failed to load %s\n", ENEMY1_PAL);
    }

    err = retro_palette_bank_alloc_at(&g_palette_sys, EXPLODE_BANK_START,
                                      RETRO_PALETTE_BANK_16,
                                      &g_explosion_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate explosion palette bank\n");
    } else if (retro_palette_bank_load(&g_palette_sys, EXPLODE_PAL,
                                       &g_explosion_palette_bank) != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to load %s\n", EXPLODE_PAL);
    }

    err = retro_palette_bank_alloc_at(&g_palette_sys, HUD_BANK_START,
                                      RETRO_PALETTE_BANK_16,
                                      &g_hud_palette_bank);
    if (err != RETRO_PALETTE_OK) {
        printf("ERROR: Failed to allocate HUD palette bank\n");
    } else {
        for (i = 0; i < 16; i++) {
            retro_palette_set_color(&g_palette_sys, (uint8_t)(HUD_BANK_START + i),
                                    g_hud_palette_base[i][0],
                                    g_hud_palette_base[i][1],
                                    g_hud_palette_base[i][2]);
        }
    }

    /* Keep the immutable effect source in sync with the composed palette. */
    memcpy(g_base_palette, g_palette_sys.work_palette, 768);

    /* Upload the fully composed palette. */
    retro_palette_upload(&g_palette_sys);
}

/* build_player_sprite() removed - player now loaded from PLAYER.BIN */

/* Plume shape data for rear exhaust (downward, rows 0-13) */
static const int8_t g_rear_plume_hw[3][16] = {
    { 1, 1, 2, 2, 2, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0 },   /* Short */
    { 1, 1, 2, 3, 3, 2, 2, 2, 2, 1, 1, 0, 0, 0, 0, 0 },   /* Medium */
    { 1, 2, 2, 3, 4, 3, 3, 2, 2, 2, 1, 1, 1, 1, 0, 0 },   /* Long */
};
static const uint8_t g_rear_plume_heat[3][16] = {
    { 0, 1, 2, 3, 2, 1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 1, 2, 3, 2, 1, 2, 3, 4, 5, 0, 0, 0, 0, 0 },
    { 0, 0, 1, 2, 3, 3, 2, 1, 2, 3, 4, 4, 5, 5, 0, 0 },
};

/* Plume shape data for front exhaust (upward, rows 2-15) */
static const int8_t g_front_plume_hw[3][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 1, 1 },   /* Short */
    { 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 3, 3, 2, 2, 1, 1 },   /* Medium */
    { 0, 0, 1, 1, 2, 2, 3, 3, 3, 4, 3, 3, 2, 2, 1, 1 },   /* Long */
};
static const uint8_t g_front_plume_heat[3][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 3, 2, 1, 2, 3, 4 },
    { 0, 0, 0, 0, 0, 5, 4, 3, 2, 1, 2, 3, 2, 3, 4, 5 },
    { 0, 0, 5, 5, 4, 3, 2, 1, 2, 3, 3, 2, 3, 4, 5, 5 },
};

/* Build a 3-frame animated flame sprite from plume shape data.
 * color_start: first palette index in the 8-color gradient
 * plume_hw:    half-width per row per frame (3 × 16)
 * plume_heat:  heat level per row per frame (3 × 16)
 * temp_buf:    [FLAME_FRAMES][16][16] temp pixel buffer
 * ram_buf:     [FLAME_FRAMES][256] final strided output */
static void build_flame_generic(uint8_t color_start,
                                 const int8_t plume_hw[3][16],
                                 const uint8_t plume_heat[3][16],
                                 uint8_t temp_buf[][16][16],
                                 uint8_t __far ram_buf[][256])
{
    int x, y, dist, frame;
    const int cx = 7;  /* Center at pixel 7 for even-width flame */

    memset(temp_buf, 0, FLAME_FRAMES * 16 * 16);

    for (frame = 0; frame < FLAME_FRAMES; frame++) {
        for (y = 0; y < 16; y++) {
            int hw = plume_hw[frame][y];
            uint8_t base_heat = plume_heat[frame][y];
            if (hw == 0) continue;

            for (x = cx - hw; x < cx + hw; x++) {
                uint8_t heat;
                if (x < 0 || x >= 16) continue;
                dist = (x < cx) ? (cx - x) : (x - cx);
                heat = base_heat + (uint8_t)dist;
                temp_buf[frame][y][x] = (uint8_t)(color_start + (heat < 8 ? heat : 7));
            }
        }

        /* Convert to strided RAM format (16 bytes per row) */
        {
            int row, col;
            for (row = 0; row < 16; row++)
                for (col = 0; col < 16; col++)
                    ram_buf[frame][row * 16 + col] = temp_buf[frame][row][col];
        }

        /* Reorder to plane-major layout for optimized blitter */
        retro_sprite_linear_to_plane_major(ram_buf[frame], 256);
    }
}

static void build_flame_sprite(void)
{
    build_flame_generic(FIRE_COLOR_START,
                        g_rear_plume_hw, g_rear_plume_heat,
                        g_flame_sprite, g_flame_ram);
}

static void build_front_flame_sprite(void)
{
    build_flame_generic(BLUE_FIRE_COLOR_START,
                        g_front_plume_hw, g_front_plume_heat,
                        g_front_flame_sprite, g_front_flame_ram);
}

/*============================================================================
 * LOAD PLAYER SPRITE FROM DISK
 * 
 * Loads PLAYER.BIN (center sprite) and PLAYERT.BIN (tilted sprite) from disk,
 * remaps palette, converts to strided RAM format.
 * Creates horizontally mirrored version of tilt for left movement.
 *============================================================================*/

static int load_player_sprite(void)
{
    file_load_error_t err;
    uint32_t bytes_read;
    uint8_t bank_offset = PLAYER_BANK_START;
    uint32_t player_size = PLAYER_QUADS * 256;
    uint32_t tilt_size = PLAYER_QUADS * 256 * 2;
    
    /* Load center/forward sprite (PLAYER.BIN) into shared buffer */
    printf("Loading center sprite from %s...\n", PLAYER_BIN);
    err = file_load_raw(PLAYER_BIN, g_sprite_load_buffer, player_size, &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Error loading center sprite: %d\n", err);
        return 0;
    }
    printf("  Loaded %lu bytes (%d quadrants)\n", bytes_read, (int)(bytes_read / 256));
    
    /* Convert center sprite to strided RAM format */
    retro_sprite_planar_to_strided(g_sprite_load_buffer, (uint8_t RETRO_FAR *)g_player_ram,
                                    (uint16_t)(PLAYER_QUADS * 256), bank_offset);
    printf("  Converted center sprite to RAM format\n");
    
    /* Load tilted sprite (PLAYERT.BIN) - 2 frames for animation */
    printf("Loading tilted sprite from %s...\n", PLAYER_TILT_BIN);
    err = file_load_raw(PLAYER_TILT_BIN, g_sprite_load_buffer, tilt_size, &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Warning: tilted sprite not found, using center for all\n");
        /* Copy center to tilt as fallback */
        _fmemcpy(g_player_ram_tilt_mid, g_player_ram, sizeof(g_player_ram_tilt_mid));
        _fmemcpy(g_player_ram_tilt_full, g_player_ram, sizeof(g_player_ram_tilt_full));
    } else {
        printf("  Loaded %lu bytes (%d quadrants)\n", bytes_read, (int)(bytes_read / 256));
        /* Convert frame 0 (intermediate tilt) */
        retro_sprite_planar_to_strided(g_sprite_load_buffer,
                                        (uint8_t RETRO_FAR *)g_player_ram_tilt_mid,
                                        (uint16_t)(PLAYER_QUADS * 256), bank_offset);
        printf("  Converted intermediate tilt sprite (frame 0) to RAM format\n");
        /* Convert frame 1 (full tilt, offset 1024 = 4 quadrants) */
        retro_sprite_planar_to_strided(g_sprite_load_buffer + 1024,
                                        (uint8_t RETRO_FAR *)g_player_ram_tilt_full,
                                        (uint16_t)(PLAYER_QUADS * 256), bank_offset);
        printf("  Converted full tilt sprite (frame 1) to RAM format\n");
    }
    
    /* Create mirrored versions of both tilt frames for left movement */
    retro_sprite_mirror_32x32((const uint8_t RETRO_FAR *)g_player_ram_tilt_mid,
                              (uint8_t RETRO_FAR *)g_player_ram_tilt_mid_mirror);
    retro_sprite_mirror_32x32((const uint8_t RETRO_FAR *)g_player_ram_tilt_full,
                              (uint8_t RETRO_FAR *)g_player_ram_tilt_full_mirror);
    printf("  Created mirrored tilt sprites for left movement\n");
    
    return 1;
}

/* Allocate VRAM scratch and sprite cache, initialize batch system.
 * No longer uses render pipeline - all sprites go through g_sprite_batch. */
static void init_sprite_scratch_and_flame(void)
{
    int i;

    /* Allocate each tileset as one rectangle. Star tiles are 32-row strips:
     * two vertical copies provide 16 one-pixel animation windows. */
    g_ground_tileset_vram = retro_vram_cache_alloc(
        &g_vram_cache, GROUND_TILE_COUNT * 4, TILE_SIZE);
    g_star_tileset_vram = retro_vram_cache_alloc(
        &g_vram_cache, STAR_TILE_COUNT * 4, TILE_SIZE * 2);
    if (g_ground_tileset_vram == VRAM_CACHE_INVALID ||
        g_star_tileset_vram == VRAM_CACHE_INVALID) {
        printf("ERROR: VRAM tilesets do not fit in cache region\n");
        exit(1);
    }

    for (i = 0; i < GROUND_TILE_COUNT; i++) {
        g_tile_cache[i] = g_ground_tileset_vram + (i * 4);
    }
    for (i = 0; i < STAR_TILE_COUNT; i++) {
        g_tile_cache[GROUND_TILE_COUNT + i] =
            g_star_tileset_vram + (i * 4);
    }

    /* RAM sprite pixels use one VRAM background slot per display page. */
    for (i = 0; i < PLAYER_QUADS; i++) {
        retro_pageflip_sprite_init_vram(&g_player_state[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }

    retro_pageflip_sprite_init_vram(&g_flame_state,
        alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    retro_pageflip_sprite_init_vram(&g_front_flame_state,
        alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    
    /* PLAYER-ONLY BRINGUP: skip bullet/enemy scratch to save cache for 220 debug tiles */
#if 0
    /* Initialize projectile pool for bullet state management */
    {
        retro_projectile_pool_config_t proj_cfg = {0};
        proj_cfg.capacity = MAX_BULLETS;
        proj_cfg.despawn_margin = 32;
        proj_cfg.screen_stride = SCREEN_STRIDE;
        retro_projectile_pool_init(&g_projectile_pool, &proj_cfg);
    }
    
    /* Allocate bullet scratch buffers for direct batch rendering.
     * Use PRECISE scratch (5 bytes/row) since bullets use x_offset. */
    for (i = 0; i < MAX_BULLETS; i++) {
        retro_pageflip_sprite_init_vram(&g_bullet_state[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }
    
    /* Initialize enemy bullet pool (separate from player bullets) */
    {
        retro_projectile_pool_config_t ecfg = {0};
        ecfg.capacity = MAX_ENEMY_BULLETS;
        ecfg.despawn_margin = 32;
        ecfg.screen_stride = SCREEN_STRIDE;
        retro_projectile_pool_init(&g_enemy_bullet_pool, &ecfg);
    }
    
    /* Allocate enemy bullet scratch buffers */
    for (i = 0; i < MAX_ENEMY_BULLETS; i++) {
        retro_pageflip_sprite_init_vram(&g_enemy_bullet_state[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }
#endif
    
    /* NOTE: Enemy scratch is allocated via alloc_enemy_composite_scratch(),
     * which sets up per-part scratch for composite actors. */
}


/* Load bullet sprite */
static int load_bullet_sprite(void)
{
    file_load_error_t err;
    uint32_t bytes_read;
    
    printf("Loading bullet sprite from %s...\n", BULLET_BIN);
    err = file_load_raw(BULLET_BIN, g_sprite_load_buffer, 256, &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Error loading bullet sprite: %d\n", err);
        return 0;
    }
    printf("  Loaded %lu bytes\n", bytes_read);
    
    /* Convert from planar to strided RAM format */
    retro_sprite_planar_to_strided(g_sprite_load_buffer, g_bullet_ram, 256, 0);
    printf("  Converted bullet to RAM format\n");
    
    return 1;
}

/* Load enemy sprite (32x32 with 2 animation frames) */
static int load_enemy_sprite(void)
{
    file_load_error_t err;
    uint32_t bytes_read;
    uint32_t enemy_size = ENEMY_QUADS * 256 * ENEMY_FRAMES;
    
    printf("Loading enemy sprite from %s...\n", ENEMY1_BIN);
    err = file_load_raw(ENEMY1_BIN, g_sprite_load_buffer, enemy_size, &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Error loading enemy sprite: %d\n", err);
        return 0;
    }
    printf("  Loaded %lu bytes (%d frames, %d quadrants each)\n", 
           bytes_read, ENEMY_FRAMES, ENEMY_QUADS);
    
    /* NOTE: Enemy palette is loaded in init_palette_system() to avoid being
     * wiped by the memset there. */
    
    /* Convert from planar to strided RAM format with palette remap.
     * Flat conversion preserves [frame][quad] disk order. */
    retro_sprite_planar_to_strided(g_sprite_load_buffer,
                                    (uint8_t RETRO_FAR *)g_enemy1_ram,
                                    (uint16_t)(ENEMY_FRAMES * ENEMY_QUADS * 256),
                                    ENEMY1_BANK_START);
    printf("  Converted %d frames to RAM format\n", ENEMY_FRAMES);
    
    return 1;
}

/* Load explosion sprite (32x32 with 8 animation frames) */
static int load_explosion_sprite(void)
{
    file_load_error_t err;
    uint32_t bytes_read;
    uint32_t explode_size = EXPLODE_QUADS * 256 * EXPLODE_FRAMES;
    
    printf("Loading explosion sprite from %s...\n", EXPLODE_BIN);
    err = file_load_raw(EXPLODE_BIN, g_sprite_load_buffer, explode_size, &bytes_read);
    if (err != FILE_LOAD_OK) {
        printf("Error loading explosion sprite: %d\n", err);
        return 0;
    }
    printf("  Loaded %lu bytes (%d frames, %d quadrants each)\n", 
           bytes_read, EXPLODE_FRAMES, EXPLODE_QUADS);
    
    /* Convert from planar to strided RAM format with palette remap.
     * Flat conversion preserves [frame][quad] disk order. */
    retro_sprite_planar_to_strided(g_sprite_load_buffer,
                                    (uint8_t RETRO_FAR *)g_explode_ram,
                                    (uint16_t)(EXPLODE_FRAMES * EXPLODE_QUADS * 256),
                                    EXPLODE_BANK_START);
    printf("  Converted %d explosion frames to RAM format\n", EXPLODE_FRAMES);
    
    return 1;
}

/*============================================================================
 * COMPOSITE ACTOR SETUP - Combines enemy/explosion into unified actors
 *============================================================================*/

/* Build combined RAM sprite array and initialize composite actors.
 * Must be called AFTER load_enemy_sprite() and load_explosion_sprite(). */
static void init_enemy_composite_actors(void)
{
    int frame, quad, e;
    
    printf("Initializing enemy composite actors...\n");
    
    /* Step 1: Combine enemy and explosion frames into single array
     * New layout: [quad][frame] so frames are contiguous per quad.
     * Frames 0-(ENEMY_FRAMES-1) = enemy animation
     * Frames ENEMY_FRAMES-(TOTAL_ENEMY_FRAMES-1) = explosion animation */
    for (quad = 0; quad < ENEMY_QUADS; quad++) {
        /* Copy enemy frames (0, 1) */
        for (frame = 0; frame < ENEMY_FRAMES; frame++) {
            _fmemcpy(g_enemy_combined_ram[quad][frame], 
                     g_enemy1_ram[frame][quad], 256);
        }
        /* Copy explosion frames (2-9) */
        for (frame = 0; frame < EXPLODE_FRAMES; frame++) {
            _fmemcpy(g_enemy_combined_ram[quad][ENEMY_FRAMES + frame],
                     g_explode_ram[frame][quad], 256);
        }
    }
    printf("  Combined %d enemy + %d explosion frames\n", 
           ENEMY_FRAMES, EXPLODE_FRAMES);
    
    /* Step 2: Initialize sprite batch for ALL sprites (player, flames, enemies, bullets).
     * VRAM entries: flames + bullets + misc
     * RAM entries: player quads + enemy composite parts
     * scratch_stride must match cache allocation (SCREEN_STRIDE for strided cache) */
    retro_sprite_batch_init(&g_sprite_batch, g_batch_entries, 
                            BATCH_VRAM_CAPACITY,
                            SCREEN_STRIDE, SCREEN_STRIDE);  /* scratch_stride = SCREEN_STRIDE for strided cache */
    retro_sprite_batch_init_ram(&g_sprite_batch, g_batch_ram_entries,
                                 BATCH_RAM_CAPACITY);
    
    /* Step 3: Initialize each composite actor (actual scratch allocation later) */
    for (e = 0; e < MAX_ENEMIES; e++) {
        retro_composite_init(&g_enemy_actors[e], &g_enemy_def, &g_enemy_anims);
        retro_composite_set_stride(&g_enemy_actors[e], SCREEN_STRIDE);
    }
    
    printf("  Initialized %d composite actors\n", MAX_ENEMIES);
}

/* Bind RAM sprite pixels to per-page VRAM background slots. */
static void alloc_enemy_composite_scratch(void)
{
    int e, q;
    
    printf("Allocating scratch for composite actors...\n");
    
    for (e = 0; e < MAX_ENEMIES; e++) {
        for (q = 0; q < ENEMY_QUADS; q++) {
            /* Set RAM sprite pointer and scratch for this part.
             * sprite_ram points to frame 0 of this quad: g_enemy_combined_ram[quad][0]
             * Composite actor will add (frame * 256) to get other frames. */
            retro_composite_set_part_ram_vram_bg(
                &g_enemy_actors[e], (uint8_t)q,
                g_enemy_combined_ram[q][0],
                alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
        }
    }
    
    printf("  Allocated scratch for %d actors × %d parts\n", MAX_ENEMIES, ENEMY_QUADS);
}

/* Restore a single enemy part's background via composite part batch helper. */
static void restore_enemy_part(uint8_t enemy_index, uint8_t part_index, uint8_t page)
{
    retro_composite_part_restore(&g_enemy_actors[enemy_index],
                                  part_index, &g_sprite_batch, page);
}

/* Update all composite actors - advances animation timers and state transitions.
 * Call once per frame after spawn_manager_update. */
static void update_composite_actors(uint8_t page, int16_t scroll_x, int16_t scroll_y)
{
    int e, p;
    
    for (e = 0; e < MAX_ENEMIES; e++) {
        retro_composite_actor_t *actor = &g_enemy_actors[e];
        const retro_anim_state_def_t *state_def;
        
        /* Only update visible/active actors */
        if (actor->state == ACTOR_HIDDEN) {
            continue;
        }
        
        /* Manual animation update - don't rely on retro_composite_update visibility checks */
        if (actor->anims && actor->anim_state < actor->anims->state_count) {
            state_def = &actor->anims->states[actor->anim_state];
            
            /* Update state timer (for EXPLODING -> DEAD transition) */
            if (actor->anim_state_timer > 0) {
                actor->anim_state_timer--;
                if (actor->anim_state_timer == 0 && state_def->next_state != actor->anim_state) {
                    retro_composite_set_state(actor, state_def->next_state);
                }
            }
            
            /* Update per-part animation timers */
            if (state_def->part_anims) {
                for (p = 0; p < actor->def->part_count; p++) {
                    const retro_part_anim_t *pa = &state_def->part_anims[p];
                    retro_part_instance_t *part = &actor->parts[p];
                    
                    /* Skip if no animation */
                    if (pa->frame_count <= 1 || pa->speed == 0) continue;
                    
                    /* Decrement timer */
                    if (part->anim_timer > 0) {
                        part->anim_timer--;
                    }
                    
                    /* Advance frame when timer expires */
                    if (part->anim_timer == 0) {
                        part->anim_timer = pa->speed;
                        
                        /* Check animation mode */
                        if (pa->flags & PART_FLAG_ANIM_LOOP) {
                            part->current_frame++;
                            if (part->current_frame >= pa->start_frame + pa->frame_count) {
                                part->current_frame = pa->start_frame;
                            }
                        } else {
                            /* Play once - advance until last frame */
                            if (part->current_frame < pa->start_frame + pa->frame_count - 1) {
                                part->current_frame++;
                            }
                        }
                    }
                }
            }
        }
    }
}

/* Forward declaration (defined later) */
static uint16_t calc_sprite_vram(int page, int16_t screen_x, int16_t screen_y, 
                                  int16_t scroll_x, int16_t scroll_y);

/*============================================================================
 * BULLET FUNCTIONS - Using engine's projectile pool
 *============================================================================*/

/* Fire a new bullet from the player position using projectile pool */
static void fire_bullet(int16_t x, int16_t y)
{
    retro_projectile_t *p;
    /* Fire upward with no horizontal velocity */
    p = retro_projectile_fire(&g_projectile_pool, x, y, 0, BULLET_SPEED, 0);
    /* NOTE: Do NOT clear g_bullet_state[].was_visible here!
     * If this slot was previously used and one page still has the old bullet
     * image, the render code needs was_visible=1 to issue the restore.
     * Clearing it causes the old image to remain stuck on the unrestored page,
     * resulting in a permanent flickering ghost bullet. */
}

/* Update all bullet positions - delegates to projectile pool.
 * Note: cam_x/cam_y are in world coords for despawn checking */
static void update_bullets(int16_t cam_x, int16_t cam_y)
{
    retro_projectile_pool_update(&g_projectile_pool, cam_x, cam_y);
}

/* Check collision between bullets and enemies.
 * When a bullet hits an enemy, despawn the bullet and trigger explosion state.
 * Uses the engine's shmup_collide module (SoA brute-force AABB). */

/* Callback: bullet hit an enemy.
 * bullet_data = retro_projectile_t*, enemy_data = retro_composite_actor_t* */
static int on_bullet_enemy_hit(uint8_t bi, uint8_t ei,
                                void *bullet_data, void *enemy_data,
                                void *user)
{
    retro_projectile_t *proj = (retro_projectile_t *)bullet_data;
    retro_composite_actor_t *actor = (retro_composite_actor_t *)enemy_data;
    (void)bi; (void)ei; (void)user;

    /* Transition composite actor to EXPLODING animation state */
    retro_composite_set_state(actor, ENEMY_STATE_EXPLODING);
    /* Despawn the bullet from the projectile pool */
    retro_projectile_despawn(&g_projectile_pool, proj);
    /* Score! */
    g_score += SCORE_PER_KILL;

    return 1;  /* Consume bullet (one enemy per bullet) */
}

/*============================================================================
 * ENEMY SPAWN AND UPDATE CALLBACKS
 *============================================================================*/

/* Initialize path for an enemy based on spawn definition */
static void init_enemy_path(uint8_t slot, const retro_spawn_def_t *def)
{
    const retro_path_keyframe_t *keyframes;
    uint8_t count;
    
    /* Select path keyframes based on path_id */
    switch (def->path_id) {
        case 0:
            keyframes = g_path0_keyframes;
            count = sizeof(g_path0_keyframes) / sizeof(g_path0_keyframes[0]);
            break;
        case 1:
            keyframes = g_path1_keyframes;
            count = sizeof(g_path1_keyframes) / sizeof(g_path1_keyframes[0]);
            break;
        case 2:
            keyframes = g_path2_keyframes;
            count = sizeof(g_path2_keyframes) / sizeof(g_path2_keyframes[0]);
            break;
        default:
            keyframes = g_path0_keyframes;
            count = sizeof(g_path0_keyframes) / sizeof(g_path0_keyframes[0]);
            break;
    }
    
    retro_path_init(&g_enemy_paths[slot], keyframes, count, RETRO_PATH_ONCE);
}

/* Spawn callback - called when an enemy should be spawned */
static int8_t on_enemy_spawn(const retro_spawn_def_t *def, int16_t scroll_y, void *user_data)
{
    int8_t slot;
    retro_enemy_slot_t *enemy;
    retro_composite_actor_t *actor;
    (void)user_data;
    (void)scroll_y;
    
    /* Find a free slot */
    slot = retro_spawn_manager_find_free_slot(&g_spawn_manager);
    if (slot < 0) {
        return -1;  /* No free slots */
    }
    if (slot >= MAX_ENEMIES) {
        return -1;  /* Demo only supports MAX_ENEMIES slots */
    }
    
    /* Activate the slot */
    retro_spawn_manager_activate_slot(&g_spawn_manager, (uint8_t)slot, def, scroll_y);
    
    /* Get the activated enemy */
    enemy = &g_spawn_manager.enemies[slot];
    
    /* Get the corresponding composite actor */
    actor = &g_enemy_actors[slot];
    
    /* Store spawn scroll_y in user_data for world coordinate calculation */
    enemy->user_data = (uint16_t)scroll_y;
    
    /* Initialize path for this enemy */
    init_enemy_path((uint8_t)slot, def);
    
    /* Save spawn base coordinates for this slot (used in on_enemy_update) */
    g_enemy_spawn_x[slot] = def->spawn_x;
    g_enemy_spawn_y[slot] = def->spawn_y;
    
    /* CRITICAL: Clear all per-page state for BOTH pages to prevent stale data.
     * When a slot is reused, the previous enemy's state might cause:
     * - bg_saved flags set → restores from OLD vram_addr position
     * - stale vram_addr → batch uses wrong VRAM position for restore
     * - stale clip values → clipped restore/draw with wrong row counts */
    {
        int pi;
        for (pi = 0; pi < ENEMY_QUADS; pi++) {
            actor->parts[pi].bg_saved[0] = 0;
            actor->parts[pi].bg_saved[1] = 0;
            actor->parts[pi].vram_addr[0] = 0;
            actor->parts[pi].vram_addr[1] = 0;
            actor->parts[pi].clip_top[0] = 0;
            actor->parts[pi].clip_top[1] = 0;
            actor->parts[pi].clip_bottom[0] = 0;
            actor->parts[pi].clip_bottom[1] = 0;
        }
    }
    
    /* Initialize enemy fire timer - stagger so enemies don't all fire at once.
     * First shot after 30-90 frames depending on slot (0.5-1.5 seconds). */
    enemy->fire_timer = 30 + (uint8_t)(slot * 8);
    
    /* Set initial world position from spawn definition + path start */
    {
        int16_t path_x, path_y;
        retro_path_get_position(&g_enemy_paths[slot], &path_x, &path_y);
        
        /* World X is just spawn_x + path offset (X is screen-relative in this game) */
        enemy->world_x = def->spawn_x + path_x;
        /* World Y = spawn_scroll_y + spawn_y + path_y */
        enemy->world_y = scroll_y + def->spawn_y + path_y;
        
        /* Initial screen coords (will be updated in on_enemy_update) */
        enemy->screen_x = enemy->world_x;
        enemy->screen_y = enemy->world_y - scroll_y;
        
        /* Initialize composite actor position and state */
        retro_composite_set_position(actor, enemy->screen_x, enemy->screen_y);
        retro_composite_set_state(actor, ENEMY_STATE_ALIVE);
        actor->state = ACTOR_VISIBLE;  /* Mark as visible */
    }
    
    return slot;
}

/* Update callback - called each frame for each active enemy */
static uint8_t on_enemy_update(retro_enemy_slot_t *enemy, int16_t scroll_y, void *user_data)
{
    uint8_t slot;
    int16_t path_x, path_y;
    retro_composite_actor_t *actor;
    (void)user_data;
    
    /* Calculate slot index from pointer */
    slot = (uint8_t)(enemy - g_spawn_manager.enemies);
    if (slot >= MAX_ENEMIES) {
        return 0;  /* Ignore slots beyond demo capacity */
    }
    
    /* Get the corresponding composite actor */
    actor = &g_enemy_actors[slot];
    
    /* Only update active enemies */
    if (enemy->state != ENEMY_STATE_ACTIVE) {
        return 1;  /* Keep in current state */
    }
    
    /* Check if composite actor is in DEAD state (explosion finished) */
    if (actor->anim_state == ENEMY_STATE_DEAD) {
        actor->state = ACTOR_HIDDEN;  /* Mark for cleanup */
        return 0;  /* Deactivate the spawn slot */
    }
    
    /* Update path (only while alive, not exploding) */
    if (actor->anim_state == ENEMY_STATE_ALIVE) {
        retro_path_update(&g_enemy_paths[slot]);
        
        /* Check if path finished */
        if (retro_path_is_finished(&g_enemy_paths[slot])) {
            actor->state = ACTOR_HIDDEN;
            return 0;  /* Deactivate - enemy exited screen */
        }
    }
    
    /* Get current path position */
    retro_path_get_position(&g_enemy_paths[slot], &path_x, &path_y);
    
    /* Use saved spawn coordinates (avoids wrong def lookup for wave enemies) */
    
    /* Store WORLD coordinates (path-relative position + scroll when spawned)
     * The world_y is computed from spawn scroll + path offset.
     * Convert to screen coords during rendering. */
    if (enemy->flags & SPAWN_FLAG_MIRROR_X) {
        enemy->world_x = SCREEN_WIDTH - (g_enemy_spawn_x[slot] + path_x) - ENEMY_WIDTH;
    } else {
        enemy->world_x = g_enemy_spawn_x[slot] + path_x;
    }
    /* World Y = spawn_scroll_y + spawn_y (offset) + path_y (movement) 
     * Since paths start at spawn_y=-32 and move down, world_y increases */
    enemy->world_y = enemy->user_data + g_enemy_spawn_y[slot] + path_y;
    
    /* Check if off-screen (use world coords vs scroll window) */
    /* Compute screen_y for off-screen check */
    enemy->screen_y = enemy->world_y - scroll_y;
    enemy->screen_x = enemy->world_x;  /* X is already screen-relative */
    
    if (enemy->screen_y > GAME_HEIGHT + 32 || enemy->screen_y < -64) {
        actor->state = ACTOR_HIDDEN;
        return 0;  /* Deactivate - off screen */
    }
    
    /* Enemy firing logic - only when alive and on-screen.
     * Uses bullet pattern system for aimed shots at the player. */
    if (actor->anim_state == ENEMY_STATE_ALIVE &&
        enemy->screen_y > 0 && enemy->screen_y < GAME_HEIGHT - 16) {
        if (enemy->fire_timer > 0) {
            enemy->fire_timer--;
        } else {
            /* Fire aimed spread at player (3-bullet fan, 20° arc) */
            retro_pattern_fire_aimed_spread(&g_enemy_bullet_pool,
                enemy->world_x + (ENEMY_WIDTH / 2),
                enemy->world_y + ENEMY_HEIGHT,
                g_player_world_x + (PLAYER_WIDTH / 2),
                g_player_world_y,
                20, 3, ENEMY_BULLET_SPEED, 0);
            enemy->fire_timer = ENEMY_FIRE_RATE;
        }
    }
    
    /* Sync composite actor position with enemy slot */
    retro_composite_set_position(actor, enemy->screen_x, enemy->screen_y);
    
    return 1;  /* Keep active */
}

/*============================================================================
 * MANUAL SPRITE RENDERING - Per-Page Save/Restore/Draw
 * 
 * Each sprite part tracks its VRAM address per page. When we come back to
 * a page after 2 frames, we restore from that page's saved address.
 *============================================================================*/

/* Calculate VRAM address for a sprite - using engine's pageflip helper */
static uint16_t calc_sprite_vram(int page, int16_t screen_x, int16_t screen_y, 
                                  int16_t scroll_x, int16_t scroll_y)
{
    return retro_pageflip_calc_sprite_vram(&g_pageflip, page, 
                                            screen_x, screen_y,
                                            scroll_x, scroll_y);
}

/* Add a full pool of bullets to the batch renderer.
 * Handles world→screen conversion, clipping, and per-page state. */
static void add_bullets_to_batch(retro_projectile_pool_t *pool,
                                  retro_pageflip_sprite_t *states,
                                  uint8_t __far *sprite_ram,
                                  uint8_t render_page,
                                  int16_t scroll_x, int16_t scroll_y)
{
    int bi;
    for (bi = 0; bi < (int)pool->capacity; bi++) {
        retro_projectile_t *proj = &pool->projectiles[bi];
        int16_t screen_x, screen_y, visible_y;
        uint16_t vram;
        uint8_t x_offset, clip_top = 0, clip_bottom = 0;

        if (!proj->active) {
            retro_pageflip_sprite_restore(&states[bi], &g_sprite_batch, render_page);
            continue;
        }

        /* World → screen */
        screen_x = proj->x - scroll_x;
        screen_y = proj->y - scroll_y;

        /* Off-screen cull */
        if (screen_x + 16 <= 0 || screen_x >= SCREEN_WIDTH ||
            screen_y + 16 <= 0 || screen_y >= GAME_HEIGHT) {
            retro_pageflip_sprite_restore(&states[bi], &g_sprite_batch, render_page);
            continue;
        }

        /* Vertical clipping */
        visible_y = screen_y;
        if (screen_y < 0) { clip_top = (uint8_t)(-screen_y); visible_y = 0; }
        if (screen_y + 16 > GAME_HEIGHT) { clip_bottom = (uint8_t)(screen_y + 16 - GAME_HEIGHT); }

        /* Calculate VRAM and add to batch */
        vram = retro_pageflip_calc_sprite_vram_ex(&g_pageflip, render_page,
                                                   screen_x, visible_y,
                                                   scroll_x, scroll_y, &x_offset);
        retro_pageflip_sprite_add(&states[bi], &g_sprite_batch, render_page,
                                   vram, sprite_ram, x_offset, clip_top, clip_bottom);
    }
}


/*============================================================================
 * INITIALIZATION - Asset Loading (runs in text mode, before graphics)
 *============================================================================*/
static int load_all_assets(void)
{
    printf("Loading player sprite...\n");
    if (!load_player_sprite()) {
        printf("Failed to load player sprite!\n");
        printf("Make sure PLAYER.BIN is in current directory.\n");
        return 0;
    }
    printf("Player sprite loaded.\n");
    
    if (!load_bullet_sprite()) {
        printf("Warning: Could not load bullet sprite\n");
    }
    if (!load_enemy_sprite()) {
        printf("Warning: Could not load enemy sprite\n");
    }
    if (!load_explosion_sprite()) {
        printf("FATAL: Could not load explosion sprite!\n");
        printf("Make sure %s exists in ASSETS directory.\n", EXPLODE_BIN);
        return 0;
    }
    return 1;
}

/*============================================================================
 * HUD RENDERING - draws to VRAM rows 0-23 (below split line = always visible)
 *============================================================================*/

/* Convert uint32_t to right-justified decimal string (max 7 digits) */
static void score_to_str(uint32_t val, char *buf, int width)
{
    int i;
    for (i = width - 1; i >= 0; i--) {
        buf[i] = '0' + (char)(val % 10);
        val /= 10;
    }
    buf[width] = '\0';
}

static void hud_fill_rect(uint16_t x, uint16_t y, uint16_t width,
                          uint16_t height, uint8_t color)
{
    static uint8_t __far *vram = (uint8_t __far *)0xA0000000L;
    uint16_t row, pixel_x, first_x, end_x;
    uint8_t plane;

    end_x = x + width;
    for (plane = 0; plane < 4; plane++) {
        first_x = x;
        while (first_x < end_x && (first_x & 3) != plane) first_x++;
        if (first_x >= end_x) continue;

        outp(0x3C4, 0x02);
        outp(0x3C5, 1 << plane);
        for (row = y; row < y + height; row++) {
            uint16_t offset = (uint16_t)row * SCREEN_STRIDE;
            for (pixel_x = first_x; pixel_x < end_x; pixel_x += 4) {
                vram[offset + (pixel_x >> 2)] = color;
            }
        }
    }
}

static void hud_fill_chamfer(uint16_t x, uint16_t y,
                             uint16_t width, uint16_t height,
                             uint8_t cut, uint8_t color)
{
    uint16_t row, inset;

    for (row = 0; row < height; row++) {
        if (row < cut) {
            inset = cut - row;
        } else if (row >= height - cut) {
            inset = row - (height - cut - 1);
        } else {
            inset = 0;
        }
        hud_fill_rect(x + inset, y + row, width - inset * 2, 1, color);
    }
}

/* Draw a compact cockpit console in the 320x32 split-screen region. */
static void draw_hud_background(void)
{
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);
    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);

    hud_fill_rect(0, 0, SCREEN_WIDTH, HUD_HEIGHT, HUD_SHELL_COLOR);
    hud_fill_rect(0, 0, SCREEN_WIDTH, 1, HUD_CYAN_LIGHT_COLOR);
    hud_fill_rect(0, 1, SCREEN_WIDTH, 1, HUD_CYAN_DARK_COLOR);
    hud_fill_rect(0, 30, SCREEN_WIDTH, 1, HUD_EDGE_DARK_COLOR);
    hud_fill_rect(0, 31, SCREEN_WIDTH, 1, HUD_BLACK_COLOR);

    /* Main data glass with clipped corners and one-pixel depth. */
    hud_fill_chamfer(2, 2, 171, 28, 3, HUD_EDGE_DARK_COLOR);
    hud_fill_chamfer(3, 3, 169, 26, 2, HUD_EDGE_COLOR);
    hud_fill_chamfer(5, 4, 165, 23, 2, HUD_BG_COLOR);
    hud_fill_rect(8, 13, 158, 1, HUD_GRID_COLOR);
    hud_fill_rect(6, 5, 1, 18, HUD_CYAN_DARK_COLOR);
    hud_fill_rect(7, 4, 46, 1, HUD_CYAN_COLOR);
    hud_fill_rect(123, 27, 42, 1, HUD_EDGE_LIGHT_COLOR);
    hud_fill_rect(165, 25, 3, 2, HUD_WARNING_COLOR);

    /* Central reactor telemetry, deliberately asymmetric. */
    hud_fill_chamfer(177, 2, 43, 28, 3, HUD_EDGE_DARK_COLOR);
    hud_fill_chamfer(179, 4, 39, 24, 2, HUD_PANEL_COLOR);
    hud_fill_rect(183, 7, 3, 16, HUD_CYAN_DARK_COLOR);
    hud_fill_rect(192, 12, 4, 11, HUD_CYAN_COLOR);
    hud_fill_rect(202, 6, 4, 17, HUD_CYAN_LIGHT_COLOR);
    hud_fill_rect(212, 15, 2, 8, HUD_MUTED_COLOR);
    hud_fill_rect(182, 24, 33, 1, HUD_EDGE_DARK_COLOR);
    hud_fill_rect(185, 25, 27, 1, HUD_EDGE_LIGHT_COLOR);
    hud_fill_rect(215, 5, 1, 5, HUD_WARNING_LIGHT);

    /* Stage capsule and paired system-status cells. */
    hud_fill_chamfer(225, 2, 93, 14, 3, HUD_EDGE_DARK_COLOR);
    hud_fill_chamfer(227, 3, 89, 12, 2, HUD_EDGE_COLOR);
    hud_fill_chamfer(231, 4, 83, 9, 1, HUD_BG_COLOR);
    hud_fill_rect(232, 4, 18, 1, HUD_CYAN_DARK_COLOR);

    hud_fill_chamfer(225, 17, 93, 13, 3, HUD_EDGE_DARK_COLOR);
    hud_fill_chamfer(227, 18, 89, 11, 2, HUD_PANEL_COLOR);
    hud_fill_chamfer(231, 20, 37, 6, 1, HUD_CYAN_DARK_COLOR);
    hud_fill_rect(233, 21, 31, 1, HUD_CYAN_COLOR);
    hud_fill_rect(233, 24, 23, 1, HUD_CYAN_COLOR);
    hud_fill_chamfer(273, 20, 39, 6, 1, HUD_WARNING_DARK);
    hud_fill_rect(276, 21, 31, 1, HUD_WARNING_COLOR);
    hud_fill_rect(284, 24, 23, 1, HUD_WARNING_LIGHT);

    /* Restore the normal all-plane mask for the text renderer. */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
}

/*
 * Draw the full HUD (score label + score value).
 * Called once at init and whenever score changes.
 */
static void draw_hud(void)
{
    char score_buf[8];
    uint16_t row0_offset, row1_offset;

    /* HUD text positions:
     * Row 0 (y=4):  "SCORE" + score digits
     * Row 1 (y=14): "STAGE 1"
     * 
     * With stride 256, y=N maps to VRAM offset N*256.
     * x=N maps to byte N/4 (Mode X: 4 pixels per byte).
     * For text at x=8: byte = 8/4 = 2.
     */
    row0_offset = 4 * SCREEN_STRIDE + 2;    /* y=4, x=8 */
    row1_offset = 15 * SCREEN_STRIDE + 2;   /* y=15, x=8 */

    /* Draw static labels (opaque to fill background) */
    retro_text_draw_string_modex_opaque(&g_hud_text, row0_offset, "SCORE ");

    /* Draw score value */
    score_to_str(g_score, score_buf, 7);
    retro_text_draw_string_modex_opaque(&g_hud_text, row0_offset + 6 * 2, score_buf);

    /* Stage label on right side: x=240 -> byte=60 */
    retro_text_draw_string_modex_opaque(&g_hud_text, 4 * SCREEN_STRIDE + 60, "STAGE 1");

    /* Second row */
    retro_text_draw_string_modex_opaque(&g_hud_text, row1_offset, "SHMUP DEMO");

    g_hud_score = g_score;
}

/*
 * Update HUD if score changed (call every frame, only redraws when needed).
 */
static void update_hud(void)
{
    if (g_score != g_hud_score) {
        char score_buf[8];
        uint16_t offset = 4 * SCREEN_STRIDE + 2 + 6 * 2;  /* After "SCORE " */
        score_to_str(g_score, score_buf, 7);
        retro_text_draw_string_modex_opaque(&g_hud_text, offset, score_buf);
        g_hud_score = g_score;
    }
}

/*============================================================================
 * INITIALIZATION - Engine Systems (runs in text mode, before graphics)
 *============================================================================*/
static void init_game_systems(void)
{
    /* PLAYER-ONLY BRINGUP:
     * keep enemy/spawn/collision systems disabled while validating
     * player VRAM save/restore addressing in isolation. */
    
    /* Initialize sprite batch (needed even in player-only mode) */
    retro_sprite_batch_init(&g_sprite_batch, g_batch_entries, 
                            BATCH_VRAM_CAPACITY,
                            SCREEN_STRIDE, SCREEN_STRIDE);
    retro_sprite_batch_init_ram(&g_sprite_batch, g_batch_ram_entries,
                                 BATCH_RAM_CAPACITY);
    
    /* One allocator owns the full cache sideband. Explicit row bounds reserve
     * the split-screen HUD without requiring address offsets at call sites. */
    retro_vram_cache_init_region(&g_vram_cache, SCREEN_STRIDE,
                                 CACHE_START_COL, CACHE_END_COL,
                                 HUD_HEIGHT, BUFFER_ROWS);
    
    /* Page-flip system - pages at columns 80+ to avoid HUD overlap at 64KB wrap.
     * Scroll buffer starts at row HUD_HEIGHT to keep rows 0-31 for HUD. */
    retro_pageflip_init_custom(&g_pageflip, PAGE_A_COL, PAGE_B_COL, PAGE_WIDTH,
                               SCREEN_STRIDE, BUFFER_ROWS);
    g_pageflip.vram_row_offset = 0;
    
    /* Scratch and sprite cache allocation */
    init_sprite_scratch_and_flame();
}

/*============================================================================
 * INITIALIZATION - Graphics Mode, Tilemap, Camera (enters Mode X!)
 *============================================================================*/
static void init_graphics_and_level(void)
{
    int i, f;
    
    /* Enter Mode X */
    retro_keyboard_init();
    retro_modex_init_ex(SCREEN_HEIGHT, SCREEN_STRIDE, NULL);
    init_palette_system();

#if DEBUG_FILL_VRAM
    /* DIAGNOSTIC (SWAPPED): localize where the display actually reads.
     *   - Page columns (bytes 80-255, where tiles ARE copied): MAGENTA (255)
     *   - Cache/HUD columns (bytes 0-79): GREEN (253)
     * If the game area's undrawn stripes are MAGENTA -> undrawn page buffer
     * (real coverage bug). If they are GREEN -> the display is reading the
     * cache/HUD columns (addressing bug). Previous (non-swapped) run showed
     * NO page-color stripes, implying the display reads cols 0-79; this swap
     * confirms it. */
    {
        uint16_t row, off;
        outp(0x3C4, 0x02); outp(0x3C5, 0x0F);       /* Map Mask: all 4 planes */
        _fmemset(g_vram, 253, 0xFFFF);              /* everything GREEN first */
        for (row = 0; row < 256; row++) {
            uint16_t base = row * 256;
            for (off = 80; off < 256; off++) {
                g_vram[base + off] = 255;           /* page columns = MAGENTA */
            }
        }
        /* DAC 253 = bright green, 255 = bright magenta */
        outp(0x3C8, 253); outp(0x3C9, 0);  outp(0x3C9, 63); outp(0x3C9, 0);
        outp(0x3C8, 255); outp(0x3C9, 63); outp(0x3C9, 0);  outp(0x3C9, 63);
    }
#endif

    /* Enable split screen: game area is top 168 lines, HUD is bottom 32 */
#if !DISABLE_SPLITSCREEN
    retro_splitscreen_set(GAME_HEIGHT, 1);
#endif

    /* Initialize HUD font and text state (must be after Mode X init) */
    {
        const retro_font_t *font8 = retro_font_get_bios_8x8();
        retro_text_init(&g_hud_text, font8, SCREEN_STRIDE);
        retro_text_set_color(&g_hud_text, HUD_FG_COLOR, HUD_BG_COLOR);
    }
    
    /* Player tilt animation */
    retro_actor_tilt_init(&g_player_tilt, TILT_STEP_DELAY);
    
    /* Load production tiles and generate level content. */
    if (!load_tile_assets()) {
        return;
    }
    generate_map();
    build_flame_sprite();
    build_front_flame_sprite();
    
    /* Flames are RAM-only (no VRAM cache upload needed) */
    
    /* Initialize tilemap */
    {
        retro_modex_tilemap_config_t tilemap_config;
        memset(&tilemap_config, 0, sizeof(tilemap_config));
        tilemap_config.map_width = MAP_WIDTH;
        tilemap_config.map_height = MAP_HEIGHT;
        tilemap_config.tile_size = TILE_SIZE;
        tilemap_config.screen_width = SCREEN_WIDTH;
        tilemap_config.screen_height = GAME_HEIGHT;
        tilemap_config.screen_stride = SCREEN_STRIDE;
        tilemap_config.tile_cache_addr = g_tile_cache[0];
        tilemap_config.tile_stride = 64;
        tilemap_config.tile_offsets = g_tile_cache;
        tilemap_config.buffer_tiles_x = TILES_X;
        tilemap_config.primary_bytes = SCREEN_STRIDE;  /* Disable mirroring */
        tilemap_config.buffer_pixel_rows = BUFFER_ROWS;
        tilemap_config.vram_row_offset = 0;
        tilemap_config.map_data = g_map;
        retro_modex_tilemap_init(&g_tilemap, &tilemap_config);
    }
    
    /* Upload each tileset using allocator-returned offsets and palette banks. */
    for (i = 0; i < GROUND_TILE_COUNT; i++) {
        retro_modex_tilemap_upload_tile(&g_tilemap, (uint8_t)i, g_tile_data[i]);
    }
    for (i = 0; i < STAR_TILE_COUNT; i++) {
        uint8_t tile_index = (uint8_t)(GROUND_TILE_COUNT + i);
        uint16_t strip_base = g_tile_cache[tile_index];

        retro_modex_tilemap_upload_tile_vram_palette(
            &g_tilemap, strip_base, g_tile_data[tile_index],
            g_star_palette_bank.start_index);
        retro_modex_tilemap_upload_tile_vram_palette(
            &g_tilemap, strip_base + TILE_SIZE * SCREEN_STRIDE,
            g_tile_data[tile_index], g_star_palette_bank.start_index);

        if (g_star_animation_ticks[i] != 0) {
            if (retro_modex_tilemap_add_tile_animation(
                    &g_tilemap, tile_index, strip_base, TILE_SIZE,
                    g_star_animation_ticks[i],
                    g_star_animation_phase[i], -1) < 0) {
                printf("ERROR: Cannot register star tile animation %d\n", i);
                exit(1);
            }
        }
    }

#if VERIFY_TILE_VRAM
    verify_tile_cache(&g_verify_cache);
#endif

    /* Camera setup - shmup mode (auto-scroll Y, follow X) */
    {
        int16_t world_w = (MAP_WIDTH * TILE_SIZE);
        int16_t world_h = (MAP_HEIGHT * TILE_SIZE);
        int16_t max_scroll_x = world_w - SCREEN_WIDTH;
        int16_t max_scroll_y = world_h - GAME_HEIGHT;
        int16_t cam_start_x, cam_start_y;
        int16_t player_start_x, player_start_y;
        
        retro_camera_init(&g_camera, SCREEN_WIDTH, GAME_HEIGHT);
        retro_camera_set_bounds(&g_camera, 0, 0, world_w, world_h);
        retro_camera_set_mode(&g_camera, CAMERA_MODE_SHMUP);
        retro_camera_set_shmup(&g_camera,
                               -SCROLL_SPEED_FP,  /* Upward auto-scroll (8.8 fixed) */
                               16, 0, 16, 1);     /* slack, v_slack, speed, vertical */
        
        retro_viewport_init(&g_viewport, 0, 0, SCREEN_WIDTH, GAME_HEIGHT);
        
        retro_camera_calc_shmup_start(&g_camera,
                                      max_scroll_x, max_scroll_y,
                                      PLAYER_WIDTH, PLAYER_HEIGHT,
                                      &cam_start_x, &cam_start_y,
                                      &player_start_x, &player_start_y);
        
        retro_camera_set_position(&g_camera, cam_start_x, cam_start_y);
        g_player_screen_x = player_start_x;
        g_player_screen_y = player_start_y;
        g_player_world_x = cam_start_x + player_start_x;
        
        retro_camera_set_target(&g_camera, &g_player_world_x, NULL);
        retro_camera_set_offset(&g_camera, PLAYER_WIDTH / 2, 0);
        
        retro_camera_get_shmup_scroll_fixed(&g_camera, &g_scroll_x_fp, &g_scroll_y_fp);
        g_scroll_x = (int16_t)(g_scroll_x_fp >> 8);
        g_scroll_y = (int16_t)(g_scroll_y_fp >> 8);
        
        retro_modex_tilemap_set_scroll_fixed(&g_tilemap, g_scroll_x_fp, g_scroll_y_fp);
    }
    
    /* Draw initial tiles without painting live scanout:
     * 1) Draw to hidden page first
     * 2) Flip during vsync
     * 3) Draw to the now-hidden page */
    {
        int first_draw_page = retro_pageflip_get_draw_page(&g_pageflip);
        int second_draw_page;

        retro_modex_tilemap_draw_initial_page(&g_tilemap, first_draw_page, &g_pageflip);

        retro_vga_wait_vsync();
        retro_pageflip_flip(&g_pageflip, g_scroll_x, g_scroll_y);

        second_draw_page = retro_pageflip_get_draw_page(&g_pageflip);
        retro_modex_tilemap_draw_initial_page(&g_tilemap, second_draw_page, &g_pageflip);
    }

#if VERIFY_TILE_VRAM
    verify_tile_page(0, &g_verify_page_before_hud[0]);
    verify_tile_page(1, &g_verify_page_before_hud[1]);
#endif

    /* Draw HUD background before opaque labels. */
    draw_hud_background();
    draw_hud();

#if VERIFY_TILE_VRAM
    verify_tile_page(0, &g_verify_page_after_hud[0]);
    verify_tile_page(1, &g_verify_page_after_hud[1]);
#endif
}

/*============================================================================
 * MAIN
 *============================================================================*/
int main(void)
{
    int running = 1;
    uint8_t rad_ready = 0;
    
    if (!retro_require_386()) return 1;

    printf("Shmup Template - Page Flip + Scroll\n");
    printf("====================================\n");

    /* Phase 0: Allocate far map buffer */
    g_map = (uint8_t *)malloc((uint32_t)MAP_WIDTH * MAP_HEIGHT);
    g_base_palette = (uint8_t *)malloc(768);
    g_flame_sprite = (void *)malloc((uint32_t)FLAME_FRAMES * 16 * 16);
    g_front_flame_sprite = (void *)malloc((uint32_t)FLAME_FRAMES * 16 * 16);
    g_batch_entries = (void *)malloc((uint32_t)BATCH_VRAM_CAPACITY * sizeof(retro_sprite_batch_entry_t));
    g_batch_ram_entries = (void *)malloc((uint32_t)BATCH_RAM_CAPACITY * sizeof(retro_sprite_batch_entry_ram_t));
    g_enemy_actors = (void *)malloc((uint32_t)MAX_ENEMIES * sizeof(retro_composite_actor_t));
    if (!g_map || !g_base_palette || !g_flame_sprite || !g_front_flame_sprite
        || !g_batch_entries || !g_batch_ram_entries || !g_enemy_actors
        ) {
        printf("ERROR: Out of memory\n");
        return 1;
    }

    /* Phase 0b: Initialize RAD music (text mode, before assets) */
    {
        int rad_err;

        /* RAD player: OPL2/OPL3 FM music */
        printf("Detecting OPL... ");
        rad_err = retro_rad_init(0x388);
        if (rad_err == RAD_OK) {
            printf("OK (%s)\n", retro_rad_get_opl_type() == 2 ? "OPL3" : "OPL2");
            printf("Loading RAD music... ");
            rad_err = retro_rad_load("ASSETS\\Burnzone.rad");
            if (rad_err == RAD_OK) {
                printf("OK\n");
                retro_rad_set_looping(1);
                retro_rad_set_volume(48);
                rad_ready = 1;
            } else {
                printf("FAILED (err %d) - continuing without music\n", rad_err);
            }
        } else {
            printf("FAILED (err %d) - continuing without music\n", rad_err);
        }
    }

    /* Phase 1: Load assets (text mode) */
    if (!load_all_assets()) return 1;
    
    /* Phase 2: Initialize engine systems (text mode) */
    init_game_systems();
    
    printf("\nPress any key to start...\n");
    getch();
    
    /* Phase 3: Enter graphics mode and set up level */
    init_graphics_and_level();

    /* Start music only after all blocking setup has completed. */
    if (rad_ready) retro_rad_play();

#if VERIFY_TILE_VRAM
    {
        union REGS regs;
        FILE *verify_log;

        retro_keyboard_shutdown();
        regs.h.ah = 0x00;
        regs.h.al = 0x03;
        int86(0x10, &regs, &regs);

        printf("\nVRAM tile verification\n");
        printf("======================\n");
        print_vram_verify(stdout, "cache upload", &g_verify_cache);
        print_vram_verify(stdout, "page A before HUD", &g_verify_page_before_hud[0]);
        print_vram_verify(stdout, "page B before HUD", &g_verify_page_before_hud[1]);
        print_vram_verify(stdout, "page A after HUD", &g_verify_page_after_hud[0]);
        print_vram_verify(stdout, "page B after HUD", &g_verify_page_after_hud[1]);

        verify_log = fopen("VRAM.LOG", "wt");
        if (verify_log) {
            print_vram_verify(verify_log, "cache upload", &g_verify_cache);
            print_vram_verify(verify_log, "page A before HUD", &g_verify_page_before_hud[0]);
            print_vram_verify(verify_log, "page B before HUD", &g_verify_page_before_hud[1]);
            print_vram_verify(verify_log, "page A after HUD", &g_verify_page_after_hud[0]);
            print_vram_verify(verify_log, "page B after HUD", &g_verify_page_after_hud[1]);
            fclose(verify_log);
            printf("\nSaved to VRAM.LOG\n");
        }

        printf("Press any key to exit...\n");
        while (kbhit()) getch();
        getch();
        running = 0;
    }
#endif

    /*========================================================================
     * MAIN LOOP - Correct page flip timing:
     * 
     * The VGA latches start address at the BEGINNING of vsync/frame.
     * We must RENDER FIRST (to hidden page), THEN wait for vsync and flip.
     * 
     * Order:
     * 1. Render all content to hidden page (render_page)
     * 2. Wait for vsync
     * 3. Flip: set start address to show what we just rendered
     * 4. Swap render_page for next iteration
     *========================================================================*/
    
    /* Main loop uses render pipeline for draw/flip */
    while (running) {
        int render_page = retro_pageflip_get_draw_page(&g_pageflip);
        int16_t page_scroll_y;
        int q, i;
        int16_t flame_screen_x, flame_screen_y;

        /*--------------------------------------------------------------------
         * STEP 1: RENDER to hidden page (render_page)
         * This happens BEFORE vsync, while the other page is being displayed
         *--------------------------------------------------------------------*/
        
        /* Input first so movements are reflected in this frame's render */
        retro_keyboard_update();

        if (retro_key_down(KEY_ESC)) {
            running = 0;
            break;
        }

        /* Player movement in WORLD coordinates (X), SCREEN coordinates (Y) */
        /* X: move in world space, camera follows, derive screen_x from world_x - camera.x */
        /* Y: move directly in screen space (classic shmup style) */
        /* 
         * For horizontal bounds: player stays within VISIBLE screen area.
         * The visible area is [scroll_x, scroll_x + SCREEN_WIDTH].
         * Player world_x must be in [scroll_x + margin, scroll_x + SCREEN_WIDTH - PLAYER_WIDTH - margin].
         */
        {
            int8_t moved_h = 0;  /* Track horizontal movement this frame */
            int8_t moved_v = 0;  /* Track vertical movement for exhaust switching */
            
            if (retro_key_down(KEY_LEFT) && g_player_world_x > g_scroll_x + 4) {
                g_player_world_x -= 4;
                moved_h = -1;  /* Moving left */
            }
            if (retro_key_down(KEY_RIGHT) && g_player_world_x < g_scroll_x + SCREEN_WIDTH - PLAYER_WIDTH - 4) {
                g_player_world_x += 4;
                moved_h = 1;   /* Moving right (overrides left if both pressed) */
            }
            if (retro_key_down(KEY_UP) && g_player_screen_y > 4) {
                g_player_screen_y -= 2;
                moved_v = -1;  /* Moving up (forward in shmup) */
            }
            if (retro_key_down(KEY_DOWN) && g_player_screen_y < GAME_HEIGHT - PLAYER_HEIGHT - 4) {
                g_player_screen_y += 2;
                moved_v = 1;   /* Moving down (backward in shmup) */
            }
            
            /* Update vertical movement state for exhaust flames */
            g_vertical_move = moved_v;
            
            /* Update tilt animation using engine's actor tilt system.
             * Set target: -2 for full left, 0 for center, +2 for full right */
            retro_actor_tilt_set_target(&g_player_tilt, moved_h, 2);
            retro_actor_tilt_update(&g_player_tilt);
        }
        
        /* Update camera (auto-scroll Y + follow X) */
        retro_camera_update(&g_camera);
        retro_camera_get_shmup_scroll_fixed(&g_camera, &g_scroll_x_fp, &g_scroll_y_fp);
        g_scroll_x = (int16_t)(g_scroll_x_fp >> 8);
        g_scroll_y = (int16_t)(g_scroll_y_fp >> 8);
        
        /* Derive player screen X from world X minus scroll X */
        g_player_screen_x = g_player_world_x - g_scroll_x;
        
        /* Update tilemap scroll state (used by engine's page-aware streaming) */
        retro_modex_tilemap_set_scroll_fixed(&g_tilemap, g_scroll_x_fp, g_scroll_y_fp);
        retro_modex_tilemap_update_animations(&g_tilemap);

        /* Get clamped scroll Y from tilemap (set_scroll_fixed already clamps) */
        {
            int16_t dummy_sx;
            retro_modex_tilemap_get_scroll(&g_tilemap, &dummy_sx, &page_scroll_y);
        }
        
        /* Calculate player world Y using CLAMPED scroll - critical for projectile spawning!
         * Using unclamped g_scroll_y would cause bullets to drift when scroll hits max. */
        g_player_world_y = g_player_screen_y + page_scroll_y;
        
        /* Update exhaust flame animation (3 frames at FLAME_ANIM_SPEED) */
        g_flame_anim_timer++;
        if (g_flame_anim_timer >= FLAME_ANIM_SPEED) {
            g_flame_anim_timer = 0;
            g_flame_anim_frame++;
            if (g_flame_anim_frame >= FLAME_FRAMES) {
                g_flame_anim_frame = 0;
            }
        }

        /*====================================================================
         * SPRITE BATCH SETUP
         * 
         * Add all sprites to the batch BEFORE any execution.
         * The batch will be executed in split phases around tile streaming:
         *   Phase 1: Restore old backgrounds
         *   Phase 2: Stream tiles (fixes stale data at buffer wrap points)
         *   Phase 3: Save new backgrounds + Draw sprites
         *====================================================================*/
        retro_sprite_batch_clear(&g_sprite_batch);

#if !DISABLE_SPRITES
        /*--------------------------------------------------------------------
         * Add EXHAUST FLAME to batch (layer 0 - behind player)
         *--------------------------------------------------------------------*/
        {
            retro_pageflip_sprite_t *active_flame;
            retro_pageflip_sprite_t *inactive_flame;
            uint16_t flame_vram;
            uint8_t flame_x_offset;
            uint8_t __far *flame_sprite;
            
            if (g_vertical_move > 0) {
                /* Moving backward: front blue exhaust active, rear orange inactive */
                flame_screen_x = g_player_screen_x + FRONT_FLAME_OFFSET_X;
                flame_screen_y = g_player_screen_y + FRONT_FLAME_OFFSET_Y;
                active_flame = &g_front_flame_state;
                inactive_flame = &g_flame_state;
                flame_sprite = g_front_flame_ram[g_flame_anim_frame];
            } else {
                /* Moving forward: rear orange exhaust active, front blue inactive */
                flame_screen_x = g_player_screen_x + FLAME_OFFSET_X;
                flame_screen_y = g_player_screen_y + FLAME_OFFSET_Y;
                active_flame = &g_flame_state;
                inactive_flame = &g_front_flame_state;
                flame_sprite = g_flame_ram[g_flame_anim_frame];
            }
            
            /* Restore inactive flame's background */
            retro_pageflip_sprite_restore(inactive_flame, &g_sprite_batch, render_page);
            
            /* Calculate active flame VRAM and add to batch */
            flame_vram = retro_pageflip_calc_sprite_vram_ex(&g_pageflip, render_page,
                                                            flame_screen_x, flame_screen_y,
                                                            g_scroll_x, page_scroll_y,
                                                            &flame_x_offset);
            retro_pageflip_sprite_add(active_flame, &g_sprite_batch, render_page,
                                       flame_vram, flame_sprite, flame_x_offset, 0, 0);
        }
        
        /*--------------------------------------------------------------------
         * Add PLAYER QUADRANTS to batch (layer 1)
         *--------------------------------------------------------------------*/
        for (q = 0; q < PLAYER_QUADS; q++) {
            int16_t qx = g_player_screen_x + ((q & 1) ? 16 : 0);
            int16_t qy = g_player_screen_y + ((q >> 1) ? 16 : 0);
            uint16_t player_vram;
            uint8_t player_x_offset;
            
            player_vram = retro_pageflip_calc_sprite_vram_ex(&g_pageflip, render_page,
                                                             qx, qy,
                                                             g_scroll_x, page_scroll_y,
                                                             &player_x_offset);
            retro_pageflip_sprite_add(&g_player_state[q], &g_sprite_batch, render_page,
                                       player_vram, get_current_player_sprite(q),
                                       player_x_offset, 0, 0);
        }
        
        /* PLAYER-ONLY BRINGUP: enemies and bullets not rendered */
#endif /* !DISABLE_SPRITES */
        
        /*====================================================================
         * SPLIT-PHASE EXECUTION
         * 
         * Critical ordering to prevent circular buffer corruption:
         * 1. Enter Write Mode 1 once for VRAM background and tile copies
         * 2. RESTORE: VRAM backgrounds -> old sprite positions
         * 3. STREAM: Tile streaming overwrites any stale restored pixels
         * 4. SAVE: New sprite backgrounds into VRAM scratch
         * 5. Return to Write Mode 0 once
         * 6. DRAW: Sprite pixels RAM -> VRAM
         * 
         * Without this split, the restore can overwrite freshly-streamed
         * tiles when sprite rows cross the 64KB VRAM wrap boundary,
         * causing accumulating black lines.
         *
         * When DISABLE_SPRITES is set, the batch is empty so restore/save/draw
         * are no-ops — only the tile streaming runs (bare scrolling test).
         *====================================================================*/
        retro_sprite_batch_execute_restore_ram(&g_sprite_batch);

        modex_set_write_mode_1();
        retro_sprite_batch_execute_restore_no_mode(&g_sprite_batch);
        retro_modex_tilemap_stream_tiles_page_no_mode(&g_tilemap, render_page,
                                   &g_pageflip);
        retro_modex_tilemap_redraw_animated_page_no_mode(
            &g_tilemap, render_page, &g_pageflip);
        retro_sprite_batch_execute_save_no_mode(&g_sprite_batch);
        modex_restore_write_mode_0();

        retro_sprite_batch_execute_save_ram(&g_sprite_batch);
        retro_sprite_batch_execute_draw(&g_sprite_batch);
        
        /*--------------------------------------------------------------------
         * UPDATE HUD - only redraws if score changed (shared between pages)
         *--------------------------------------------------------------------*/
        update_hud();
        
        /*--------------------------------------------------------------------
         * PAGE FLIP - Show the completed frame
         * retro_pageflip_flip includes vsync wait and CRTC latch timing
         *--------------------------------------------------------------------*/
        retro_pageflip_flip(&g_pageflip, g_scroll_x, page_scroll_y);
        
        /*--------------------------------------------------------------------
         * COMMIT FRAME STATE
         *--------------------------------------------------------------------*/
        /* PLAYER-ONLY BRINGUP: no enemy/bullet commit needed */
        retro_modex_tilemap_commit_frame_page(&g_tilemap, render_page);
    }
    
    /* Cleanup */
    retro_rad_stop();
    retro_rad_unload();
    retro_rad_shutdown();
    retro_keyboard_shutdown();
    if (g_map) { free(g_map); g_map = NULL; }
    if (g_base_palette) { free(g_base_palette); g_base_palette = NULL; }
    if (g_flame_sprite) { free(g_flame_sprite); g_flame_sprite = NULL; }
    if (g_front_flame_sprite) { free(g_front_flame_sprite); g_front_flame_sprite = NULL; }
    if (g_batch_entries) { free(g_batch_entries); g_batch_entries = NULL; }
    if (g_batch_ram_entries) { free(g_batch_ram_entries); g_batch_ram_entries = NULL; }
    if (g_enemy_actors) { free(g_enemy_actors); g_enemy_actors = NULL; }
    if (g_tile_data) { _ffree(g_tile_data); g_tile_data = NULL; }
    
    /* Return to text mode */
    {
        union REGS regs;
        regs.h.ah = 0x00;
        regs.h.al = 0x03;
        int86(0x10, &regs, &regs);
    }
    
    printf("Done.\n");
    
    return 0;
}
