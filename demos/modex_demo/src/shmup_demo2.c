/*
 * shmup_demo2.c - Vertical Shoot 'em Up Demo using Engine Systems
 * 
 * Demonstrates proper use of engine subsystems:
 * - Tilemap for scrolling space background
 * - Camera with SHMUP mode for auto-scroll
 * - Viewport for coordinate conversion
 * - Actor for sprite save/restore with flip_h for runtime mirroring
 * - Projectile pool for bullet management
 * - Keyboard for input
 * 
 * Controls:
 *   Arrow keys / WASD - Move ship
 *   Space / Z         - Fire dual plasma bolts
 *   ESC               - Exit
 * 
 * NO page flipping, NO pixel-by-pixel drawing.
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
#include "retro/viewport.h"
#include "retro/camera.h"
#include "retro/actor.h"
#include "retro/projectile.h"
#include "retro/bullet_pattern.h"
#include "retro/vram_assets.h"
#include "retro/composite_actor.h"
#include "retro/path.h"
#include "retro/spawn.h"
#include "retro/sprite_batch.h"
#include "retro/collision.h"

/* ASM blitter for direct testing */
#pragma aux modex_blit_tile parm caller [] modify [ax bx cx dx si di es ds]
extern void modex_blit_tile(uint16_t dest, uint16_t src, uint16_t stride);

/* VGA constants are in retro/vga.h */

/*============================================================================
 * SCREEN CONSTANTS - VERTICAL SCROLLER MODE (Wide Stride Architecture)
 * 
 * Key insight: Make stride so wide that rows × stride = 64KB exactly!
 * Then VGA's natural 64KB address wrap gives seamless vertical scrolling.
 * 
 * Constraint: CRTC Offset register is 8 bits, max stride = 510 bytes.
 * We use stride 256 (CRTC value 128):
 *   - 262,144 bytes ÷ 256 = 1024 pixel rows = 64 tile rows
 *   - Visible: 384 pixels = 96 bytes
 *   - Cache per row: 256 - 96 = 160 bytes
 *   - Total cache: 160 × 1024 = 163,840 bytes!
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    256     /* 1024 pixels wide / 4 planes */
#define VISIBLE_BYTES    96      /* 384 pixels / 4 planes (320 + 64 slack) */
#define TILE_SIZE        16
#define TILES_X          24      /* 384 pixels / 16 = 24 tile columns */
#define H_SLACK_PIXELS   32      /* ±32 pixels horizontal scroll */

/*============================================================================
 * MAP DIMENSIONS - Unlimited vertical scroller with 64KB wrap
 * 
 * The VGA naturally wraps at 64KB. With stride 256:
 *   1024 rows × 256 bytes = 262,144 = 64KB exactly
 *   = 64 tile rows in circular buffer
 * 
 * Map can be any height - tiles stream as player scrolls.
 *============================================================================*/
#define MAP_WIDTH        22      /* 352 pixels wide (fits in 384 visible area) */
#define MAP_HEIGHT       100     /* 1600 pixels tall - UNLIMITED via streaming! */
#define BUFFER_PIXEL_ROWS 256    /* 16 tile rows × 16 = 256 pixels */
#define BUFFER_TILE_ROWS  16     /* 256 × 256 = 64KB = VGA wrap boundary */

/*============================================================================
 * VRAM LAYOUT - VERTICAL SCROLL MODE (wide stride, interleaved cache)
 * 
 * Each scanline: [96 bytes visible/slack] [160 bytes cache]
 * Total buffer: 1024 scanlines × 256 bytes = 64KB (wraps perfectly)
 * 
 * Tile cache starts at byte 96 of each row (after visible area).
 * With 160 bytes per row × 1024 rows = 163,840 bytes cache total!
 * 
 * CACHE REGION LAYOUT managed by vram_assets:
 *   - Tile region:   96-143  (48 columns for tiles)
 *   - Sprite region: 144-231 (88 columns for sprites)
 *   - Scratch:       232-255 (24 columns for bg saves)
 * 
 * The vram_assets module handles:
 *   - Correct size calculations (tiles=256B, sprites=288B, mirrored=320B)
 *   - Automatic spacing for strided storage mode
 *   - Scratch slot allocation
 *============================================================================*/
#define TILE_CACHE_COL   96      /* Byte offset where cache starts per row */
#define TILE_CACHE       0x0060  /* Row 0, column 96 = tile cache start */
#define TILE_STRIDE_B    64      /* 16x16 tile = 64 bytes total (4 bytes/row × 16 rows) */

/* VRAM cache region bounds for vram_assets
 * Tilemap uses columns 96-135 for 10 tiles (4 columns each = 40 columns)
 * vram_assets starts AFTER tilemap's tile cache at column 136
 */
#define CACHE_START_COL  136     /* First usable column (after tilemap tiles) */
#define CACHE_END_COL    256     /* Last + 1 (end of row) */

/* Region configuration 
 * Available: 256 - 136 = 120 columns
 * 
 * Sprite space is now CALCULATED from sheet definitions (see g_sprite_sheets array).
 * This prevents the manual calculation errors that caused crashes.
 * 
 * Scratch: Use manual allocation in tile cache rows 16+ (tiles only use rows 0-15)
 * This gives us nearly unlimited scratch space without using sprite columns.
 */
#define TILE_COLS        0       /* Not using vram_assets for tiles */
#define SCRATCH_COLS     0       /* Using manual scratch in tile cache rows 16+ */
/* SPRITE_COLS is calculated from g_sprite_sheets at runtime - see main() */

/* Manual scratch allocation in unused cache rows (row 16+)
 * Tiles use rows 0-15 of tile cache (cols 96-135).
 * Sprites use rows 0-15 of sprite region (cols 136+).
 * Rows 16-255 of tile cache area are completely free for scratch!
 * Each scratch slot: 4 bytes wide × 16 rows at stride spacing
 */
#define SCRATCH_BASE     (TILE_CACHE + 16 * SCREEN_STRIDE)  /* Row 16 of tile cache */
#define SCRATCH_SPACING  4       /* 4 bytes per scratch slot */
#define MAX_SCRATCH_SLOTS 11     /* player(1) + rear_exhaust(1) + front_exhaust(1) + bullets(8) */

/*============================================================================
 * SPRITE INDICES
 *============================================================================*/
#define SPR_PLAYER       0
#define SPR_EXHAUST1     1       /* Rear exhaust (main thrust) */
#define SPR_EXHAUST2     2       /* Rear exhaust frame 2 (unused, palette cycling) */
#define SPR_FRONT_EXHAUST 3     /* Front exhaust (reverse thrust) */

/* Exhaust animation timing */

/* Thrust direction: -1 = reverse (down), 0 = idle, +1 = forward (up) */
static int8_t g_thrust_dir = 0;
#define EXHAUST_ANIM_RATE 4  /* Frames between exhaust animation changes */

/*============================================================================
 * TILE INDICES - Space Environment
 *============================================================================*/
#define T_SPACE_DARK     0       /* Deep space - very dark with faint stars */
#define T_SPACE_STARS1   1       /* Star field variant 1 */
#define T_SPACE_STARS2   2       /* Star field variant 2 */
#define T_SPACE_STARS3   3       /* Star field variant 3 - dense */
#define T_NEBULA_BLUE1   4       /* Blue nebula - light wisps */
#define T_NEBULA_BLUE2   5       /* Blue nebula - medium */
#define T_NEBULA_PURPLE1 6       /* Purple nebula - light wisps */
#define T_NEBULA_PURPLE2 7       /* Purple nebula - medium */
#define T_NEBULA_MIX     8       /* Blue/purple nebula mix */
#define T_STAR_CLUSTER   9       /* Dense star cluster */
/* Note: T_DISTANT_GAL and T_SPACE_DUST removed to fit sprites in VRAM */
/* Use T_STAR_CLUSTER and T_NEBULA_MIX as replacements */
#define NUM_TILES        10

/*============================================================================
 * GAMEPLAY CONSTANTS
 *============================================================================*/
#define PLAYER_SPEED     4       /* Pixels per frame (multiple of 4 for aligned blits) */
#define SCROLL_SPEED     128     /* 0.5 pixels/frame in 8.8 fixed point (camera uses 8.8) */

/*============================================================================
 * BULLET SYSTEM CONSTANTS
 * Sleek plasma projectiles with 4-pixel aligned rendering.
 * Vertical movement is per-pixel, horizontal is 4-pixel aligned.
 *============================================================================*/
#define MAX_BULLETS      8       /* Maximum active bullets (reduced from 16 to fit cache) */
#define BULLET_SPEED     8       /* Pixels per frame (fast plasma bolts!) */
#define FIRE_COOLDOWN    4       /* Frames between shots (~15 shots/sec at 60Hz) */
#define BULLET_SPREAD    4       /* Horizontal offset between dual shots */

/*============================================================================
 * VIEWPORT CULLING - Simple rectangle check in WORLD coordinates
 * 
 * Viewport is a rectangle at (cam_x, cam_y) with size 320x200.
 * Sprite is visible if its world position is inside the viewport.
 *============================================================================*/
static int viewport_is_visible(int16_t world_x, int16_t world_y,
                               int16_t cam_x, int16_t cam_y,
                               uint16_t sprite_w, uint16_t sprite_h) {
    /* Viewport bounds in world coordinates */
    int16_t vp_left = cam_x;
    int16_t vp_top = cam_y;
    int16_t vp_right = cam_x + SCREEN_WIDTH - sprite_w;
    int16_t vp_bottom = cam_y + SCREEN_HEIGHT - sprite_h;
    
    /* Sprite visible if fully inside viewport */
    return (world_x >= vp_left && world_x <= vp_right &&
            world_y >= vp_top && world_y <= vp_bottom);
}

/* Same check but with margin - for deactivation */
static int viewport_is_within_margin(int16_t world_x, int16_t world_y,
                                     int16_t cam_x, int16_t cam_y,
                                     uint16_t sprite_w, uint16_t sprite_h,
                                     int16_t margin) {
    int16_t vp_left = cam_x - margin;
    int16_t vp_top = cam_y - margin;
    int16_t vp_right = cam_x + SCREEN_WIDTH - sprite_w + margin;
    int16_t vp_bottom = cam_y + SCREEN_HEIGHT - sprite_h + margin;
    
    return (world_x >= vp_left && world_x <= vp_right &&
            world_y >= vp_top && world_y <= vp_bottom);
}

/*============================================================================
 * GLOBAL STATE
 *============================================================================*/
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;
static retro_modex_tilemap_t g_tilemap;
static retro_camera_t g_camera;
static retro_viewport_t g_viewport;

/* Player uses composite_actor - groups ship body and exhaust effects */
static retro_composite_actor_t g_player;

/* VRAM asset manager */
static vram_assets_t g_assets;

static uint8_t g_map[MAP_HEIGHT * MAP_WIDTH];
static uint8_t g_running = 1;
static int16_t g_player_x = 152;   /* World X */
static int16_t g_player_y = 1400;  /* World Y (start near bottom of level) */
static uint8_t g_exhaust_frame = 0;
static uint8_t g_exhaust_anim_tick = 0;

/* Bullet system state */
static retro_projectile_pool_t g_bullet_pool;
static uint8_t g_fire_cooldown = 0;

/* DEBUG: Flash background on hit */
static uint8_t g_debug_flash = 0;

/*============================================================================
 * PALETTE - Cinematic Space Theme (256 colors)
 * Designed for rich nebulae, twinkling stars, and metallic ships
 *============================================================================*/
static const uint8_t g_palette[768] = {
    /* 0: Deep space black */
    0, 0, 2,
    /* 1-7: Space background gradients (very dark blues) */
    0, 0, 3,   0, 0, 4,   0, 1, 5,   1, 1, 6,   1, 2, 7,   2, 2, 8,   2, 3, 9,
    /* 8-15: Stars - dim to bright white */
    12, 12, 14,  18, 18, 22,  26, 28, 32,  36, 38, 44,
    52, 54, 58,  58, 60, 62,  62, 63, 63,  63, 63, 63,
    /* 16-31: Blue nebula gradient (16 shades - dark to bright) */
    0, 0, 6,    0, 1, 9,    0, 2, 12,   1, 4, 16,
    2, 6, 20,   3, 9, 25,   4, 12, 30,  6, 16, 36,
    8, 20, 42,  12, 26, 48, 16, 32, 52, 22, 38, 56,
    28, 44, 58, 36, 50, 60, 44, 56, 62, 54, 60, 63,
    /* 32-47: Purple/magenta nebula gradient (16 shades) */
    4, 0, 6,    7, 0, 10,   10, 1, 14,  14, 2, 19,
    18, 3, 24,  23, 5, 30,  28, 8, 36,  34, 12, 42,
    40, 16, 48, 46, 22, 52, 50, 28, 56, 54, 36, 58,
    57, 44, 60, 59, 52, 61, 61, 58, 62, 63, 62, 63,
    /* 48-55: Warm star colors (yellow/orange tints) */
    63, 63, 50,  63, 60, 40,  63, 56, 32,  63, 50, 24,
    60, 44, 20,  55, 38, 16,  48, 32, 12,  40, 26, 10,
    /* 56-63: Cosmic dust (pale blue-grey) */
    8, 10, 14,   12, 14, 20,  16, 20, 28,  22, 26, 36,
    28, 34, 44,  36, 42, 52,  44, 50, 58,  52, 56, 62,
    /* 64-79: Player ship (cyan/teal metallic with highlights) */
    0, 6, 10,   0, 10, 16,   2, 16, 24,   6, 24, 34,
    12, 34, 44,  20, 44, 52,  30, 52, 58,  42, 58, 62,
    54, 62, 63,  63, 63, 63,  40, 50, 56,  28, 38, 46,
    16, 24, 32,  8, 14, 22,   4, 8, 14,    2, 4, 8,
    /* 80-95: Boss colors (dark red/maroon metallic - enemy ship) */
    10, 2, 2,    16, 4, 4,    24, 8, 6,    32, 12, 8,   /* 80-83: shadows */
    40, 18, 12,  48, 24, 16,  54, 32, 22,  58, 40, 28,  /* 84-87: mid tones */
    60, 48, 36,  62, 54, 44,  63, 58, 50,  63, 60, 54,  /* 88-91: highlights */
    56, 44, 32,  50, 36, 24,  44, 28, 16,  38, 22, 10,  /* 92-95: warm accent */
    /* 96-111: Distant galaxy colors (warm pastels) */
    16, 14, 20,  24, 20, 30,  32, 28, 40,  42, 38, 50,
    52, 48, 58,  58, 54, 60,  62, 58, 62,  56, 52, 58,
    48, 44, 52,  40, 38, 46,  32, 30, 38,  24, 24, 30,
    18, 18, 24,  12, 12, 18,  8, 8, 12,    4, 4, 8,
    /* 112-127: Red/orange accent stars */
    63, 32, 16,  63, 40, 24,  63, 48, 32,  63, 54, 42,
    60, 28, 12,  55, 24, 8,   48, 20, 6,   40, 16, 4,
    32, 12, 2,   24, 8, 1,    18, 6, 0,    12, 4, 0,
    8, 2, 0,     5, 1, 0,     3, 0, 0,     1, 0, 0,
    /* 128-143: Exhaust flames (white-yellow-orange-red cycle) */
    63, 63, 63,  63, 63, 52,  63, 60, 40,  63, 54, 28,
    63, 46, 18,  63, 38, 10,  60, 30, 6,   55, 24, 4,
    48, 18, 2,   40, 14, 1,   32, 10, 0,   24, 6, 0,
    16, 4, 2,    10, 2, 4,    6, 1, 4,     3, 0, 3,
    /* 144-159: Blue flame variant (for alternate exhaust) */
    63, 63, 63,  52, 58, 63,  40, 50, 63,  28, 42, 63,
    18, 34, 60,  12, 26, 55,  8, 20, 48,   4, 14, 40,
    2, 10, 32,   1, 6, 24,    0, 4, 18,    0, 2, 12,
    2, 1, 8,     4, 0, 6,     3, 0, 4,     2, 0, 2,
    /* 160-175: Green nebula (for variety zones) */
    0, 6, 4,     0, 10, 6,    1, 16, 10,   2, 22, 14,
    4, 30, 20,   8, 38, 26,   14, 46, 34,  22, 52, 42,
    32, 56, 50,  42, 60, 56,  52, 62, 60,  58, 63, 62,
    48, 58, 54,  38, 50, 46,  28, 42, 36,  18, 32, 26,
    /* 176-191: Warm nebula (orange/red for danger zones) */
    8, 2, 0,     14, 4, 0,    22, 8, 1,    32, 14, 2,
    44, 22, 4,   54, 32, 8,   60, 44, 16,  63, 54, 28,
    63, 60, 42,  63, 62, 54,  60, 56, 48,  54, 48, 40,
    46, 40, 32,  38, 32, 24,  28, 24, 18,  20, 16, 12,
    /* 192-207: Cool grey metals */
    8, 8, 10,    14, 14, 18,  22, 22, 28,  32, 32, 40,
    42, 44, 50,  52, 54, 58,  60, 61, 62,  63, 63, 63,
    56, 56, 58,  48, 48, 52,  40, 40, 44,  32, 32, 36,
    24, 24, 28,  18, 18, 22,  12, 12, 16,  8, 8, 10,
    /* 208-223: Twinkling star animation colors */
    20, 22, 28,  28, 32, 40,  38, 44, 52,  50, 56, 60,
    63, 63, 63,  63, 63, 58,  63, 60, 50,  58, 54, 44,
    50, 46, 38,  42, 40, 34,  34, 34, 30,  28, 28, 26,
    22, 22, 24,  18, 18, 20,  14, 14, 16,  10, 10, 12,
    /* 224-239: Reserved for enemy ships */
    32, 8, 8,    44, 12, 12,  56, 20, 16,  63, 32, 24,
    63, 44, 36,  63, 54, 48,  56, 46, 40,  48, 38, 32,
    40, 30, 26,  32, 24, 20,  26, 18, 16,  20, 14, 12,
    16, 10, 8,   12, 8, 6,    8, 5, 4,     5, 3, 2,
    /* 240-255: UI and effects (bright yellow/orange for explosions and bullets) */
    63, 63, 48,  63, 55, 32,  63, 45, 20,  63, 35, 10,  /* 240-243: explosion yellows */
    0, 63, 0,    0, 48, 0,    0, 32, 0,    0, 16, 0,
    0, 63, 63,   0, 48, 63,   0, 32, 48,   0, 16, 32,
    63, 0, 63,   48, 0, 48,   32, 0, 32,   16, 0, 16
};

/*============================================================================
 * TILE GRAPHICS - Beautiful Space Environment Tiles
 * Palette reference:
 *   0-7:   Deep space blacks/dark blues
 *   8-15:  Stars (dim to bright white)
 *   16-31: Blue nebula gradient
 *   32-47: Purple nebula gradient
 *   48-55: Warm star colors (yellow/orange)
 *   56-63: Cosmic dust
 *============================================================================*/

/* Tile 0: Deep Space - Nearly black with very faint distant stars */
static const uint8_t tile_space_dark[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,8,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,8,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 1: Star Field - Scattered bright stars on deep space */
static const uint8_t tile_stars1[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,15,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,10,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,12,0},
    {0,0,0,0,0,0,0,14,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,11,0,0,0,0,0,0},
    {0,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,9,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,10,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 2: Star Field Variant 2 - Different star positions */
static const uint8_t tile_stars2[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,48,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,13,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,15,0,0,0,0},
    {0,11,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,14,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,10,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 3: Dense Star Field */
static const uint8_t tile_stars3[16][16] = {
    {0,0,0,0,0,0,0,15,0,0,0,0,0,0,0,0},
    {0,0,0,12,0,0,0,0,0,0,0,0,0,0,10,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,14,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,48,0,0,0,0,0,0,0,0,0,11,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,13,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,9,0,0,0,0,0,0,0,0,0,15,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,12,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,10,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,14,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 4: Blue Nebula - Light Wisps */
static const uint8_t tile_nebula_blue1[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,16,16,17,0,0,0,0,0,0,0},
    {0,0,0,0,0,16,17,18,18,17,0,0,0,0,0,0},
    {0,0,0,0,16,17,18,19,19,18,17,0,0,0,0,0},
    {0,0,0,0,17,18,19,20,20,19,18,0,0,0,0,0},
    {0,0,0,16,17,19,20,21,20,20,17,16,0,0,0,0},
    {0,0,0,16,18,19,20,20,20,19,17,0,0,0,0,0},
    {0,0,0,0,17,18,19,20,19,18,0,0,0,0,15,0},
    {0,0,0,0,0,17,18,19,18,17,0,0,0,0,0,0},
    {0,0,0,0,0,0,17,17,17,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,12,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 5: Blue Nebula - Denser */
static const uint8_t tile_nebula_blue2[16][16] = {
    {0,0,0,17,18,19,19,18,17,0,0,0,0,0,0,0},
    {0,0,17,18,20,22,23,22,20,18,16,0,0,0,0,0},
    {0,16,18,20,23,25,26,25,23,20,18,16,0,0,0,0},
    {0,17,19,22,25,27,28,27,25,22,19,17,0,0,0,0},
    {16,18,21,24,27,29,30,29,27,24,21,18,16,0,0,0},
    {17,19,23,26,29,30,31,30,29,26,22,19,17,0,0,0},
    {17,20,24,27,29,30,30,30,28,25,22,19,16,0,0,0},
    {16,19,23,26,28,29,29,28,26,23,20,17,0,0,0,0},
    {0,18,21,24,26,27,27,26,24,21,18,16,0,0,0,0},
    {0,16,19,22,24,25,25,24,22,19,17,0,0,0,0,0},
    {0,0,17,20,22,23,23,22,20,17,0,0,0,0,0,0},
    {0,0,0,18,20,21,21,20,18,0,0,0,0,0,0,0},
    {0,0,0,0,17,19,19,18,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,17,17,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,14,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 6: Purple Nebula - Light Wisps */
static const uint8_t tile_nebula_purple1[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,32,33,32,0,0},
    {0,0,0,0,0,0,0,0,0,0,32,34,35,34,32,0},
    {0,0,0,0,0,0,0,0,0,32,34,36,37,36,33,0},
    {0,0,0,0,0,0,0,0,32,34,36,38,38,36,34,32},
    {0,0,0,0,0,0,0,32,34,36,38,39,38,36,34,32},
    {0,0,0,0,0,0,32,33,35,37,38,38,37,35,33,0},
    {0,0,15,0,0,0,32,34,35,36,37,36,35,34,0,0},
    {0,0,0,0,0,0,0,33,34,35,35,34,33,0,0,0},
    {0,0,0,0,0,0,0,0,33,34,34,33,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,32,32,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,11,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 7: Purple Nebula - Denser */
static const uint8_t tile_nebula_purple2[16][16] = {
    {0,0,0,0,0,0,32,33,34,34,33,32,0,0,0,0},
    {0,0,0,0,32,34,36,38,40,40,38,36,34,32,0,0},
    {0,0,0,33,35,38,41,43,44,44,42,40,37,34,0,0},
    {0,0,34,36,39,42,44,46,47,46,44,42,39,36,32,0},
    {0,33,36,39,43,45,46,47,47,46,45,43,40,37,33,0},
    {32,35,38,42,45,46,47,47,47,46,45,42,39,36,33,0},
    {33,36,40,43,45,46,47,47,46,45,43,40,38,35,32,0},
    {33,37,41,43,45,46,46,46,45,44,42,39,36,34,0,0},
    {32,35,39,42,44,45,45,44,43,41,39,37,34,32,0,0},
    {0,34,37,40,42,43,43,42,41,39,37,34,32,0,0,0},
    {0,32,35,38,40,41,41,40,38,36,34,32,0,0,0,0},
    {0,0,33,36,38,39,39,38,36,34,32,0,0,0,0,0},
    {0,0,0,34,36,37,37,36,34,32,0,0,0,0,0,0},
    {0,0,0,0,33,35,35,34,32,0,0,0,0,0,0,0},
    {0,0,0,0,0,32,33,32,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 8: Mixed Blue/Purple Nebula - Transition zone */
static const uint8_t tile_nebula_mix[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,17,18,18,17,0,0,0,0,0,0,0,0},
    {0,0,0,17,19,21,22,20,18,0,0,0,0,0,0,0},
    {0,0,17,20,23,25,25,23,20,17,0,0,0,0,0,0},
    {0,16,19,23,26,28,27,25,22,18,33,0,0,0,0,0},
    {0,17,21,25,28,29,28,26,23,35,37,35,0,0,0,0},
    {0,18,23,27,29,30,29,35,38,40,41,38,34,0,0,0},
    {0,17,22,26,28,35,38,41,43,44,42,39,35,32,0,0},
    {0,0,20,24,34,38,42,44,45,44,42,38,34,0,0,0},
    {0,0,18,33,37,41,43,44,43,42,39,36,32,0,0,0},
    {0,0,32,36,39,42,43,42,41,39,36,33,0,0,0,0},
    {0,0,0,34,37,40,41,40,38,36,33,0,0,0,0,0},
    {0,0,0,0,35,37,38,37,35,33,0,0,0,14,0,0},
    {0,0,0,0,0,34,35,34,32,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,32,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 9: Star Cluster - Dense bright stars */
static const uint8_t tile_star_cluster[16][16] = {
    {0,0,0,0,0,0,12,0,0,0,0,0,14,0,0,0},
    {0,0,0,0,14,0,0,0,0,0,15,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,12,0},
    {0,0,10,0,0,0,0,15,13,14,0,0,0,0,0,0},
    {0,0,0,0,0,0,14,15,15,15,14,0,0,0,0,0},
    {0,13,0,0,0,15,15,48,15,15,15,12,0,0,0,0},
    {0,0,0,0,14,15,15,15,15,15,14,0,0,0,0,0},
    {0,0,0,0,0,15,15,15,15,14,0,0,0,0,10,0},
    {0,0,0,0,14,15,48,15,14,0,0,0,0,0,0,0},
    {0,0,15,0,0,14,15,14,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,13,0,0,0,0,0,13,0,0,0},
    {0,0,0,0,12,0,0,0,0,0,14,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,14,0},
    {0,10,0,0,0,0,11,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 10: Distant Galaxy - Fuzzy spiral smudge */
static const uint8_t tile_distant_gal[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,96,97,0,0,0,0,0,0},
    {0,0,0,0,0,0,97,99,101,102,100,97,0,0,0,0},
    {0,0,0,0,0,98,101,104,106,105,103,99,96,0,0,0},
    {0,0,0,0,97,101,105,107,107,106,104,100,97,0,0,0},
    {0,0,0,0,99,103,106,107,107,106,103,99,0,0,0,0},
    {0,0,0,0,98,102,105,107,106,104,101,97,0,0,0,0},
    {0,0,0,0,0,99,102,104,103,101,98,0,0,0,0,0},
    {0,0,0,0,0,0,98,100,99,97,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,96,96,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,10,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile 11: Cosmic Dust - Scattered particles */
static const uint8_t tile_space_dust[16][16] = {
    {0,0,0,0,0,0,0,56,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,57,0,0,0},
    {0,0,0,57,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,58,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,57,0,0,0,0,0,0,0,0,56,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,58,0,0,0,0,0,0,0,0,0,57,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,56,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,58,0,0},
    {0,0,57,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,56,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/* Tile array for upload - reduced to 10 tiles to fit in 40 columns */
static const uint8_t (*tiles[NUM_TILES])[16] = {
    tile_space_dark, tile_stars1, tile_stars2, tile_stars3,
    tile_nebula_blue1, tile_nebula_blue2, tile_nebula_purple1, tile_nebula_purple2,
    tile_nebula_mix, tile_star_cluster
};

/*============================================================================
 * SPRITE GRAPHICS - Simple 16x16 format for engine upload
 * Color 0 = transparent, palette indices 64-79 = ship colors
 *============================================================================*/

/* Player ship - sleek cyan fighter pointing UP (16x16 format) */
static const uint8_t g_sprite_player[16][16] = {
    /* Row 0: nose tip */
    {0, 0, 0, 0, 0,70,70, 0, 0,70,70, 0, 0, 0, 0, 0},
    /* Row 1 */
    {0, 0, 0, 0,79,71,71,79,79,71,71,79, 0, 0, 0, 0},
    /* Row 2 */
    {0, 0, 0, 0,78,70,70,78,78,70,70,78, 0, 0, 0, 0},
    /* Row 3 */
    {0, 0, 0,79,68,76,76,68,68,76,76,68,79, 0, 0, 0},
    /* Row 4: cockpit */
    {0, 0,68,68,67,77,77,67,67,77,77,67,68,68, 0, 0},
    /* Row 5: wings start */
    {0,79,70,79,66,70,70,66,66,70,70,66,79,70,79, 0},
    /* Row 6 */
    {79,69,70,69,65,69,69,65,65,69,69,65,69,70,69,79},
    /* Row 7 */
    {70,68,69,68,64,68,68,64,64,68,68,64,68,69,68,70},
    /* Row 8: wing body */
    {71,67,68,67,65,67,67,65,65,67,67,65,67,68,67,71},
    /* Row 9 */
    {72,66,67,66,66,66,66,66,66,66,66,66,66,67,66,72},
    /* Row 10 */
    {73,65,66,65,67,65,65,67,67,65,65,67,65,66,65,73},
    /* Row 11 */
    {74,64,65,79,68,64,64,68,68,64,64,68,79,65,64,74},
    /* Row 12: engines */
    {0,79,79, 0,69,79,79,69,69,79,79,69, 0,79,79, 0},
    /* Row 13 */
    {0,78,78, 0,70,78,78,70,70,78,78,70, 0,78,78, 0},
    /* Row 14 */
    {0, 0, 0, 0,79,64,64,79,79,64,64,79, 0, 0, 0, 0},
    /* Row 15 */
    {0, 0, 0, 0, 0,79,79, 0, 0,79,79, 0, 0, 0, 0, 0}
};

/* Player ship tilted RIGHT - banking hard right (16x16 format)
 * This single sprite is MIRRORED at runtime for left banking,
 * saving 50% VRAM cache space. */
static const uint8_t g_sprite_player_tilt[16][16] = {
    /* Row 0: nose tip - shifted left to show right bank */
    {0, 0, 0, 0, 0, 0,70,70,70, 0, 0, 0, 0, 0, 0, 0},
    /* Row 1 */
    {0, 0, 0, 0, 0,79,71,71,71,79, 0, 0, 0, 0, 0, 0},
    /* Row 2 */
    {0, 0, 0, 0,79,78,70,70,70,78,79, 0, 0, 0, 0, 0},
    /* Row 3 */
    {0, 0, 0,79,68,76,76,68,76,76,68,79, 0, 0, 0, 0},
    /* Row 4: cockpit - tilted */
    {0, 0, 0,68,67,77,77,67,77,77,67,68,68, 0, 0, 0},
    /* Row 5: wings start - right wing up, left wing down */
    {0, 0,70,79,66,70,70,66,70,70,66,79,70,79, 0, 0},
    /* Row 6 - right wing raised */
    {0,69,70,69,65,69,69,65,69,69,65,69,70,69,79, 0},
    /* Row 7 */
    {70,68,69,68,64,68,68,64,68,68,64,68,69,68,70,79},
    /* Row 8: wing body - asymmetric */
    {0,67,68,67,65,67,67,65,67,67,65,67,68,67,71,71},
    /* Row 9 */
    {0, 0,67,66,66,66,66,66,66,66,66,66,67,66,72,72},
    /* Row 10 */
    {0, 0, 0,65,67,65,65,67,65,65,67,65,66,65,73,73},
    /* Row 11 */
    {0, 0, 0, 0,68,64,64,68,64,64,68,79,65,64,74,74},
    /* Row 12: engines - tilted */
    {0, 0, 0, 0, 0,79,79,69,79,79,69, 0,79,79,79, 0},
    /* Row 13 */
    {0, 0, 0, 0, 0, 0,78,70,78,78,70, 0,78,78, 0, 0},
    /* Row 14 */
    {0, 0, 0, 0, 0, 0, 0,79,64,64,79, 0, 0, 0, 0, 0},
    /* Row 15 */
    {0, 0, 0, 0, 0, 0, 0, 0,79,79, 0, 0, 0, 0, 0, 0}
};

/* Exhaust flame frame 1 - Main thrust (16x16 format)
 * Uses palette 128-143 for animated flame colors
 * Positioned to appear below ship engines */
static const uint8_t g_sprite_exhaust1[16][16] = {
    /* Row 0: connect to ship engines */
    {0, 0, 0, 0,131,129,129,131,131,129,129,131, 0, 0, 0, 0},
    /* Row 1 */
    {0, 0, 0, 0,133,130,130,133,133,130,130,133, 0, 0, 0, 0},
    /* Row 2 */
    {0, 0, 0, 0,135,132,132,135,135,132,132,135, 0, 0, 0, 0},
    /* Row 3 */
    {0, 0, 0, 0, 0,134,134, 0, 0,134,134, 0, 0, 0, 0, 0},
    /* Row 4 */
    {0, 0, 0, 0, 0,136,136, 0, 0,136,136, 0, 0, 0, 0, 0},
    /* Row 5 */
    {0, 0, 0, 0, 0,138,138, 0, 0,138,138, 0, 0, 0, 0, 0},
    /* Row 6 */
    {0, 0, 0, 0, 0,140,140, 0, 0,140,140, 0, 0, 0, 0, 0},
    /* Row 7 */
    {0, 0, 0, 0, 0,142,142, 0, 0,142,142, 0, 0, 0, 0, 0},
    /* Row 8: flame tips */
    {0, 0, 0, 0, 0, 0,143, 0, 0,143, 0, 0, 0, 0, 0, 0},
    /* Row 9-15: empty (flame is short in frame 1) */
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Exhaust flame frame 2 - Extended thrust (16x16 format)
 * Longer flames for alternating animation */
static const uint8_t g_sprite_exhaust2[16][16] = {
    /* Row 0: connect to ship engines */
    {0, 0, 0, 0,129,128,128,129,129,128,128,129, 0, 0, 0, 0},
    /* Row 1 */
    {0, 0, 0, 0,131,129,129,131,131,129,129,131, 0, 0, 0, 0},
    /* Row 2 */
    {0, 0, 0, 0,133,131,131,133,133,131,131,133, 0, 0, 0, 0},
    /* Row 3 */
    {0, 0, 0, 0,135,133,133,135,135,133,133,135, 0, 0, 0, 0},
    /* Row 4 */
    {0, 0, 0, 0, 0,135,135, 0, 0,135,135, 0, 0, 0, 0, 0},
    /* Row 5 */
    {0, 0, 0, 0, 0,137,137, 0, 0,137,137, 0, 0, 0, 0, 0},
    /* Row 6 */
    {0, 0, 0, 0, 0,139,139, 0, 0,139,139, 0, 0, 0, 0, 0},
    /* Row 7 */
    {0, 0, 0, 0, 0,141,141, 0, 0,141,141, 0, 0, 0, 0, 0},
    /* Row 8 */
    {0, 0, 0, 0, 0,143,143, 0, 0,143,143, 0, 0, 0, 0, 0},
    /* Row 9 */
    {0, 0, 0, 0, 0, 0,143, 0, 0,143, 0, 0, 0, 0, 0, 0},
    /* Row 10 */
    {0, 0, 0, 0, 0, 0,143, 0, 0,143, 0, 0, 0, 0, 0, 0},
    /* Row 11: flame tips */
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Front exhaust - Reverse thrust (16x16 format)
 * Uses palette 144-159 (blue flame) for braking effect
 * Flame points UPWARD from top of ship - appears when moving backward (down) */
static const uint8_t g_sprite_front_exhaust[16][16] = {
    /* Row 0-6: empty (flame starts lower to connect to ship top) */
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    /* Row 7: flame tips (pointing up) */
    {0, 0, 0, 0, 0, 0, 0,159,159, 0, 0, 0, 0, 0, 0, 0},
    /* Row 8 */
    {0, 0, 0, 0, 0, 0, 0,157,157, 0, 0, 0, 0, 0, 0, 0},
    /* Row 9 */
    {0, 0, 0, 0, 0, 0,155,155,155,155, 0, 0, 0, 0, 0, 0},
    /* Row 10 */
    {0, 0, 0, 0, 0, 0,153,153,153,153, 0, 0, 0, 0, 0, 0},
    /* Row 11 */
    {0, 0, 0, 0, 0, 0,151,149,149,151, 0, 0, 0, 0, 0, 0},
    /* Row 12 */
    {0, 0, 0, 0, 0, 0,149,147,147,149, 0, 0, 0, 0, 0, 0},
    /* Row 13 */
    {0, 0, 0, 0, 0, 0,147,145,145,147, 0, 0, 0, 0, 0, 0},
    /* Row 14 */
    {0, 0, 0, 0, 0, 0,145,144,144,145, 0, 0, 0, 0, 0, 0},
    /* Row 15: connect to ship top (brightest/hottest) */
    {0, 0, 0, 0, 0, 0,144,144,144,144, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * BULLET SPRITE - Sleek Plasma Bolt
 * 
 * A modern, elongated energy projectile firing UPWARD.
 * Uses bright cyan/white core with teal glow (palette 64-79 = ship colors)
 * Designed for 4-pixel aligned horizontal rendering.
 * 
 * Design: Vertical ellipse with hot core and trailing glow
 *   - Bright white/cyan tip (palette 73-77)
 *   - Teal energy body (palette 68-72)  
 *   - Fading trail (palette 64-67)
 *============================================================================*/
static const uint8_t g_sprite_bullet[16][16] = {
    /* Row 0-1: Leading tip - brightest (shifted 1px left for alignment) */
    {0, 0, 0, 0, 0, 0,77,77, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,77,77,77,77, 0, 0, 0, 0, 0, 0, 0},
    /* Row 2-3: Hot core */
    {0, 0, 0, 0, 0,76,77,77,76, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,73,75,77,77,75,73, 0, 0, 0, 0, 0, 0},
    /* Row 4-6: Bright body */
    {0, 0, 0, 0,72,74,76,76,74,72, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,71,73,75,75,73,71, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,70,72,74,74,72,70, 0, 0, 0, 0, 0, 0},
    /* Row 7-9: Mid body with glow */
    {0, 0, 0, 0,69,71,73,73,71,69, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,68,70,72,72,70,68, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,67,69,71,71,69,67, 0, 0, 0, 0, 0, 0},
    /* Row 10-12: Fading trail */
    {0, 0, 0, 0,66,68,70,70,68,66, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,67,69,69,67, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,66,68,68,66, 0, 0, 0, 0, 0, 0, 0},
    /* Row 13-15: Trail tip */
    {0, 0, 0, 0, 0, 0,66,66, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,65,65, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,64,64, 0, 0, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * BOSS SPRITE - Giant Space Mech (4 parts: head, body, left arm, right arm)
 * 
 * Using palette 80-95 for boss colors:
 *   80-87: Dark red/maroon tones (armor shadows)
 *   88-95: Bright red/orange tones (armor highlights, engines)
 * 
 * Layout (each part is 16x16):
 *       [head]
 *  [arm][body][arm]
 *============================================================================*/

/* Boss head - 16x16, menacing cockpit/sensor array */
static const uint8_t g_sprite_boss_head[16][16] = {
    {0, 0, 0, 0, 0, 0,80,80,80,80, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,82,84,86,86,84,82, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,80,84,88,90,90,88,84,80, 0, 0, 0, 0},
    {0, 0, 0,80,82,86,90,92,92,90,86,82,80, 0, 0, 0},
    {0, 0,80,82,84,88,92,94,94,92,88,84,82,80, 0, 0},
    {0, 0,82,84,86, 0,94, 0, 0,94, 0,86,84,82, 0, 0},
    {0, 0,84,86,88, 0, 0,95,95, 0, 0,88,86,84, 0, 0},
    {0, 0,82,84,86,88,90,92,92,90,88,86,84,82, 0, 0},
    {0, 0,80,82,84,86,88,90,90,88,86,84,82,80, 0, 0},
    {0, 0, 0,80,82,84,86,88,88,86,84,82,80, 0, 0, 0},
    {0, 0, 0, 0,80,82,84,86,86,84,82,80, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,80,82,84,84,82,80, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,80,82,82,80, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0,80,80, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Boss body - 16x16, main hull with engines */
static const uint8_t g_sprite_boss_body[16][16] = {
    {0, 0, 0, 0, 0, 0,80,82,82,80, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,80,82,84,86,86,84,82,80, 0, 0, 0, 0},
    {0, 0, 0,80,82,84,86,88,88,86,84,82,80, 0, 0, 0},
    {0, 0,80,82,84,86,88,90,90,88,86,84,82,80, 0, 0},
    {0,80,82,84,86,88,90,92,92,90,88,86,84,82,80, 0},
    {80,82,84,86,88,90,92,94,94,92,90,88,86,84,82,80},
    {82,84,86,88,90,92,94,95,95,94,92,90,88,86,84,82},
    {84,86,88,90,92,94,95,95,95,95,94,92,90,88,86,84},
    {84,86,88,90,92,94,95,95,95,95,94,92,90,88,86,84},
    {82,84,86,88,90,92,94,95,95,94,92,90,88,86,84,82},
    {80,82,84,86,88,90,92,94,94,92,90,88,86,84,82,80},
    {0,80,82,84,86,88,90,92,92,90,88,86,84,82,80, 0},
    {0, 0,80,82,84,86,88,90,90,88,86,84,82,80, 0, 0},
    {0, 0, 0,80,82,84,86,88,88,86,84,82,80, 0, 0, 0},
    {0, 0, 0, 0,80,82,84,86,86,84,82,80, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,80,82,84,84,82,80, 0, 0, 0, 0, 0}
};

/* Boss left arm (cannon) - 16x16 */
static const uint8_t g_sprite_boss_arm[16][16] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,80,82, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,80,82,84,82},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,80,82,84,86,84},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0,80,82,84,86,88,86},
    {0, 0, 0, 0, 0, 0, 0, 0, 0,80,82,84,86,88,90,88},
    {0, 0, 0, 0, 0, 0, 0, 0,80,82,84,86,88,90,92,90},
    {0, 0, 0, 0, 0, 0, 0,80,82,84,86,88,90,92,94,92},
    {0, 0, 0, 0, 0, 0,80,82,84,86,88,90,92,94,95,94},
    {0, 0, 0, 0, 0,80,82,84,86,88,90,92,94,95,95,95},
    {0, 0, 0, 0,80,82,84,86,88,90,92,94,95,94,92,90},
    {0, 0, 0,80,82,84,86,88,90,92,94,92,90,88,86,84},
    {0, 0,80,82,84,86,88,90,92,90,88,86,84,82,80, 0},
    {0, 0,82,84,86,88,90,88,86,84,82,80, 0, 0, 0, 0},
    {0, 0,84,86,88,86,84,82,80, 0, 0, 0, 0, 0, 0, 0},
    {0, 0,86,84,82,80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0,84,82,80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * PLAYER COMPOSITE ACTOR DEFINITIONS (Static/ROM)
 * 
 * The player ship is a composite of:
 *   Part 0: Ship body (center sprite or tilt sprite based on movement)
 *   Part 1: Rear exhaust (main thrust - red/yellow flame)
 *   Part 2: Front exhaust (reverse thrust - blue flame)
 * 
 * Benefits of composite over separate actors:
 *   - Single position update moves all parts
 *   - Bounding box for collision detection
 *   - Part enable/disable for exhaust visibility
 *   - Cleaner code with less manual synchronization
 *============================================================================*/

/* Player part indices */
#define PLAYER_PART_BODY          0
#define PLAYER_PART_REAR_EXHAUST  1
#define PLAYER_PART_FRONT_EXHAUST 2

/* Player ship part definitions */
static const retro_part_def_t g_player_parts[] = {
    /* Part 0: Ship body - center of composite */
    { 
        .offset_x = 0, .offset_y = 0,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,       /* Single frame - tilt/center switched via sprite_cache */
        .anim_speed = 0,        /* No auto-animation, controlled by code */
        .flags = 0,
        .z_order = 10           /* Middle layer */
    },
    /* Part 1: Rear exhaust - below ship (main thrust) */
    {
        .offset_x = 0, .offset_y = 16,
        .size = VRAM_SIZE_16x16,
        .frame_count = 2,       /* 2-frame animation */
        .anim_speed = 4,        /* Animate every 4 ticks */
        .flags = PART_FLAG_OPTIONAL | PART_FLAG_ANIM_LOOP | PART_FLAG_BEHIND,
        .z_order = 5            /* Behind ship */
    },
    /* Part 2: Front exhaust - above ship (reverse thrust) */
    {
        .offset_x = 0, .offset_y = -16,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,       /* Single frame for now */
        .anim_speed = 4,
        .flags = PART_FLAG_OPTIONAL | PART_FLAG_ANIM_LOOP | PART_FLAG_BEHIND,
        .z_order = 5            /* Behind ship */
    }
};

/* Player composite definition */
static const retro_composite_def_t g_player_def = {
    .name = "player_ship",
    .parts = g_player_parts,
    .part_count = 3,
    .bounding_width = 16,       /* Collision box = body size */
    .bounding_height = 16,
    .origin_x = 8,              /* Center of 16x16 body */
    .origin_y = 8
};

/*============================================================================
 * BOSS COMPOSITE ACTOR DEFINITIONS (Static/ROM)
 *============================================================================*/

/* Boss part definitions */
static const retro_part_def_t g_boss_parts[] = {
    /* Part 0: Head - top center */
    { 
        .offset_x = 16, .offset_y = 0,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .anim_speed = 0,
        .flags = 0,
        .z_order = 20
    },
    /* Part 1: Body - center */
    {
        .offset_x = 16, .offset_y = 16,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .anim_speed = 0,
        .flags = 0,
        .z_order = 10
    },
    /* Part 2: Left arm (cannon) */
    {
        .offset_x = 0, .offset_y = 12,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .anim_speed = 0,
        .flags = PART_FLAG_OPTIONAL,  /* Can be destroyed */
        .z_order = 15
    },
    /* Part 3: Right arm (cannon) - mirrored left arm */
    {
        .offset_x = 32, .offset_y = 12,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .anim_speed = 0,
        .flags = PART_FLAG_OPTIONAL | PART_FLAG_FLIP_H,  /* Mirrored */
        .z_order = 15
    }
};

/* Boss composite definition */
static const retro_composite_def_t g_boss_def = {
    .name = "space_boss",
    .parts = g_boss_parts,
    .part_count = 4,
    .bounding_width = 48,    /* 3 × 16 */
    .bounding_height = 32,   /* 2 × 16 */
    .origin_x = 24,          /* Center */
    .origin_y = 16
};

/* Boss state */
static retro_composite_actor_t g_boss;
static uint8_t g_boss_active = 0;
static uint8_t g_boss_killed = 0;    /* Prevents respawn after death */
static int16_t g_boss_health = 100;
static uint8_t g_boss_flash_timer = 0;
static uint16_t g_boss_head_cache;
static uint16_t g_boss_body_cache;
static uint16_t g_boss_arm_cache;
static uint16_t g_boss_scratch[4];  /* One per part */
static int16_t g_boss_dir = 2;       /* Movement direction and speed */
static int16_t g_boss_local_x = 0;   /* Offset from center */

/* Boss trigger - activate when player reaches near top of map */
#define BOSS_TRIGGER_Y  200  /* World Y where boss appears */
#define BOSS_BULLET_DAMAGE  10  /* Damage per bullet hit */

/*============================================================================
 * ENEMY SYSTEM - Using Path and Spawn Modules
 * Single enemy following a keyframe path for step-by-step testing
 *============================================================================*/
#define MAX_ENEMIES      1       /* Start with 1 enemy for testing */
#define ENEMY_BULLET_SPEED 3     /* Enemy bullet speed (slower for fairness) */
#define ENEMY_FIRE_RATE  120     /* 2 seconds between enemy shots */

/* Enemy sprite - small fighter (16x16, uses palette 224-239) */
static const uint8_t g_sprite_enemy[16][16] = {
    {0, 0, 0, 0, 0, 0, 0,226,226, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,226,228,228,226, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,226,228,230,230,228,226, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,226,228,230,232,232,230,228,226, 0, 0, 0, 0},
    {0, 0, 0,226,228,230,232,234,234,232,230,228,226, 0, 0, 0},
    {0, 0,226,228,230,232,234,236,236,234,232,230,228,226, 0, 0},
    {0,226,228,230,232,234,236,238,238,236,234,232,230,228,226, 0},
    {226,228,230,232,234,236,238,239,239,238,236,234,232,230,228,226},
    {228,230,232,234,236,238,239,239,239,239,238,236,234,232,230,228},
    {226,228,230,232,234,236,238,239,239,238,236,234,232,230,228,226},
    {0,226,228,230,232,234,236,238,238,236,234,232,230,228,226, 0},
    {0, 0,226,228,230,232,234,236,236,234,232,230,228,226, 0, 0},
    {0, 0, 0,226,228,230,232,234,234,232,230,228,226, 0, 0, 0},
    {0, 0, 0, 0,226,228,230,232,232,230,228,226, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,226,228,230,230,228,226, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,226,228,228,226, 0, 0, 0, 0, 0, 0}
};

/* Enemy bullet sprite - bright plasma ball (yellow/white core) */
static const uint8_t g_sprite_enemy_bullet[16][16] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0,240,240, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,240,241,241,240, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,240,241,242,242,241,240, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,240,241,242,243,243,242,241,240, 0, 0, 0, 0},
    {0, 0, 0,240,241,242,243,15,15,243,242,241,240, 0, 0, 0},
    {0, 0, 0,240,241,242,243,15,15,243,242,241,240, 0, 0, 0},
    {0, 0, 0, 0,240,241,242,243,243,242,241,240, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,240,241,242,242,241,240, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,240,241,241,240, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0,240,240, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Explosion sprite frames (4 frames of animation) */
static const uint8_t g_sprite_explosion[4][16][16] = {
    /* Frame 0: Small bright core */
    {
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0,15,15, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0,15,243,243,15, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0,15,243,242,242,243,15, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0,15,243,242,242,243,15, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0,15,243,243,15, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0,15,15, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
    },
    /* Frame 1: Expanding fireball */
    {
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0,240, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0,240,241,242,241,240, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0,240,241,242,243,242,241,240, 0, 0, 0, 0, 0},
        {0, 0, 0,240,241,242,243,15,243,242,241,240, 0, 0, 0, 0},
        {0, 0, 0,241,242,243,15,15,15,243,242,241, 0, 0, 0, 0},
        {0, 0,240,242,243,15,15,15,15,15,243,242,240, 0, 0, 0},
        {0, 0, 0,241,242,243,15,15,15,243,242,241, 0, 0, 0, 0},
        {0, 0, 0,240,241,242,243,15,243,242,241,240, 0, 0, 0, 0},
        {0, 0, 0, 0,240,241,242,243,242,241,240, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0,240,241,242,241,240, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0,240, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
    },
    /* Frame 2: Large orange/red ball */
    {
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0,241, 0,241, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0,241,241,242,242,242,241,241, 0, 0, 0, 0, 0},
        {0, 0, 0,241,242,243,243,243,243,243,242,241, 0, 0, 0, 0},
        {0, 0,241,242,243,243,15,15,15,243,243,242,241, 0, 0, 0},
        {0, 0,241,243,243,15,15,15,15,15,243,243,241, 0, 0, 0},
        {0,241,242,243,15,15,15,15,15,15,15,243,242,241, 0, 0},
        {0, 0,242,243,15,15,15,15,15,15,15,243,242, 0, 0, 0},
        {0,241,242,243,15,15,15,15,15,15,15,243,242,241, 0, 0},
        {0, 0,241,243,243,15,15,15,15,15,243,243,241, 0, 0, 0},
        {0, 0,241,242,243,243,15,15,15,243,243,242,241, 0, 0, 0},
        {0, 0, 0,241,242,243,243,243,243,243,242,241, 0, 0, 0, 0},
        {0, 0, 0, 0,241,241,242,242,242,241,241, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0,241, 0,241, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
    },
    /* Frame 3: Fading sparks */
    {
        {0, 0, 0, 0, 0,240, 0, 0, 0,240, 0, 0, 0, 0, 0, 0},
        {0, 0, 0,240, 0, 0, 0, 0, 0, 0, 0,240, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0,241, 0,241, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0,241, 0, 0, 0,241, 0, 0, 0, 0, 0, 0},
        {0,240, 0, 0,241, 0, 0,242, 0, 0,241, 0, 0,240, 0, 0},
        {0, 0, 0,241, 0, 0,242,243,242, 0, 0,241, 0, 0, 0, 0},
        {0, 0,241, 0, 0,242,243,243,243,242, 0, 0,241, 0, 0, 0},
        {0, 0, 0, 0,242,243,243,243,243,243,242, 0, 0, 0, 0, 0},
        {0, 0,241, 0, 0,242,243,243,243,242, 0, 0,241, 0, 0, 0},
        {0, 0, 0,241, 0, 0,242,243,242, 0, 0,241, 0, 0, 0, 0},
        {0,240, 0, 0,241, 0, 0,242, 0, 0,241, 0, 0,240, 0, 0},
        {0, 0, 0, 0, 0,241, 0, 0, 0,241, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0,241, 0,241, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0,240, 0, 0, 0, 0, 0, 0, 0,240, 0, 0, 0, 0},
        {0, 0, 0, 0, 0,240, 0, 0, 0,240, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
    }
};

/*============================================================================
 * ENEMY PATH DEFINITION - Deltas from spawn point
 * Coordinates are RELATIVE to spawn position (0,0 = spawn location)
 * Enemy sweeps left, then right, then down
 * Times are in frames (60fps)
 *============================================================================*/
static const retro_path_keyframe_t g_enemy_path_keyframes[] = {
    /* Start at spawn point */
    { 0, 0, 0 },
    /* Move left and down */
    { -120, 60, 90 },
    /* Sweep to right side */
    { 100, 100, 180 },
    /* Curve back left */
    { -40, 120, 270 },
    /* Exit down */
    { 0, 240, 360 }
};
#define NUM_ENEMY_PATH_KEYFRAMES (sizeof(g_enemy_path_keyframes) / sizeof(g_enemy_path_keyframes[0]))

/* Enemy spawn definition - where and when enemy appears in the level */
typedef struct {
    int16_t trigger_world_y;    /* Camera Y that triggers spawn (scroll reaches here) */
    int16_t spawn_world_x;      /* World X where enemy spawns */
    int16_t spawn_world_y;      /* World Y where enemy spawns (above trigger for entry) */
} enemy_spawn_def_t;

/* Level enemy spawn data - in a real game this would be level data.
 * Camera scrolls UP (Y decreases), so trigger_y < spawn_y.
 * Spawn enemy when camera.y <= trigger_world_y. */
static const enemy_spawn_def_t g_enemy_spawn_def = {
    .trigger_world_y = 1300,    /* Trigger when camera reaches Y=1300 */
    .spawn_world_x = 160,       /* Center of screen */
    .spawn_world_y = 1280       /* 20 pixels above trigger (enters from top) */
};

/* Extended enemy struct - world coordinate model
 * - spawn_world_x/y: Where enemy spawns in world (trigger point)
 * - world_x/y: Current position = spawn + path_delta
 * - Path keyframes are DELTAS from spawn point (0,0 = spawn location)
 * - Screen position computed for rendering: screen = world - camera */
typedef struct {
    retro_enemy_state_t state;  /* From spawn.h */
    int16_t spawn_world_x;      /* Spawn point in world coordinates */
    int16_t spawn_world_y;
    int16_t world_x;            /* Current world X = spawn + path_delta */
    int16_t world_y;            /* Current world Y = spawn + path_delta */
    uint8_t health;             /* Hit points */
    uint8_t fire_timer;         /* Countdown to next shot */
    uint8_t triggered;          /* Has this enemy been triggered this cycle? */
    uint8_t visible;            /* Is visible within viewport (set by culling) */
    /* Rendering fields */
    uint16_t vram_addr;         /* Current VRAM position */
    uint16_t scratch_addr;      /* Background save slot */
    uint8_t was_visible;        /* Was on screen last frame */
} game_enemy_t;

/* Single enemy for testing */
static game_enemy_t g_enemy;

/* Path state for the single enemy */
static retro_path_t g_enemy_path;

/* Explosion state */
#define MAX_EXPLOSIONS 8
typedef struct {
    int16_t x;              /* World X */
    int16_t y;              /* World Y */
    uint16_t vram_addr;     /* VRAM position */
    uint16_t scratch_addr;  /* Background save */
    uint8_t active;         /* 1 = playing */
    uint8_t was_visible;    /* Was visible last frame */
    uint8_t frame;          /* Current animation frame (0-3) */
    uint8_t frame_timer;    /* Frames until next anim frame */
} explosion_t;

static explosion_t g_explosions[MAX_EXPLOSIONS];
static uint16_t g_enemy_cache;          /* VRAM cache for enemy sprite */
static uint16_t g_enemy_bullet_cache;   /* VRAM cache for enemy bullet */
static uint16_t g_explosion_cache[4];   /* VRAM cache for explosion frames */
static uint16_t g_enemy_scratch_base;   /* VRAM scratch for enemies */
static uint16_t g_explosion_scratch_base; /* VRAM scratch for explosions */

/*----------------------------------------------------------------------------
 * HIT SPARK EFFECTS - Small flash when bullet hits enemy (doesn't kill)
 * 
 * These are simpler than explosions:
 * - Single frame or 2-frame animation
 * - Short duration (4-8 frames)
 * - Spawned at bullet impact location
 * - Used for: bullet hits on multi-HP enemies, shield hits, etc.
 *----------------------------------------------------------------------------*/
#define MAX_HIT_SPARKS 8
#define HIT_SPARK_DURATION 6    /* Frames the spark stays visible */

typedef struct {
    int16_t x;              /* World X (at time of hit) */
    int16_t y;              /* World Y (at time of hit) */
    uint16_t vram_addr;     /* VRAM position */
    uint16_t scratch_addr;  /* Background save */
    uint8_t active;         /* 1 = playing */
    uint8_t was_visible;    /* Was visible last frame */
    uint8_t timer;          /* Frames remaining */
} hit_spark_t;

static hit_spark_t g_hit_sparks[MAX_HIT_SPARKS];
static uint16_t g_hit_spark_cache;          /* VRAM cache for hit spark sprite */
static uint16_t g_hit_spark_scratch_base;   /* VRAM scratch for hit sparks */

/*============================================================================
 * BATCH SPRITE RENDERER
 * Replaces manual 3-phase rendering with optimized batch processing.
 * Maximum sprites: 1 player + 1 exhaust + 1 enemy + 4 boss + 8 explosions + 8 sparks = 23
 *============================================================================*/
#define MAX_BATCH_SPRITES 64  /* All sprites + bullets in one batch */
static retro_sprite_batch_entry_t g_batch_entries[MAX_BATCH_SPRITES];
static retro_sprite_batch_t g_sprite_batch;

/**
 * Spawn a hit spark effect at the given world position.
 * Called when a bullet damages but doesn't destroy an enemy.
 */
static void spawn_hit_spark(int16_t world_x, int16_t world_y)
{
    uint8_t i;
    for (i = 0; i < MAX_HIT_SPARKS; i++) {
        if (!g_hit_sparks[i].active) {
            g_hit_sparks[i].active = 1;
            g_hit_sparks[i].x = world_x;
            g_hit_sparks[i].y = world_y;
            g_hit_sparks[i].timer = HIT_SPARK_DURATION;
            g_hit_sparks[i].was_visible = 0;
            return;
        }
    }
    /* No free slot - oldest spark will naturally expire */
}

/* Enemy bullet pool (separate from player bullets) */
static retro_projectile_pool_t g_enemy_bullet_pool;

/*============================================================================
 * MODE X INITIALIZATION (no page flipping)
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
    /* 1024 rows × 256 bytes = 64KB exactly - VGA wraps seamlessly */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, SCREEN_STRIDE / 2);  /* 256/2 = 128 */
}

static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

static void upload_palette(void)
{
    uint16_t i;
    outp(0x3C8, 0);
    for (i = 0; i < 768; i++) {
        outp(0x3C9, g_palette[i]);
    }
}

/*============================================================================
 * EXHAUST FLAME PALETTE CYCLING
 * Rotates colors 128-143 (exhaust flames) for animation effect
 *============================================================================*/
static void cycle_exhaust_palette(void)
{
    static uint8_t cycle_offset = 0;
    static uint8_t palette_tick = 0;
    uint8_t i;
    
    /* Set starting palette index to 128 (exhaust flames) */
    outp(0x3C8, 128);
    
    /* Write 16 colors with rotation */
    for (i = 0; i < 16; i++) {
        uint8_t src_idx = ((i + cycle_offset) % 16);
        uint16_t pal_offset = (128 + src_idx) * 3;
        outp(0x3C9, g_palette[pal_offset]);
        outp(0x3C9, g_palette[pal_offset + 1]);
        outp(0x3C9, g_palette[pal_offset + 2]);
    }
    
    /* Advance cycle BACKWARDS (every 3 frames for slower animation) */
    palette_tick++;
    if (palette_tick >= 3) {
        palette_tick = 0;
        cycle_offset = (cycle_offset + 15) % 16;  /* +15 = -1 mod 16 */
    }
}

/*============================================================================
 * BLUE EXHAUST PALETTE CYCLING (Reverse Thrust)
 * Rotates colors 144-159 (blue flames) for reverse thrust animation
 *============================================================================*/
static void cycle_blue_exhaust_palette(void)
{
    static uint8_t cycle_offset = 0;
    static uint8_t palette_tick = 0;
    uint8_t i;
    
    /* Set starting palette index to 144 (blue exhaust flames) */
    outp(0x3C8, 144);
    
    /* Write 16 colors with rotation */
    for (i = 0; i < 16; i++) {
        uint8_t src_idx = ((i + cycle_offset) % 16);
        uint16_t pal_offset = (144 + src_idx) * 3;
        outp(0x3C9, g_palette[pal_offset]);
        outp(0x3C9, g_palette[pal_offset + 1]);
        outp(0x3C9, g_palette[pal_offset + 2]);
    }
    
    /* Advance cycle BACKWARDS (every 2 frames for faster blue animation) */
    palette_tick++;
    if (palette_tick >= 2) {
        palette_tick = 0;
        cycle_offset = (cycle_offset + 15) % 16;  /* +15 = -1 mod 16 */
    }
}

/*============================================================================
 * SPRITE UPLOAD TO VRAM CACHE
 *============================================================================*/
static void upload_sprite(uint16_t cache_offset, const uint8_t *sprite_data)
{
    /* Enable only plane 0 for writing */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x01);
    
    /* Copy 320 bytes to VRAM */
    _fmemcpy(g_vram + cache_offset, sprite_data, 320);
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*============================================================================
 * MAP GENERATION - Simple checkerboard for debugging
 *============================================================================*/
static void generate_map(void)
{
    uint16_t x, y;
    uint16_t seed = 12345;  /* Simple PRNG seed */
    
    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            uint8_t tile;
            uint8_t rand_val;
            uint16_t zone = y / 10;  /* 10 rows per zone */
            uint16_t phase = y % 10;
            
            /* Simple pseudo-random number generator */
            seed = (seed * 25173 + 13849) & 0xFFFF;
            rand_val = (seed >> 8) & 0xFF;
            
            /* Base: mostly dark space with scattered stars */
            if (rand_val < 40) {
                /* Starfield variants */
                tile = T_SPACE_STARS1 + (rand_val % 3);
            } else if (rand_val < 50) {
                /* Dense stars or cluster */
                tile = (rand_val < 45) ? T_STAR_CLUSTER : T_SPACE_STARS3;
            } else if (rand_val < 55) {
                /* Star cluster instead of cosmic dust */
                tile = T_STAR_CLUSTER;
            } else if (rand_val < 58) {
                /* Nebula mix instead of distant galaxy */
                tile = T_NEBULA_MIX;
            } else {
                /* Deep dark space - most common */
                tile = T_SPACE_DARK;
            }
            
            /* Zone-based nebula overlays for visual variety */
            switch (zone % 8) {
                case 0:
                case 1:
                    /* Blue nebula zone */
                    if (phase >= 2 && phase <= 7) {
                        if (rand_val > 150 && rand_val < 220) {
                            tile = (rand_val & 1) ? T_NEBULA_BLUE1 : T_NEBULA_BLUE2;
                        }
                    }
                    break;
                case 2:
                    /* Transition zone */
                    if (phase >= 3 && phase <= 6) {
                        if (rand_val > 170 && rand_val < 230) {
                            tile = T_NEBULA_MIX;
                        }
                    }
                    break;
                case 3:
                case 4:
                    /* Purple nebula zone */
                    if (phase >= 1 && phase <= 8) {
                        if (rand_val > 140 && rand_val < 210) {
                            tile = (rand_val & 1) ? T_NEBULA_PURPLE1 : T_NEBULA_PURPLE2;
                        }
                    }
                    break;
                case 5:
                    /* Mixed nebula - transition */
                    if (rand_val > 160 && rand_val < 220) {
                        tile = T_NEBULA_MIX;
                    }
                    break;
                case 6:
                    /* Star cluster zone */
                    if (rand_val > 180) {
                        tile = T_STAR_CLUSTER;
                    } else if (rand_val > 100) {
                        tile = T_SPACE_STARS3;
                    }
                    break;
                case 7:
                    /* Dark void - minimal features */
                    if (rand_val < 20) {
                        tile = T_SPACE_STARS1;
                    } else {
                        tile = T_SPACE_DARK;
                    }
                    break;
            }
            
            g_map[y * MAP_WIDTH + x] = tile;
        }
    }
}

/*============================================================================
 * DIRECT VRAM TEST - Verify Mode X stride 256 is working
 * Draw colored bars directly to VRAM, one color per scanline group
 *============================================================================*/
static void test_direct_vram(void)
{
    uint16_t y, x;
    uint16_t row_offset;
    uint8_t color;
    
    /* Enable all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
    
    /* Draw 200 rows with colors based on row number */
    for (y = 0; y < 200; y++) {
        color = (y / 16) + 1;  /* Color 1-13 based on tile row */
        if (color > 4) color = ((color - 1) % 4) + 1;  /* Wrap to 1-4 */
        
        /* With stride 256, each row starts at y * 256 */
        row_offset = y * SCREEN_STRIDE;
        
        /* Fill 80 bytes (320 pixels / 4 planes) */
        for (x = 0; x < 80; x++) {
            g_vram[row_offset + x] = color;
        }
    }
}

/*============================================================================
 * MANUAL TILE DRAW - Test without using ASM blitter
 * Draw a 16x16 tile at given position using stride 256
 *============================================================================*/
static void draw_tile_manual(uint16_t tile_x, uint16_t tile_y, uint8_t color)
{
    uint16_t y;
    uint16_t base_offset;
    uint8_t x;
    
    /* Enable all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
    
    /* Calculate base VRAM offset */
    /* tile_x is in tiles (0-19), each tile is 4 bytes wide */
    /* tile_y is in tiles, each tile is 16 pixel rows, each row is SCREEN_STRIDE bytes */
    base_offset = (tile_y * 16 * SCREEN_STRIDE) + (tile_x * 4);
    
    /* Draw 16 rows */
    for (y = 0; y < 16; y++) {
        uint16_t row_addr = base_offset + (y * SCREEN_STRIDE);
        /* Draw 4 bytes (16 pixels / 4 planes) */
        for (x = 0; x < 4; x++) {
            g_vram[row_addr + x] = color;
        }
    }
}

/*============================================================================
 * TEST MANUAL TILES - Draw checkerboard without tilemap engine
 *============================================================================*/
static void test_manual_tiles(void)
{
    uint8_t tx, ty;
    uint8_t color;
    
    for (ty = 0; ty < 13; ty++) {  /* 13 tile rows visible (200/16 = 12.5) */
        for (tx = 0; tx < 20; tx++) {  /* 20 tile columns (320/16 = 20) */
            color = ((tx + ty) % 4) + 1;  /* Colors 1-4 */
            draw_tile_manual(tx, ty, color);
        }
    }
}

/*============================================================================
 * SPRITE VRAM CACHE - Managed by vram_assets
 * 
 * The vram_assets module calculates correct sizes and spacing automatically:
 * - Tiles: 256 bytes (no mask)
 * - Sprites: 288 bytes (pixels + mask)
 * - Mirrored sprites: 320 bytes (pixels + 2 masks)
 * - Scratch: 64 bytes per slot (16×16 background save)
 * 
 * Sprite sheets are defined below and loaded at init.
 * The actual VRAM addresses are retrieved via retro_vram_assets_get_offset().
 *============================================================================*/

/* Ship tilt state: -1=left, 0=center, 1=right */
static int8_t g_ship_tilt = 0;

/* Sprite sheet indices within each sheet */
#define SHIP_CENTER    0
#define SHIP_TILT      0  /* In mirrored sheet */
#define EXHAUST_FRAME1 0
#define EXHAUST_FRAME2 1
#define BULLET_NORMAL  0

/* Scratch slot handles (allocated at runtime) */
static uint16_t g_player_scratch;
static uint16_t g_exhaust_scratch;       /* Rear exhaust scratch */
static uint16_t g_front_exhaust_scratch; /* Front exhaust (reverse thrust) scratch */
static uint16_t g_bullet_scratch_base;   /* Base for 8 bullet slots */

/*============================================================================
 * SPRITE SHEET DEFINITIONS
 * These define what gets loaded into VRAM cache
 *============================================================================*/

/* Player ship - center sprite (not mirrored) */
static const vram_sheet_def_t g_sheet_player_center = {
    .name = "player_center",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = (const uint8_t *)g_sprite_player,
    .transparent = 0,
    .level_mask = 0xFF,  /* Always loaded */
    .assets = NULL
};

/* Player ship - tilt sprite (MIRRORED for left/right banking) */
static const vram_sheet_def_t g_sheet_player_tilt = {
    .name = "player_tilt",
    .type = VRAM_ASSET_SPRITE_MIRROR,  /* Pre-mirrored mask for flip */
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = (const uint8_t *)g_sprite_player_tilt,
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

/* Exhaust flames - 2 frames for animation */
static const vram_asset_def_t g_exhaust_assets[2] = {
    { .data = (const uint8_t *)g_sprite_exhaust1, .index = 0, .transparent = 0 },
    { .data = (const uint8_t *)g_sprite_exhaust2, .index = 1, .transparent = 0 }
};

static const vram_sheet_def_t g_sheet_exhaust = {
    .name = "exhaust",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 2,
    .data = NULL,  /* Use per-asset data pointers */
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = g_exhaust_assets
};

/* Front exhaust - reverse thrust (blue flame) */
static const vram_sheet_def_t g_sheet_front_exhaust = {
    .name = "front_exhaust",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = (const uint8_t *)g_sprite_front_exhaust,
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

/* Bullet - single sprite */
static const vram_sheet_def_t g_sheet_bullet = {
    .name = "bullet",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = (const uint8_t *)g_sprite_bullet,
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

/* Boss head sprite sheet */
static const vram_sheet_def_t g_sheet_boss_head = {
    .name = "boss_head",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = NULL,  /* Allocation only - we upload raw data manually */
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

/* Boss body sprite sheet */
static const vram_sheet_def_t g_sheet_boss_body = {
    .name = "boss_body",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = NULL,  /* Allocation only - we upload raw data manually */
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

/* Boss arm sprite sheet (NOT MIRRORED - we handle flip in blitter) */
static const vram_sheet_def_t g_sheet_boss_arm = {
    .name = "boss_arm",
    .type = VRAM_ASSET_SPRITE,  /* Regular sprite, flip handled at draw time */
    .size = VRAM_SIZE_16x16,
    .count = 1,
    .data = NULL,  /* Allocation only - we upload raw data manually */
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

/*============================================================================
 * SPRITE SHEET REGISTRY
 * 
 * All sprite sheets are listed here for automatic space calculation.
 * This prevents the manual SPRITE_COLS calculation errors that caused crashes.
 * The engine will calculate the required space and validate at startup.
 *============================================================================*/
static const vram_sheet_def_t *g_sprite_sheets[] = {
    &g_sheet_player_center,
    &g_sheet_player_tilt,
    &g_sheet_exhaust,
    &g_sheet_front_exhaust,
    &g_sheet_bullet,
    /* Boss sheets use allocation-only (data=NULL), still need space */
    &g_sheet_boss_head,
    &g_sheet_boss_body,
    &g_sheet_boss_arm,
    NULL  /* Sentinel */
};

/*============================================================================
 * MAIN - Full shmup demo with auto-scroll and player ship
 *============================================================================*/
int main(void)
{
    retro_modex_tilemap_config_t config;
    int16_t max_scroll_x, max_scroll_y;
    uint16_t i;
    int16_t player_x, player_y;  /* Screen-relative position */
    int16_t player_target_x;     /* World X for camera tracking (base-relative) */
    int16_t camera_base_x;
    uint8_t player_alive = 1;     /* Player death state */
    uint8_t player_respawn_timer = 0;  /* Invincibility after respawn */
    uint16_t frame_counter = 0;   /* For blinking effect */
    
    /* Sprite VRAM cache addresses (calculated from vram_assets) */
    uint16_t player_center_cache;
    uint16_t player_tilt_cache;
    uint16_t exhaust1_cache;
    uint16_t exhaust2_cache;
    uint16_t front_exhaust_cache;  /* Reverse thrust (blue flame) */
    uint16_t bullet_cache;
    
    /* Initialize keyboard */
    retro_keyboard_init();
    
    /* Initialize Mode X */
    modex_init();
    upload_palette();
    
    /* Initialize batch sprite renderer */
    retro_sprite_batch_init(&g_sprite_batch, g_batch_entries, 
                            MAX_BATCH_SPRITES, SCREEN_STRIDE);
    
    /*========================================================================
     * VRAM ASSET MANAGER INITIALIZATION
     * Automatically calculates correct sprite sizes and spacing.
     * This prevents the manual calculation errors that caused crashes!
     *========================================================================*/
    {
        uint16_t sprite_cols_needed;
        const vram_sheet_def_t *error_sheet;
        uint16_t required, available;
        vram_error_t err;
        
        retro_vram_assets_init(&g_assets, 
                               VRAM_MODE_STRIDED, 
                               SCREEN_STRIDE,
                               CACHE_START_COL, 
                               CACHE_END_COL);
        
        /* Calculate required sprite space from sheet definitions */
        sprite_cols_needed = retro_vram_sheets_total_space(g_sprite_sheets, VRAM_MODE_STRIDED);
        
        /* Add 10% margin for safety */
        sprite_cols_needed = (sprite_cols_needed * 11) / 10;
        
        retro_vram_assets_configure_regions(&g_assets,
                                             TILE_COLS,
                                             sprite_cols_needed,
                                             SCRATCH_COLS);
        
        /* Validate all sheets will fit - catch errors at startup! */
        err = retro_vram_assets_validate_sheets(&g_assets, g_sprite_sheets, 
                                                 &error_sheet, &required, &available);
        if (err != VRAM_OK) {
            printf("VRAM validation failed!\n");
            printf("Sheet '%s' overflows.\n", 
                   error_sheet ? error_sheet->name : "unknown");
            printf("Required: %u cols, Available: %u cols\n", required, available);
            return 1;
        }
    }
    
    /*========================================================================
     * LOAD SPRITE SHEETS INTO VRAM CACHE
     * The vram_assets module calculates addresses; we still use the
     * existing upload function for raw pixel → VGA format conversion.
     *========================================================================*/
    {
        int16_t offset;
        
        /* Load player center sprite (288 bytes = pixels + mask) */
        offset = retro_vram_assets_load_sheet(&g_assets, &g_sheet_player_center);
        if (offset < 0) {
            printf("Failed to load player center: %d\n", offset);
            return 1;
        }
        player_center_cache = retro_vram_assets_get_offset(&g_assets, &g_sheet_player_center, 0);
        modex_upload_sprite_16x16_strided(player_center_cache, g_sprite_player, 0, SCREEN_STRIDE);
        
        /* Load player tilt sprite (320 bytes = pixels + 2 masks for mirroring) */
        offset = retro_vram_assets_load_sheet(&g_assets, &g_sheet_player_tilt);
        if (offset < 0) {
            printf("Failed to load player tilt: %d\n", offset);
            return 1;
        }
        player_tilt_cache = retro_vram_assets_get_offset(&g_assets, &g_sheet_player_tilt, 0);
        modex_upload_sprite_16x16_strided(player_tilt_cache, g_sprite_player_tilt, 0, SCREEN_STRIDE);
        
        /* Load exhaust sprites (2 frames × 288 bytes each) */
        offset = retro_vram_assets_load_sheet(&g_assets, &g_sheet_exhaust);
        if (offset < 0) {
            printf("Failed to load exhaust: %d\n", offset);
            return 1;
        }
        exhaust1_cache = retro_vram_assets_get_offset(&g_assets, &g_sheet_exhaust, 0);
        exhaust2_cache = retro_vram_assets_get_offset(&g_assets, &g_sheet_exhaust, 1);
        modex_upload_sprite_16x16_strided(exhaust1_cache, g_sprite_exhaust1, 0, SCREEN_STRIDE);
        modex_upload_sprite_16x16_strided(exhaust2_cache, g_sprite_exhaust2, 0, SCREEN_STRIDE);
        
        /* Load front exhaust sprite (reverse thrust - blue flame) */
        offset = retro_vram_assets_load_sheet(&g_assets, &g_sheet_front_exhaust);
        if (offset < 0) {
            printf("Failed to load front exhaust: %d\\n", offset);
            return 1;
        }
        front_exhaust_cache = retro_vram_assets_get_offset(&g_assets, &g_sheet_front_exhaust, 0);
        modex_upload_sprite_16x16_strided(front_exhaust_cache, g_sprite_front_exhaust, 0, SCREEN_STRIDE);
        
        /* Load bullet sprite (288 bytes) */
        offset = retro_vram_assets_load_sheet(&g_assets, &g_sheet_bullet);
        if (offset < 0) {
            printf("Failed to load bullet: %d\\n", offset);
            return 1;
        }
        bullet_cache = retro_vram_assets_get_offset(&g_assets, &g_sheet_bullet, 0);
        modex_upload_sprite_16x16_strided(bullet_cache, g_sprite_bullet, 0, SCREEN_STRIDE);
        
        /* BOSS SPRITES - store in unused tile cache rows (row 32+)
         * Sprite region (cols 136-255) is full with player/exhaust/bullet sprites.
         * Tile cache region (cols 96-135) has 40 columns and rows 16+ are unused.
         * Row 16-31 used for scratch, so we use rows 32+ for boss sprites.
         * Each 16x16 sprite needs 20 bytes horizontal, so 2 sprites fit per row.
         */
        #define BOSS_SPRITE_BASE  (TILE_CACHE + 32 * SCREEN_STRIDE)  /* Row 32 of tile cache */
        g_boss_head_cache = BOSS_SPRITE_BASE;                    /* Row 32, col 96 */
        modex_upload_sprite_16x16_strided(g_boss_head_cache, g_sprite_boss_head, 0, SCREEN_STRIDE);
        
        g_boss_body_cache = BOSS_SPRITE_BASE + 20;               /* Row 32, col 116 */
        modex_upload_sprite_16x16_strided(g_boss_body_cache, g_sprite_boss_body, 0, SCREEN_STRIDE);
        
        /* Second row for arm sprite (row 48 = 32 + 16 rows for sprite height) */
        g_boss_arm_cache = BOSS_SPRITE_BASE + 16 * SCREEN_STRIDE; /* Row 48, col 96 */
        modex_upload_sprite_16x16_strided(g_boss_arm_cache, g_sprite_boss_arm, 0, SCREEN_STRIDE);
        
        /* ENEMY SPRITES - row 64+ (after boss sprites which use rows 32-63) */
        #define ENEMY_SPRITE_BASE  (TILE_CACHE + 64 * SCREEN_STRIDE)
        g_enemy_cache = ENEMY_SPRITE_BASE;
        modex_upload_sprite_16x16_strided(g_enemy_cache, g_sprite_enemy, 0, SCREEN_STRIDE);
        
        g_enemy_bullet_cache = ENEMY_SPRITE_BASE + 20;  /* Next to enemy sprite */
        modex_upload_sprite_16x16_strided(g_enemy_bullet_cache, g_sprite_enemy_bullet, 0, SCREEN_STRIDE);
        
        /* EXPLOSION ANIMATION FRAMES - row 80+ */
        #define EXPLOSION_SPRITE_BASE  (TILE_CACHE + 80 * SCREEN_STRIDE)
        {
            uint8_t f;
            for (f = 0; f < 4; f++) {
                g_explosion_cache[f] = EXPLOSION_SPRITE_BASE + f * 20;
                modex_upload_sprite_16x16_strided(g_explosion_cache[f], g_sprite_explosion[f], 0, SCREEN_STRIDE);
            }
        }
        
        /* HIT SPARK - reuse explosion frame 0 for now (could add dedicated smaller sprite) */
        g_hit_spark_cache = g_explosion_cache[0];
    }
    
    /*========================================================================
     * ALLOCATE SCRATCH SLOTS FOR BACKGROUND SAVING
     * Using manual allocation in tile cache rows 16+ since the sprite region
     * doesn't have room for 10 scratch slots (4 bytes each × 10 = 40 bytes).
     * Tile cache (cols 96-135) rows 16-255 are unused and perfect for this.
     *========================================================================*/
    g_player_scratch = SCRATCH_BASE;                              /* Slot 0 */
    g_exhaust_scratch = SCRATCH_BASE + SCRATCH_SPACING;           /* Slot 1 - rear exhaust */
    g_front_exhaust_scratch = SCRATCH_BASE + 2 * SCRATCH_SPACING; /* Slot 2 - front exhaust */
    g_bullet_scratch_base = SCRATCH_BASE + 3 * SCRATCH_SPACING;   /* Slots 3-10 - bullets */
    /* Bullet pool uses scratch_base + i * scratch_spacing internally */
    
    /* Boss scratch slots (4 parts: head, body, left arm, right arm) */
    g_boss_scratch[0] = SCRATCH_BASE + 11 * SCRATCH_SPACING;  /* Slot 11 - head */
    g_boss_scratch[1] = SCRATCH_BASE + 12 * SCRATCH_SPACING;  /* Slot 12 - body */
    g_boss_scratch[2] = SCRATCH_BASE + 13 * SCRATCH_SPACING;  /* Slot 13 - left arm */
    g_boss_scratch[3] = SCRATCH_BASE + 14 * SCRATCH_SPACING;  /* Slot 14 - right arm */
    
    /* Initialize bullet pool with strided mode for vertical scroll architecture */
    {
        retro_projectile_pool_config_t bullet_config;
        bullet_config.capacity = MAX_BULLETS;
        bullet_config.scratch_base = g_bullet_scratch_base;
        bullet_config.sprite_cache = bullet_cache;
        bullet_config.sprite_stride = 20;           /* Strided storage spacing between types */
        bullet_config.screen_stride = SCREEN_STRIDE;
        bullet_config.sprite_width = 16;
        bullet_config.sprite_height = 16;
        bullet_config.despawn_margin = 32;
        bullet_config.strided_mode = 1;             /* Enable strided blitters */
        bullet_config.src_stride = SCREEN_STRIDE;   /* Sprite rows stored at stride intervals */
        retro_projectile_pool_init(&g_bullet_pool, &bullet_config);
    }
    
    /* Enemy scratch slots (after boss, slot 15) - FIXED: was 14, conflicted with boss arm */
    g_enemy_scratch_base = SCRATCH_BASE + 15 * SCRATCH_SPACING;
    
    /* Initialize enemy system - simple single enemy for testing */
    g_enemy.state = ENEMY_STATE_INACTIVE;
    g_enemy.scratch_addr = g_enemy_scratch_base;
    g_enemy.was_visible = 0;
    g_enemy.visible = 0;
    g_enemy.triggered = 0;  /* Explicit init - spawn trigger not yet fired */
    
    /* Initialize enemy path (one-shot, deactivates when complete) */
    retro_path_init(&g_enemy_path, g_enemy_path_keyframes, 
                    NUM_ENEMY_PATH_KEYFRAMES, RETRO_PATH_ONCE);
    
    /* Initialize enemy bullet pool (slots 22-29 for 8 bullets) - REVERTED */
    {
        retro_projectile_pool_config_t enemy_bullet_config;
        enemy_bullet_config.capacity = MAX_BULLETS;
        enemy_bullet_config.scratch_base = SCRATCH_BASE + 22 * SCRATCH_SPACING;
        enemy_bullet_config.sprite_cache = g_enemy_bullet_cache;
        enemy_bullet_config.sprite_stride = 20;
        enemy_bullet_config.screen_stride = SCREEN_STRIDE;
        enemy_bullet_config.sprite_width = 16;
        enemy_bullet_config.sprite_height = 16;
        enemy_bullet_config.despawn_margin = 32;
        enemy_bullet_config.strided_mode = 1;
        enemy_bullet_config.src_stride = SCREEN_STRIDE;
        retro_projectile_pool_init(&g_enemy_bullet_pool, &enemy_bullet_config);
    }
    
    /* Initialize explosion system (slots 30-37 for 8 explosions) */
    g_explosion_scratch_base = SCRATCH_BASE + 30 * SCRATCH_SPACING;
    {
        uint8_t i;
        for (i = 0; i < MAX_EXPLOSIONS; i++) {
            g_explosions[i].active = 0;
            g_explosions[i].scratch_addr = g_explosion_scratch_base + i * SCRATCH_SPACING;
        }
    }
    
    /* Initialize hit spark system (slots 38-45 for 8 sparks) */
    g_hit_spark_scratch_base = SCRATCH_BASE + 38 * SCRATCH_SPACING;
    {
        uint8_t i;
        for (i = 0; i < MAX_HIT_SPARKS; i++) {
            g_hit_sparks[i].active = 0;
            g_hit_sparks[i].scratch_addr = g_hit_spark_scratch_base + i * SCRATCH_SPACING;
        }
    }
    
    /* Generate space map */
    generate_map();
    
    /* Configure tilemap for VERTICAL scroll mode */
    config.map_width = MAP_WIDTH;
    config.map_height = MAP_HEIGHT;
    config.tile_size = TILE_SIZE;
    config.screen_width = SCREEN_WIDTH;
    config.screen_height = SCREEN_HEIGHT;
    config.screen_stride = SCREEN_STRIDE;
    config.tile_cache_addr = TILE_CACHE;
    config.tile_stride = TILE_STRIDE_B;
    config.buffer_tiles_x = TILES_X;
    config.primary_bytes = SCREEN_STRIDE;  /* Set >= stride to DISABLE mirroring for vertical mode */
    config.buffer_pixel_rows = BUFFER_PIXEL_ROWS;  /* Enable circular buffer */
    config.map_data = g_map;
    
    /* Initialize tilemap */
    retro_modex_tilemap_init(&g_tilemap, &config);
    retro_modex_tilemap_get_max_scroll(&g_tilemap, &max_scroll_x, &max_scroll_y);
    
    /* Upload tiles to VRAM cache */
    for (i = 0; i < NUM_TILES; i++) {
        retro_modex_tilemap_upload_tile(&g_tilemap, i, tiles[i]);
    }
    
    /*========================================================================
     * CAMERA SETUP - SHMUP mode with centered starting positions
     *========================================================================*/
    
    /* Initialize camera */
    retro_camera_init(&g_camera, SCREEN_WIDTH, SCREEN_HEIGHT);
    retro_camera_set_bounds(&g_camera, 0, 0, 
                            max_scroll_x + SCREEN_WIDTH, 
                            max_scroll_y + SCREEN_HEIGHT);
    
    /* Configure SHMUP mode: vertical auto-scroll with horizontal follow */
    retro_camera_set_mode(&g_camera, CAMERA_MODE_SHMUP);
    retro_camera_set_shmup(&g_camera,
                           -SCROLL_SPEED,   /* Negative = scroll upward */
                           16,              /* Horizontal slack (pixels) */
                           0,               /* No vertical slack */
                           2,               /* Follow speed (1=slow, 16=fast) */
                           1);              /* 1 = vertical scroll mode */
    
    /* Calculate centered starting positions using engine helper.
     * This ensures equal scroll room in both directions. */
    {
        int16_t cam_start_x, cam_start_y;
        int16_t player_start_x, player_start_y;
        
        retro_camera_calc_shmup_start(&g_camera, 
                                      max_scroll_x, max_scroll_y,
                                      16, 16,  /* Sprite size */
                                      &cam_start_x, &cam_start_y,
                                      &player_start_x, &player_start_y);
        
        /* Apply camera position */
        retro_camera_set_position(&g_camera, cam_start_x, cam_start_y);
        
        /* Apply player position - snap to 4-pixel alignment for aligned blitter */
        player_x = player_start_x & ~3;  /* Round down to multiple of 4 */
        player_y = player_start_y;
    }
    
    /* Set up camera target tracking.
     * Use a fixed base X to avoid feedback between camera motion and target.
     * Offset of +8 (half sprite width) makes camera track sprite CENTER. */
    camera_base_x = g_camera.x;
    player_target_x = player_x + camera_base_x;
    retro_camera_set_target(&g_camera, &player_target_x, NULL);
    retro_camera_set_offset(&g_camera, 8, 0);
    
    /* Initialize viewport for coordinate conversion */
    retro_viewport_init(&g_viewport, g_camera.x, g_camera.y, SCREEN_WIDTH, SCREEN_HEIGHT);
    
    /* Initialize player composite actor (body + exhausts as single entity)
     * Uses WORLD coordinates internally - composite_update converts to screen */
    retro_composite_init(&g_player, &g_player_def, NULL);
    retro_composite_set_stride(&g_player, SCREEN_STRIDE);
    
    /* Set up player part VRAM caches (body uses 2 frames: center and tilt) */
    retro_composite_set_part_cache(&g_player, PLAYER_PART_BODY, 
                                    player_center_cache, g_player_scratch);
    retro_composite_set_part_cache(&g_player, PLAYER_PART_REAR_EXHAUST,
                                    exhaust1_cache, g_exhaust_scratch);
    retro_composite_set_part_cache(&g_player, PLAYER_PART_FRONT_EXHAUST,
                                    front_exhaust_cache, g_front_exhaust_scratch);
    
    /* Store tilt sprite cache for manual frame switching (composite uses base + frame * spacing) */
    /* For body: frame 0 = center, frame 1 = tilt (we'll set frame manually) */
    
    /* Set initial player position in WORLD coordinates
     * world = screen + camera */
    retro_composite_set_position(&g_player, 
                                  player_x + g_camera.x + 8,  /* +8 for origin offset */
                                  player_y + g_camera.y + 8);
    
    /* Start with rear exhaust enabled (idle/forward thrust) */
    retro_composite_set_part_enabled(&g_player, PLAYER_PART_REAR_EXHAUST, 1);
    retro_composite_set_part_enabled(&g_player, PLAYER_PART_FRONT_EXHAUST, 0);
    
    /* Initialize boss composite actor (inactive until triggered) */
    retro_composite_init(&g_boss, &g_boss_def, NULL);
    
    /* Set up boss part VRAM caches and scratch buffers.
     * Part 0: head, Part 1: body, Part 2: left arm, Part 3: right arm (mirrored) */
    retro_composite_set_part_cache(&g_boss, 0, g_boss_head_cache, g_boss_scratch[0]);
    retro_composite_set_part_cache(&g_boss, 1, g_boss_body_cache, g_boss_scratch[1]);
    retro_composite_set_part_cache(&g_boss, 2, g_boss_arm_cache, g_boss_scratch[2]);
    retro_composite_set_part_cache(&g_boss, 3, g_boss_arm_cache, g_boss_scratch[3]);  /* Same sprite, mirrored */
    
    /* Set screen stride for boss rendering */
    retro_composite_set_stride(&g_boss, SCREEN_STRIDE);
    
    /* Boss starts off-screen, will be activated when player reaches trigger */
    g_boss_active = 0;
    g_boss_health = 100;

    /* Draw initial tiles */
    {
        int32_t scroll_x_fp;
        int32_t scroll_y_fp;
        retro_camera_get_shmup_scroll_fixed(&g_camera, &scroll_x_fp, &scroll_y_fp);
        retro_modex_tilemap_set_scroll_fixed(&g_tilemap, scroll_x_fp, scroll_y_fp);
    }
    retro_modex_tilemap_draw_initial(&g_tilemap);
    retro_modex_tilemap_apply_scroll(&g_tilemap);
    
    /*========================================================================
     * MAIN GAME LOOP - Auto-scroll upward with player ship
     *========================================================================*/
    while (g_running) {
        
        /* Poll keyboard */
        retro_keyboard_update();
        
        if (retro_key_down(KEY_ESC)) {
            g_running = 0;
            break;
        }
        
        /*--------------------------------------------------------------------
         * PLAYER INPUT - Move ship with arrow keys
         * Uses composite actor for unified position management
         * Skip input when player is dead
         *--------------------------------------------------------------------*/
        if (player_alive) {
            int16_t dx = 0, dy = 0;
            int8_t move_dir_x = 0, move_dir_y = 0;
            int16_t new_x, new_y;
            /* Bounds: player_x is top-left of 16x16 sprite, keep fully on screen */
            int16_t min_x = 0, max_x = (SCREEN_WIDTH - 16) & ~3;  /* 0 to 304, 4-pixel aligned */
            int16_t min_y = 0, max_y = SCREEN_HEIGHT - 16;
            
            if (retro_key_down(KEY_LEFT) || retro_key_down(KEY_A)) { dx = -PLAYER_SPEED; move_dir_x = -1; }
            else if (retro_key_down(KEY_RIGHT) || retro_key_down(KEY_D)) { dx = PLAYER_SPEED; move_dir_x = 1; }
            
            if (retro_key_down(KEY_UP) || retro_key_down(KEY_W)) { dy = -PLAYER_SPEED; move_dir_y = -1; }
            if (retro_key_down(KEY_DOWN) || retro_key_down(KEY_S)) { dy += PLAYER_SPEED; move_dir_y = 1; }
            
            /* Calculate new position with clamping */
            new_x = player_x + dx;
            new_y = player_y + dy;
            if (new_x < min_x) new_x = min_x;
            if (new_x > max_x) new_x = max_x;
            if (new_y < min_y) new_y = min_y;
            if (new_y > max_y) new_y = max_y;
            
            /* Update position */
            player_x = new_x;
            player_y = new_y;
            
            /* Update composite actor position in WORLD coords
             * The composite_update converts to screen by subtracting viewport position
             * So: world = screen + camera */
            retro_composite_set_position(&g_player, 
                                          player_x + g_camera.x + 8,  /* +8 for origin offset */
                                          player_y + g_camera.y + 8);
            
            /* Set ship tilt based on horizontal movement direction
             * NOTE: Tilt/center sprites are stored at different VRAM addresses,
             * so we switch the sprite_cache address rather than using frames. */
            g_ship_tilt = move_dir_x;
            if (move_dir_x != 0) {
                /* Tilting - switch to tilt sprite, flip based on direction.
                 * Set mirror cache to same address - the mirror blitter handles
                 * pixel reordering automatically (reads columns right-to-left). */
                retro_composite_set_part_cache(&g_player, PLAYER_PART_BODY, 
                                                player_tilt_cache, g_player_scratch);
                retro_composite_set_part_mirror(&g_player, PLAYER_PART_BODY,
                                                 player_tilt_cache);
                retro_composite_set_flip(&g_player, move_dir_x < 0 ? 1 : 0, 0);
            } else {
                /* Level flight - switch to center sprite (no mirror needed) */
                retro_composite_set_part_cache(&g_player, PLAYER_PART_BODY,
                                                player_center_cache, g_player_scratch);
                retro_composite_set_part_mirror(&g_player, PLAYER_PART_BODY, 0);
                retro_composite_set_flip(&g_player, 0, 0);
            }
            
            /* Track vertical thrust direction for exhaust effects:
             * -1 = moving up (show rear exhaust)
             *  0 = idle (show rear exhaust)
             * +1 = moving down (show front/reverse exhaust) */
            g_thrust_dir = move_dir_y;
            
            /* Enable/disable exhaust parts based on thrust direction */
            retro_composite_set_part_enabled(&g_player, PLAYER_PART_REAR_EXHAUST, 
                                              g_thrust_dir <= 0);  /* Forward/idle */
            retro_composite_set_part_enabled(&g_player, PLAYER_PART_FRONT_EXHAUST,
                                              g_thrust_dir > 0);   /* Reverse thrust */
            
            /* Update target X for camera tracking (base-relative) */
            player_target_x = player_x + camera_base_x;
            
            /*----------------------------------------------------------------
             * FIRE BULLETS - Space bar or Z key
             * Dual plasma bolts fire upward from ship nose
             *----------------------------------------------------------------*/
            if (g_fire_cooldown > 0) {
                g_fire_cooldown--;
            }
            if ((retro_key_down(KEY_SPACE) || retro_key_down(KEY_Z)) && g_fire_cooldown == 0) {
                /* Calculate bullet spawn position in WORLD coordinates.
                 * player_x/y are SCREEN coordinates (0 to SCREEN_WIDTH/HEIGHT).
                 * Projectile pool uses WORLD coords: world = screen + camera.
                 * 
                 * Ship nose prongs at pixels 5-6 (left) and 9-10 (right).
                 * Bullet sprite visual center at pixels 6-7 (adjusted in sprite data).
                 * Fire from left and right wing guns symmetrically.
                 */
                int16_t bullet_world_y = (player_y - 8) + g_camera.y;  /* Above ship */
                int16_t bullet_world_x_left = player_x + g_camera.x;   /* Left gun */
                int16_t bullet_world_x_right = (player_x + 4) + g_camera.x;  /* Right gun */
                
                /* Fire dual plasma bolts (upward = negative Y velocity in world space) */
                retro_projectile_fire(&g_bullet_pool, bullet_world_x_left, bullet_world_y, 0, -BULLET_SPEED, 0);
                retro_projectile_fire(&g_bullet_pool, bullet_world_x_right, bullet_world_y, 0, -BULLET_SPEED, 0);
                
                g_fire_cooldown = FIRE_COOLDOWN;
            }
        }
        
        /*--------------------------------------------------------------------
         * UPDATE CAMERA - Auto-scroll + sway handled by camera system
         *--------------------------------------------------------------------*/
        retro_camera_update(&g_camera);

        /*--------------------------------------------------------------------
         * BOSS TRIGGER AND UPDATE
         *--------------------------------------------------------------------*/
        if (!g_boss_active && !g_boss_killed && g_camera.y < BOSS_TRIGGER_Y) {
            /* Activate boss when player reaches near top of map */
            g_boss_active = 1;
            g_boss_health = 100;
            g_boss_local_x = 0;  /* Reset position */
            g_boss_dir = 2;
            /* Position boss in world coords - centered at top of screen */
            retro_composite_set_position(&g_boss, 
                                          g_camera.x + SCREEN_WIDTH/2 - 24,  /* Center boss (48px wide) */
                                          g_camera.y + 40);                   /* 40 pixels from top */
        }
        
        if (g_boss_active) {
            /* Simple boss movement - horizontal oscillation */
            g_boss_local_x += g_boss_dir;
            if (g_boss_local_x > 60 || g_boss_local_x < -60) {
                g_boss_dir = -g_boss_dir;
            }
            
            /* Update boss position in world coords */
            retro_composite_set_position(&g_boss,
                                          g_camera.x + SCREEN_WIDTH/2 - 24 + g_boss_local_x,
                                          g_camera.y + 40);
            
            /* Flash when damaged (would be triggered by bullet collision) */
            if (g_boss_flash_timer > 0) {
                g_boss_flash_timer--;
            }
        }

        /*--------------------------------------------------------------------
         * UPDATE BULLETS - Move and despawn off-screen projectiles
         *--------------------------------------------------------------------*/
        retro_projectile_pool_update(&g_bullet_pool, g_camera.x, g_camera.y);
        
        /*--------------------------------------------------------------------
         * BULLET-BOSS COLLISION DETECTION
         *--------------------------------------------------------------------*/
        if (g_boss_active) {
            retro_aabb_t boss_box, bullet_box;
            uint8_t i;
            
            /* Boss hitbox in world coordinates */
            boss_box.x = g_boss.world_x - g_boss_def.origin_x;
            boss_box.y = g_boss.world_y - g_boss_def.origin_y;
            boss_box.width = g_boss_def.bounding_width;
            boss_box.height = g_boss_def.bounding_height;
            
            /* Check each active bullet */
            for (i = 0; i < g_bullet_pool.capacity; i++) {
                retro_projectile_t *bullet = &g_bullet_pool.projectiles[i];
                if (!bullet->active) continue;
                
                /* Bullet hitbox (centered, 8x8) */
                bullet_box.x = bullet->x + 4;
                bullet_box.y = bullet->y + 4;
                bullet_box.width = 8;
                bullet_box.height = 8;
                
                if (retro_aabb_intersects(&bullet_box, &boss_box)) {
                    g_boss_health -= BOSS_BULLET_DAMAGE;
                    g_boss_flash_timer = 3;
                    
                    bullet->active = 0;
                    g_bullet_pool.active_count--;
                    
                    if (g_boss_health <= 0) {
                        g_boss_active = 0;
                        g_boss_killed = 1;
                    }
                }
            }
        }
        
        /*--------------------------------------------------------------------
         * ENEMY SPAWNING AND UPDATE - World Coordinate Model
         * 
         * TRIGGER-BASED SPAWNING:
         * - Enemy has trigger_world_y in level data
         * - When camera.y <= trigger_world_y, enemy spawns
         * - Enemy spawns at spawn_world_x/y (slightly above trigger for entry)
         * - Path gives movement DELTAS from spawn point
         * 
         * This matches classic shmup behavior where enemies appear as
         * the player scrolls through the level.
         *--------------------------------------------------------------------*/
        if (!g_boss_active) {
            /* Check spawn trigger: camera scrolls UP (Y decreases).
             * Spawn when camera.y reaches or passes trigger point. */
            if (g_enemy.state == ENEMY_STATE_INACTIVE && !g_enemy.triggered) {
                if (g_camera.y <= g_enemy_spawn_def.trigger_world_y) {
                    /* Only spawn if old sprite cleaned up */
                    if (!g_enemy.was_visible) {
                        g_enemy.state = ENEMY_STATE_ACTIVE;
                        g_enemy.health = 10;
                        g_enemy.fire_timer = 60;
                        g_enemy.triggered = 1;  /* Don't re-trigger until reset */
                        
                        /* Use spawn position from level data */
                        g_enemy.spawn_world_x = g_enemy_spawn_def.spawn_world_x;
                        g_enemy.spawn_world_y = g_enemy_spawn_def.spawn_world_y;
                        
                        retro_path_reset(&g_enemy_path);
                    }
                }
            }
            
            /* Update active enemy */
            if (g_enemy.state == ENEMY_STATE_ACTIVE) {
                int16_t path_delta_x, path_delta_y;
                int16_t bullet_x, bullet_y;
                int16_t target_x, target_y;
                
                /* Check if path finished first - before getting position.
                 * Path time 360 is the end of our path. */
                if (g_enemy_path.state == RETRO_PATH_FINISHED || 
                    g_enemy_path.current_time >= 360) {
                    g_enemy.state = ENEMY_STATE_INACTIVE;
                    g_enemy.visible = 0;      /* DEBUG: Force invisible */
                    g_enemy.was_visible = 0;  /* DEBUG: Force no restore */
                    goto enemy_update_done;
                }
                
                /* Get path delta (path gives offset from spawn point) */
                retro_path_get_position(&g_enemy_path, &path_delta_x, &path_delta_y);
                
                /* Compute world position = spawn + path_delta */
                g_enemy.world_x = g_enemy.spawn_world_x + path_delta_x;
                g_enemy.world_y = g_enemy.spawn_world_y + path_delta_y;
                
                /*------------------------------------------------------------
                 * VIEWPORT CULLING (World Coordinates) - Single Source of Truth
                 * 
                 * viewport_is_visible() determines if entity is drawable.
                 * If true, screen coords are GUARANTEED to be valid (non-negative).
                 * This prevents VRAM wraparound bugs in circular scroll buffer.
                 *------------------------------------------------------------*/
                g_enemy.visible = viewport_is_visible(g_enemy.world_x, g_enemy.world_y,
                                                      g_camera.x, g_camera.y, 16, 16);
                
                /* Check if enemy has left the extended margin - deactivate.
                 * Use 32px margin so enemy fully exits before deactivating. */
                if (!viewport_is_within_margin(g_enemy.world_x, g_enemy.world_y,
                                               g_camera.x, g_camera.y, 16, 16, 32)) {
                    g_enemy.state = ENEMY_STATE_INACTIVE;
                    g_enemy.visible = 0;      /* DEBUG: Force invisible */
                    g_enemy.was_visible = 0;  /* DEBUG: Force no restore */
                    goto enemy_update_done;
                }
                
                /* Fire at player when VISIBLE (viewport culling says so) */
                if (g_enemy.fire_timer > 0) {
                    g_enemy.fire_timer--;
                } else if (g_enemy.visible && player_alive) {
                    /* Fire aimed bullet using bullet pattern system */
                    bullet_x = g_enemy.world_x + 8;   /* Center of 16px sprite */
                    bullet_y = g_enemy.world_y + 8;
                    target_x = player_x + g_camera.x + 8;
                    target_y = player_y + g_camera.y + 8;
                    
                    retro_pattern_fire_aimed(&g_enemy_bullet_pool,
                                             bullet_x, bullet_y,
                                             target_x, target_y,
                                             ENEMY_BULLET_SPEED, 0);
                    g_enemy.fire_timer = ENEMY_FIRE_RATE;
                }
                
                /* Advance path for next frame (AFTER using this frame's position) */
                retro_path_update(&g_enemy_path);
            }
            enemy_update_done: ;  /* Label for early exit when deactivated */
        }
        
        /* Update enemy bullets */
        retro_projectile_pool_update(&g_enemy_bullet_pool, g_camera.x, g_camera.y);
        
        /*--------------------------------------------------------------------
         * UPDATE EXPLOSIONS - Animation timing
         *--------------------------------------------------------------------*/
        {
            uint8_t i;
            for (i = 0; i < MAX_EXPLOSIONS; i++) {
                explosion_t *exp = &g_explosions[i];
                if (!exp->active) continue;
                
                /* Advance animation frame */
                exp->frame_timer--;
                if (exp->frame_timer == 0) {
                    exp->frame++;
                    if (exp->frame >= 4) {
                        /* Animation complete */
                        exp->active = 0;
                    } else {
                        exp->frame_timer = 4;  /* 4 frames per animation frame */
                    }
                }
            }
        }
        
        /*--------------------------------------------------------------------
         * UPDATE HIT SPARKS - Simple timer countdown
         *--------------------------------------------------------------------*/
        {
            uint8_t i;
            for (i = 0; i < MAX_HIT_SPARKS; i++) {
                hit_spark_t *spark = &g_hit_sparks[i];
                if (!spark->active) continue;
                
                spark->timer--;
                if (spark->timer == 0) {
                    spark->active = 0;
                }
            }
        }
        
        /*--------------------------------------------------------------------
         * BULLET-ENEMY COLLISION DETECTION
         *--------------------------------------------------------------------*/
        if (g_enemy.state == ENEMY_STATE_ACTIVE) {
            retro_aabb_t enemy_box, bullet_box;
            uint8_t i;
            
            /* Enemy hitbox */
            enemy_box.x = g_enemy.world_x;
            enemy_box.y = g_enemy.world_y;
            enemy_box.width = 16;
            enemy_box.height = 16;
            
            for (i = 0; i < g_bullet_pool.capacity; i++) {
                retro_projectile_t *bullet = &g_bullet_pool.projectiles[i];
                if (!bullet->active) continue;
                
                /* Bullet hitbox (centered, 8x8) */
                bullet_box.x = bullet->x + 4;
                bullet_box.y = bullet->y + 4;
                bullet_box.width = 8;
                bullet_box.height = 8;
                
                if (retro_aabb_intersects(&bullet_box, &enemy_box)) {
                    g_debug_flash = 4;
                    spawn_hit_spark(bullet->x, bullet->y);
                    
                    g_enemy.health--;
                    bullet->active = 0;
                    g_bullet_pool.active_count--;
                    
                    if (g_enemy.health == 0) {
                        uint8_t k;
                        for (k = 0; k < MAX_EXPLOSIONS; k++) {
                            if (!g_explosions[k].active) {
                                g_explosions[k].active = 1;
                                g_explosions[k].x = g_enemy.world_x;
                                g_explosions[k].y = g_enemy.world_y;
                                g_explosions[k].frame = 0;
                                g_explosions[k].frame_timer = 4;
                                g_explosions[k].was_visible = 0;
                                break;
                            }
                        }
                        g_enemy.state = ENEMY_STATE_INACTIVE;
                    }
                    break;
                }
            }
        }
        
        /*--------------------------------------------------------------------
         * ENEMY BULLET-PLAYER COLLISION DETECTION
         *--------------------------------------------------------------------*/
        if (player_alive && player_respawn_timer == 0) {
            retro_aabb_t player_box, bullet_box;
            uint8_t i;
            
            player_box.x = player_x + g_camera.x;
            player_box.y = player_y + g_camera.y;
            player_box.width = 16;
            player_box.height = 16;
            
            for (i = 0; i < g_enemy_bullet_pool.capacity; i++) {
                retro_projectile_t *bullet = &g_enemy_bullet_pool.projectiles[i];
                if (!bullet->active) continue;
                
                /* Bullet hitbox */
                bullet_box.x = bullet->x + 4;
                bullet_box.y = bullet->y + 4;
                bullet_box.width = 8;
                bullet_box.height = 8;
                
                if (retro_aabb_intersects(&bullet_box, &player_box)) {
                    uint8_t k;
                    
                    /* Spawn explosion at player position */
                    for (k = 0; k < MAX_EXPLOSIONS; k++) {
                        if (!g_explosions[k].active) {
                            g_explosions[k].active = 1;
                            g_explosions[k].x = player_box.x;
                            g_explosions[k].y = player_box.y;
                            g_explosions[k].frame = 0;
                            g_explosions[k].frame_timer = 4;
                            g_explosions[k].was_visible = 0;
                            break;
                        }
                    }
                    
                    bullet->active = 0;
                    g_enemy_bullet_pool.active_count--;
                    
                    player_alive = 0;
                    player_respawn_timer = 120;
                    break;
                }
            }
        }
        
        /* Handle player respawn and invincibility */
        if (!player_alive) {
            if (player_respawn_timer > 0) {
                player_respawn_timer--;
                if (player_respawn_timer == 0) {
                    /* Respawn player at center bottom */
                    player_alive = 1;
                    player_x = SCREEN_WIDTH / 2 - 8;
                    player_y = SCREEN_HEIGHT - 40;
                    player_respawn_timer = 60;  /* Brief invincibility */
                }
            }
        } else if (player_respawn_timer > 0) {
            /* Count down invincibility timer after respawn */
            player_respawn_timer--;
        }
        
        /*--------------------------------------------------------------------
         * UPDATE PLAYER COMPOSITE AND TILEMAP SCROLL
         * Composite actor handles all parts (body, exhausts) automatically
         * Player position is in WORLD coords: world = screen + camera
         *--------------------------------------------------------------------*/
        retro_composite_set_position(&g_player, 
                                      player_x + g_camera.x + 8,
                                      player_y + g_camera.y + 8);
        
        retro_viewport_set_position(&g_viewport, g_camera.x, g_camera.y);
        {
            int32_t scroll_x_fp;
            int32_t scroll_y_fp;
            retro_camera_get_shmup_scroll_fixed(&g_camera, &scroll_x_fp, &scroll_y_fp);
            retro_modex_tilemap_set_scroll_fixed(&g_tilemap, scroll_x_fp, scroll_y_fp);
        }
        
        /*--------------------------------------------------------------------
         * UPDATE PLAYER VISIBILITY AND VRAM ADDRESSES
         * Composite update handles all parts automatically
         *--------------------------------------------------------------------*/
        (void)retro_composite_update(&g_player, &g_viewport, &g_tilemap);
        
        /* Update boss VRAM addresses (must happen BEFORE rendering phase) */
        if (g_boss_active) {
            retro_composite_update(&g_boss, &g_viewport, &g_tilemap);
        }
        
        /*--------------------------------------------------------------------
         * WAIT FOR VBLANK - Critical for tear-free scrolling
         *--------------------------------------------------------------------*/
        retro_vga_wait_vsync();
        
        /*--------------------------------------------------------------------
         * DEBUG: Flash background on collision hit
         *--------------------------------------------------------------------*/
        if (g_debug_flash > 0) {
            /* Set color 0 to bright red */
            outp(0x3C8, 0);
            outp(0x3C9, 63);  /* R */
            outp(0x3C9, 0);   /* G */
            outp(0x3C9, 0);   /* B */
            g_debug_flash--;
        } else {
            /* Restore color 0 to black */
            outp(0x3C8, 0);
            outp(0x3C9, 0);   /* R */
            outp(0x3C9, 0);   /* G */
            outp(0x3C9, 0);   /* B */
        }
        
        /*--------------------------------------------------------------------
         * EXHAUST PALETTE CYCLING (during VBLANK for glitch-free)
         * Red/yellow for rear exhaust, blue for front/reverse exhaust
         *--------------------------------------------------------------------*/
        cycle_exhaust_palette();
        if (g_thrust_dir > 0) {
            /* Only cycle blue when actually in reverse */
            cycle_blue_exhaust_palette();
        }
        
        /*--------------------------------------------------------------------
         * APPLY HARDWARE SCROLL (during VBLANK!)
         *--------------------------------------------------------------------*/
        retro_modex_tilemap_apply_scroll(&g_tilemap);
        
        /*--------------------------------------------------------------------
         * STREAM NEW TILES FIRST
         * This draws tiles off-screen. Do this BEFORE sprite ops so
         * background save captures fresh tile data.
         * Composite actor handles tile-change redraw internally.
         *--------------------------------------------------------------------*/
        retro_modex_tilemap_stream_tiles(&g_tilemap);
        
        /*--------------------------------------------------------------------
         * SPRITE RENDERING - Using Batch Renderer
         * 
         * The batch renderer handles 3-phase processing automatically:
         * 1. Restore all old backgrounds
         * 2. Save all new backgrounds  
         * 3. Draw all sprites (optimized per-plane)
         * 
         * We just add sprites to the batch and execute once.
         * 
         * NOTE: Player composite uses its own restore/render for simplicity.
         * All sprites use the batch renderer for optimal VGA register usage.
         *--------------------------------------------------------------------*/
        {
            uint8_t draw_player = player_alive && 
                                 (player_respawn_timer == 0 || (frame_counter & 4));
            
            /* Start fresh batch each frame */
            retro_sprite_batch_clear(&g_sprite_batch);
            
            /*----------------------------------------------------------------
             * PLAYER COMPOSITE - Add to batch for optimized 3-phase rendering
             * The batch renderer does: restore ALL, save ALL, draw ALL
             * This prevents artifacts from fast movement.
             *----------------------------------------------------------------*/
            if (draw_player) {
                /* Add all player parts to batch */
                retro_composite_add_to_batch(&g_player, &g_sprite_batch);
            } else {
                /* Player dead/respawning - add restore-only entries for visible parts */
                uint8_t i;
                for (i = 0; i < g_player.def->part_count; i++) {
                    retro_part_instance_t *part = &g_player.parts[i];
                    if (part->runtime_flags & PART_RT_BG_SAVED) {
                        retro_sprite_batch_add(&g_sprite_batch,
                            part->prev_vram_addr, 0, part->scratch_addr, 0, BATCH_RESTORE);
                        part->runtime_flags &= ~PART_RT_BG_SAVED;
                    }
                }
            }
            
            /*----------------------------------------------------------------
             * Add BOSS to batch (4 parts at fixed positions)
             *----------------------------------------------------------------*/
            if (g_boss_active) {
                uint16_t base_y = 40;
                uint16_t base_x = 35;
                uint16_t head_vram = base_y * SCREEN_STRIDE + base_x + 4;
                uint16_t body_vram = (base_y + 16) * SCREEN_STRIDE + base_x + 4;
                uint16_t left_arm_vram = (base_y + 12) * SCREEN_STRIDE + base_x;
                uint16_t right_arm_vram = (base_y + 12) * SCREEN_STRIDE + base_x + 8;
                
                /* Boss parts always need full update while active */
                retro_sprite_batch_add(&g_sprite_batch,
                    head_vram, head_vram, g_boss_scratch[0], g_boss_head_cache, BATCH_MOVE);
                retro_sprite_batch_add(&g_sprite_batch,
                    body_vram, body_vram, g_boss_scratch[1], g_boss_body_cache, BATCH_MOVE);
                retro_sprite_batch_add(&g_sprite_batch,
                    left_arm_vram, left_arm_vram, g_boss_scratch[2], g_boss_arm_cache, BATCH_MOVE);
                retro_sprite_batch_add(&g_sprite_batch,
                    right_arm_vram, right_arm_vram, g_boss_scratch[3], g_boss_arm_cache, BATCH_MOVE);
            }
            
            /*----------------------------------------------------------------
             * Add ENEMY to batch
             * 
             * g_enemy.visible was set by viewport_is_visible() during update.
             * If visible=1, screen coords are GUARANTEED valid.
             * VRAM address MUST use tilemap's circular buffer calculation!
             *----------------------------------------------------------------*/
            if (g_enemy.state == ENEMY_STATE_ACTIVE && g_enemy.visible) {
                int16_t screen_x = g_enemy.world_x - g_camera.x;
                int16_t screen_y = g_enemy.world_y - g_camera.y;
                uint8_t x_offset;
                uint16_t enemy_new_vram;
                uint8_t enemy_flags = BATCH_SAVE | BATCH_DRAW;
                
                /* Use tilemap's VRAM calculation - handles circular buffer! */
                enemy_new_vram = retro_modex_tilemap_calc_sprite_vram_screen(
                    &g_tilemap, screen_x, screen_y, &x_offset);
                
                if (g_enemy.was_visible) {
                    enemy_flags |= BATCH_RESTORE;
                }
                
                retro_sprite_batch_add(&g_sprite_batch,
                    g_enemy.vram_addr, enemy_new_vram, g_enemy.scratch_addr,
                    g_enemy_cache, enemy_flags);
                
                g_enemy.vram_addr = enemy_new_vram;
                g_enemy.was_visible = 1;
            } else {
                /* Not active or not visible - restore background if needed.
                 * Tile streaming will overwrite old position, but restore
                 * helps prevent brief artifacts. */
                if (g_enemy.was_visible) {
                    retro_sprite_batch_add(&g_sprite_batch,
                        g_enemy.vram_addr, 0, g_enemy.scratch_addr, 0, BATCH_RESTORE);
                    g_enemy.was_visible = 0;
                }
            }
            
            /*----------------------------------------------------------------
             * Add EXPLOSIONS to batch
             *----------------------------------------------------------------*/
            {
                uint8_t ei;
                for (ei = 0; ei < MAX_EXPLOSIONS; ei++) {
                    explosion_t *exp = &g_explosions[ei];
                    
                    if (exp->active) {
                        int16_t screen_x = exp->x - g_camera.x;
                        int16_t screen_y = exp->y - g_camera.y;
                        
                        if (screen_x >= -16 && screen_x < SCREEN_WIDTH &&
                            screen_y >= -16 && screen_y < SCREEN_HEIGHT) {
                            uint8_t x_off;
                            uint16_t exp_new_vram = retro_modex_tilemap_calc_sprite_vram_screen(
                                &g_tilemap, screen_x, screen_y, &x_off);
                            uint8_t exp_flags = BATCH_SAVE | BATCH_DRAW;
                            
                            if (exp->was_visible) {
                                exp_flags |= BATCH_RESTORE;
                            }
                            
                            retro_sprite_batch_add(&g_sprite_batch,
                                exp->vram_addr, exp_new_vram, exp->scratch_addr,
                                g_explosion_cache[exp->frame], exp_flags);
                            
                            exp->vram_addr = exp_new_vram;
                            exp->was_visible = 1;
                        } else {
                            if (exp->was_visible) {
                                retro_sprite_batch_add(&g_sprite_batch,
                                    exp->vram_addr, 0, exp->scratch_addr, 0, BATCH_RESTORE);
                            }
                            exp->was_visible = 0;
                        }
                    } else if (exp->was_visible) {
                        retro_sprite_batch_add(&g_sprite_batch,
                            exp->vram_addr, 0, exp->scratch_addr, 0, BATCH_RESTORE);
                        exp->was_visible = 0;
                    }
                }
            }
            
            /*----------------------------------------------------------------
             * Add HIT SPARKS to batch
             *----------------------------------------------------------------*/
            {
                uint8_t si;
                for (si = 0; si < MAX_HIT_SPARKS; si++) {
                    hit_spark_t *spark = &g_hit_sparks[si];
                    
                    if (spark->active) {
                        int16_t screen_x = spark->x - g_camera.x;
                        int16_t screen_y = spark->y - g_camera.y;
                        
                        if (screen_x >= -16 && screen_x < SCREEN_WIDTH &&
                            screen_y >= -16 && screen_y < SCREEN_HEIGHT) {
                            uint8_t x_off;
                            uint16_t spark_new_vram = retro_modex_tilemap_calc_sprite_vram_screen(
                                &g_tilemap, screen_x, screen_y, &x_off);
                            uint8_t spark_flags = BATCH_SAVE | BATCH_DRAW;
                            
                            if (spark->was_visible) {
                                spark_flags |= BATCH_RESTORE;
                            }
                            
                            retro_sprite_batch_add(&g_sprite_batch,
                                spark->vram_addr, spark_new_vram, spark->scratch_addr,
                                g_hit_spark_cache, spark_flags);
                            
                            spark->vram_addr = spark_new_vram;
                            spark->was_visible = 1;
                        } else {
                            if (spark->was_visible) {
                                retro_sprite_batch_add(&g_sprite_batch,
                                    spark->vram_addr, 0, spark->scratch_addr, 0, BATCH_RESTORE);
                            }
                            spark->was_visible = 0;
                        }
                    } else if (spark->was_visible) {
                        retro_sprite_batch_add(&g_sprite_batch,
                            spark->vram_addr, 0, spark->scratch_addr, 0, BATCH_RESTORE);
                        spark->was_visible = 0;
                    }
                }
            }
            
            /*----------------------------------------------------------------
             * Add BULLETS to batch (last = drawn on top)
             * All sprites share one batch for single WM1/WM0 cycle.
             *----------------------------------------------------------------*/
            retro_projectile_pool_add_to_batch(&g_bullet_pool, &g_sprite_batch,
                                                &g_tilemap, g_camera.x, g_camera.y);
            retro_projectile_pool_add_to_batch(&g_enemy_bullet_pool, &g_sprite_batch,
                                                &g_tilemap, g_camera.x, g_camera.y);
            
            /*----------------------------------------------------------------
             * EXECUTE BATCH - Single pass: restore ALL, save ALL, draw ALL
             * This minimizes VGA register switches to the absolute minimum.
             * NOTE: Player composite renders separately (before batch execute).
             *----------------------------------------------------------------*/
            retro_sprite_batch_execute(&g_sprite_batch);
            
            /* Commit projectile visibility state */
            retro_projectile_pool_commit(&g_bullet_pool);
            retro_projectile_pool_commit(&g_enemy_bullet_pool);
        }
        
        /*--------------------------------------------------------------------
         * COMMIT FRAME STATE
         *--------------------------------------------------------------------*/
        retro_composite_commit(&g_player);  /* Player composite handles all parts */
        
        /* Commit enemy visibility state */
        {
            uint8_t ei;
            for (ei = 0; ei < MAX_ENEMIES; ei++) {
                /* was_visible already updated during save phase */
            }
        }
        
        if (g_boss_active) {
            retro_composite_commit(&g_boss);
        }
        retro_modex_tilemap_commit_frame(&g_tilemap);
        
        /* Increment frame counter for effects */
        frame_counter++;
    }
    
    /* Cleanup */
    retro_keyboard_shutdown();
    modex_shutdown();
    
    /* Debug: show player composite state */
    printf("DEBUG: Player visible_count=%d, state=%d\n", 
           g_player.visible_count, g_player.state);
    printf("DEBUG: Part0 flags=0x%02X vram=0x%04X cache=0x%04X\n",
           g_player.parts[0].runtime_flags,
           g_player.parts[0].vram_addr,
           g_player.parts[0].sprite_cache);
    printf("DEBUG: Part1 flags=0x%02X vram=0x%04X cache=0x%04X\n",
           g_player.parts[1].runtime_flags,
           g_player.parts[1].vram_addr,
           g_player.parts[1].sprite_cache);
    
    printf("SHMUP Demo 2 - Vertical Scroller with Plasma Bullets\n");
    printf("Controls: Arrows/WASD=move, Space/Z=fire, ESC=exit\n");
    printf("Features: Ship tilt animation (mirrored), dual plasma bolts\n");
    printf("Stride: %d, Map: %dx%d tiles\n", SCREEN_STRIDE, MAP_WIDTH, MAP_HEIGHT);
    
    return 0;
}
