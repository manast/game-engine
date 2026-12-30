/*
 * demo_1942.c - WWII Pacific Theater Vertical Shooter (Engine Demo)
 *
 * Demonstrates the full Retro Game Engine feature set:
 *
 *  - Page-flip dual-page rendering          (retro_pageflip)
 *  - Bounded VRAM tile cache                 (vram_cache)
 *  - Vertical scroll tilemap + streaming     (modex_tilemap)
 *  - Camera system in shmup mode             (camera)
 *  - Composite actor system + anim states    (composite_actor)
 *  - Spawn manager with path-based waves     (spawn + path)
 *  - Projectile pools (player + enemy)       (projectile)
 *  - Bullet pattern system (aimed spread)    (bullet_pattern)
 *  - Shmup collision detection + callbacks   (shmup_collide)
 *  - Batch sprite renderer (4 VGA switches)  (sprite_batch)
 *  - Palette system                          (palette)
 *  - Direct keyboard input via INT 9h        (keyboard)
 *  - Viewport culling                        (viewport)
 *
 * All assets (tiles, sprites, palette) are procedurally generated.
 * Self-contained single-file demo - no external files required.
 *
 * Controls:
 *   Arrow keys - Move plane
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
#include "retro/splitscreen.h"
#include "retro/font.h"
#include "retro/mod_player.h"
#include "retro/level.h"
#include "retro/powerup.h"

/*============================================================================
 * WIDE STRIDE DUAL-PAGE CONSTANTS
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    256
#define TILE_SIZE        16
#define BUFFER_ROWS      256
#define HUD_HEIGHT       32
#define GAME_HEIGHT      (SCREEN_HEIGHT - HUD_HEIGHT)

/* VRAM dual-page layout (same architecture as shmup_pageflip):
 * Per scanline:
 *   [HUD/cache: 0-79] [Page A: 80-167] [Page B: 168-255]
 * Each page = 88 bytes = 352 pixels = 22 tiles
 * Cache = 80 bytes per row
 * 256 rows x 256 stride = 64KB exactly (natural wrap) */
#define PAGE_A_COL       80
#define PAGE_B_COL       168
#define PAGE_WIDTH       88
#define CACHE_START_COL  0
#define CACHE_END_COL    80

/* Tilemap */
#define MAP_WIDTH        22
#define MAP_HEIGHT       256
#define TILES_X          22

/* Tile indices */
#define TILE_OCEAN       0
#define TILE_OCEAN_WAVE  1
#define TILE_SAND        2
#define TILE_GRASS       3
#define TILE_JUNGLE      4
#define TILE_RUNWAY      5
#define TILE_SHORE_N     6
#define TILE_SHORE_S     7
#define TILE_SHORE_E     8
#define TILE_SHORE_W     9
#define TILE_CORNER_NW   10
#define TILE_CORNER_NE   11
#define TILE_CORNER_SW   12
#define TILE_CORNER_SE   13
#define NUM_TILES        14

/* Game parameters */
#define PLAYER_SPEED     4
#define MAX_ENEMIES      8
#define MAX_BULLETS      12
#define MAX_ENEMY_BULLETS 12
#define BULLET_SPEED     -6
#define FIRE_COOLDOWN    8
#define ENEMY_BULLET_SPEED 2
#define ENEMY_FIRE_RATE  90
#define SCROLL_SPEED_FP  0x0080   /* 0.5 px/frame (8.8 fixed) */
#define PLAYER_LIVES_INITIAL 3
#define PLAYER_RESPAWN_FRAMES 90
#define PLAYER_INVULN_FRAMES 60
#define SCORE_FIGHTER 250UL
#define SCORE_BOSS 10000UL
#define SFX_FIRE 0
#define SFX_EXPLOSION 1
#define SCORE_SWARM_SHIP 100UL
#define SCORE_FORMATION 1000UL
#define SCORE_POWERUP 500UL

#define SWARM_SHIP_COUNT    8
#define SWARM_STAGGER       6
#define SWARM_TRIGGER_Y     3904
#define SWARM_ROUTE_FRAMES  211
#define SWARM_BASE_X        176

#define POWERUP_WEAPON      1
#define DEMO_POWERUP_SLOTS  1

#define HUD_BLACK       64
#define HUD_BG          65
#define HUD_PANEL       66
#define HUD_EDGE_DARK   67
#define HUD_EDGE        68
#define HUD_EDGE_LIGHT  69
#define HUD_CYAN_DARK   70
#define HUD_CYAN        71
#define HUD_CYAN_LIGHT  72
#define HUD_AMBER_DARK  73
#define HUD_AMBER       74
#define HUD_AMBER_LIGHT 75
#define HUD_RED         76
#define HUD_MUTED       77
#define HUD_GREEN       78
#define HUD_WHITE       79

/* Enemy composite actor animation */
#define PLAYER_PARTS         4
#define PLAYER_FRAMES        2
#define PLAYER_FRAME_LEVEL       0
#define PLAYER_FRAME_BANK_RIGHT  1
#define PLAYER_FRAME_BANK_LEFT   PLAYER_FRAMES
#define ENEMY_PARTS          4
#define ENEMY_ALIVE_FRAMES   2
#define EXPLODE_FRAMES       4
#define EXPLODE_ANIM_SPEED   3
#define TOTAL_ENEMY_FRAMES   (ENEMY_ALIVE_FRAMES + EXPLODE_FRAMES)
#define BOSS_PARTS           8
#define BOSS_ALIVE_FRAMES    2
#define BOSS_EXPLODE_SPEED   6
#define TOTAL_BOSS_FRAMES    (BOSS_ALIVE_FRAMES + EXPLODE_FRAMES)
#define BOSS_HEALTH_MAX      32

/* Composite actor state indices */
#define CSTATE_ALIVE      0
#define CSTATE_EXPLODING  1
#define CSTATE_DEAD       2

/* Batch capacity */
#define BATCH_VRAM_CAPACITY  4
#define RAM_SPRITE_STATE_COUNT \
    (PLAYER_PARTS + MAX_ENEMIES * ENEMY_PARTS + \
    BOSS_PARTS + MAX_BULLETS + MAX_ENEMY_BULLETS + \
    SWARM_SHIP_COUNT + DEMO_POWERUP_SLOTS)
#define BATCH_RAM_CAPACITY   (RAM_SPRITE_STATE_COUNT + 16)

/*============================================================================
 * ENEMY COMPOSITE ACTOR DEFINITION
 *
 * Each enemy is a 32x32 sprite managed as a 4-part composite actor.
 * Animation states:
 *   CSTATE_ALIVE (0)     - Normal flight, single frame
 *   CSTATE_EXPLODING (1) - 4-frame explosion, plays once, auto => DEAD
 *   CSTATE_DEAD (2)      - Ready for deactivation
 *============================================================================*/

/* Four 16x16 parts form one animated 32x32 aircraft. */
static const retro_part_def_t g_enemy_parts[] = {
    { .offset_x = 0, .offset_y = 0, .size = VRAM_SIZE_16x16,
      .frame_count = TOTAL_ENEMY_FRAMES,
      .anim_speed = 0,
      .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE,
      .z_order = 0 },
        { .offset_x = 16, .offset_y = 0, .size = VRAM_SIZE_16x16,
            .frame_count = TOTAL_ENEMY_FRAMES,
            .anim_speed = 0,
            .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE,
            .z_order = 0 },
        { .offset_x = 0, .offset_y = 16, .size = VRAM_SIZE_16x16,
            .frame_count = TOTAL_ENEMY_FRAMES,
            .anim_speed = 0,
            .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE,
            .z_order = 1 },
        { .offset_x = 16, .offset_y = 16, .size = VRAM_SIZE_16x16,
            .frame_count = TOTAL_ENEMY_FRAMES,
            .anim_speed = 0,
            .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | PART_FLAG_RAM_SPRITE,
            .z_order = 1 },
};

static const retro_composite_def_t g_enemy_def = {
    .name = "enemy_plane",
    .parts = g_enemy_parts,
    .part_count = ENEMY_PARTS,
    .bounding_width = 32,
    .bounding_height = 32,
    .origin_x = 0,
    .origin_y = 0
};

/* ALIVE state: frame 0, looping (single frame stays still) */
static const retro_part_anim_t g_enemy_alive_anims[] = {
    { .start_frame = 0, .frame_count = ENEMY_ALIVE_FRAMES,
            .speed = 3, .flags = PART_FLAG_ANIM_LOOP },
        { .start_frame = 0, .frame_count = ENEMY_ALIVE_FRAMES,
            .speed = 3, .flags = PART_FLAG_ANIM_LOOP },
        { .start_frame = 0, .frame_count = ENEMY_ALIVE_FRAMES,
            .speed = 3, .flags = PART_FLAG_ANIM_LOOP },
        { .start_frame = 0, .frame_count = ENEMY_ALIVE_FRAMES,
            .speed = 3, .flags = PART_FLAG_ANIM_LOOP },
};

/* EXPLODING state: frames 1-4, plays once then auto-transitions */
static const retro_part_anim_t g_enemy_explode_anims[] = {
    { .start_frame = ENEMY_ALIVE_FRAMES, .frame_count = EXPLODE_FRAMES,
      .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
        { .start_frame = ENEMY_ALIVE_FRAMES, .frame_count = EXPLODE_FRAMES,
            .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
        { .start_frame = ENEMY_ALIVE_FRAMES, .frame_count = EXPLODE_FRAMES,
            .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
        { .start_frame = ENEMY_ALIVE_FRAMES, .frame_count = EXPLODE_FRAMES,
            .speed = EXPLODE_ANIM_SPEED, .flags = 0 },
};

/* DEAD state: no frames, sentinel */
static const retro_part_anim_t g_enemy_dead_anims[] = {
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 },
};

static const retro_anim_state_def_t g_enemy_states[] = {
    { .name = "alive",     .part_anims = g_enemy_alive_anims,
      .duration = 0,
      .next_state = CSTATE_ALIVE, .flags = 0 },
    { .name = "exploding", .part_anims = g_enemy_explode_anims,
      .duration = EXPLODE_FRAMES * EXPLODE_ANIM_SPEED,
      .next_state = CSTATE_DEAD, .flags = 0 },
    { .name = "dead",      .part_anims = g_enemy_dead_anims,
      .duration = 0,
      .next_state = CSTATE_DEAD, .flags = 0 },
};

static const retro_anim_set_t g_enemy_anims = {
    .states = g_enemy_states,
    .state_count = 3,
    .default_state = CSTATE_ALIVE
};

#define BOSS_PART_DEF(x, y, z) \
    { .offset_x = (x), .offset_y = (y), .size = VRAM_SIZE_16x16, \
      .frame_count = TOTAL_BOSS_FRAMES, .anim_speed = 0, \
      .flags = PART_FLAG_ANIM_LOOP | PART_FLAG_COLOR0 | \
               PART_FLAG_RAM_SPRITE, .z_order = (z) }

static const retro_part_def_t g_boss_parts[BOSS_PARTS] = {
    BOSS_PART_DEF( 0,  0, 0), BOSS_PART_DEF(16,  0, 0),
    BOSS_PART_DEF(32,  0, 0), BOSS_PART_DEF(48,  0, 0),
    BOSS_PART_DEF( 0, 16, 1), BOSS_PART_DEF(16, 16, 1),
    BOSS_PART_DEF(32, 16, 1), BOSS_PART_DEF(48, 16, 1),
};
#undef BOSS_PART_DEF

static const retro_composite_def_t g_boss_def = {
    .name = "G4M Betty",
    .parts = g_boss_parts,
    .part_count = BOSS_PARTS,
    .bounding_width = 64,
    .bounding_height = 32,
    .origin_x = 32,
    .origin_y = 16
};

#define BOSS_ALIVE_ANIM \
    { .start_frame = 0, .frame_count = BOSS_ALIVE_FRAMES, \
      .speed = 4, .flags = PART_FLAG_ANIM_LOOP }
#define BOSS_EXPLODE_ANIM \
    { .start_frame = BOSS_ALIVE_FRAMES, .frame_count = EXPLODE_FRAMES, \
      .speed = BOSS_EXPLODE_SPEED, .flags = 0 }
#define BOSS_DEAD_ANIM \
    { .start_frame = 0, .frame_count = 0, .speed = 0, .flags = 0 }

static const retro_part_anim_t g_boss_alive_anims[BOSS_PARTS] = {
    BOSS_ALIVE_ANIM, BOSS_ALIVE_ANIM, BOSS_ALIVE_ANIM, BOSS_ALIVE_ANIM,
    BOSS_ALIVE_ANIM, BOSS_ALIVE_ANIM, BOSS_ALIVE_ANIM, BOSS_ALIVE_ANIM,
};
static const retro_part_anim_t g_boss_explode_anims[BOSS_PARTS] = {
    BOSS_EXPLODE_ANIM, BOSS_EXPLODE_ANIM,
    BOSS_EXPLODE_ANIM, BOSS_EXPLODE_ANIM,
    BOSS_EXPLODE_ANIM, BOSS_EXPLODE_ANIM,
    BOSS_EXPLODE_ANIM, BOSS_EXPLODE_ANIM,
};
static const retro_part_anim_t g_boss_dead_anims[BOSS_PARTS] = {
    BOSS_DEAD_ANIM, BOSS_DEAD_ANIM, BOSS_DEAD_ANIM, BOSS_DEAD_ANIM,
    BOSS_DEAD_ANIM, BOSS_DEAD_ANIM, BOSS_DEAD_ANIM, BOSS_DEAD_ANIM,
};

#undef BOSS_ALIVE_ANIM
#undef BOSS_EXPLODE_ANIM
#undef BOSS_DEAD_ANIM

static const retro_anim_state_def_t g_boss_states[] = {
    { .name = "alive", .part_anims = g_boss_alive_anims,
      .duration = 0, .next_state = CSTATE_ALIVE, .flags = 0 },
    { .name = "exploding", .part_anims = g_boss_explode_anims,
      .duration = EXPLODE_FRAMES * BOSS_EXPLODE_SPEED,
      .next_state = CSTATE_DEAD, .flags = 0 },
    { .name = "dead", .part_anims = g_boss_dead_anims,
      .duration = 0, .next_state = CSTATE_DEAD, .flags = 0 },
};

static const retro_anim_set_t g_boss_anims = {
    .states = g_boss_states,
    .state_count = 3,
    .default_state = CSTATE_ALIVE
};

/*============================================================================
 * PALETTE - gameplay banks plus a dedicated 16-color HUD bank
 *============================================================================*/
static const uint8_t g_palette_data[] = {
    /* Tile colors 0-15 */
     0, 0, 0,      /*  0: Transparent black */
     1, 3,16,      /*  1: Deep ocean */
     3, 7,24,      /*  2: Ocean blue (base) */
     5,12,32,      /*  3: Medium ocean */
     8,18,40,      /*  4: Light ocean */
    16,30,48,      /*  5: Shallow water */
    48,52,56,      /*  6: Foam white */
    36,28,14,      /*  7: Sand dark */
    46,38,20,      /*  8: Sand medium */
    52,44,26,      /*  9: Sand bright */
     6,22, 6,      /* 10: Grass dark */
    12,34,10,      /* 11: Grass medium */
    18,42,14,      /* 12: Grass light */
     3,14, 3,      /* 13: Jungle dark */
    24,22,18,      /* 14: Rock gray */
    36,36,36,      /* 15: Runway gray */
    /* Player plane 16-23 */
        8,12, 5,      /* 16: Olive shadow / wing */
        22,30,11,      /* 17: Olive drab body */
        36,43,18,      /* 18: Sunlit olive */
        54,57,50,      /* 19: Insignia white / bare metal */
        12,29,38,      /* 20: Canopy blue */
        4,12,39,      /* 21: USAAF insignia blue */
        42,44,42,      /* 22: Propeller blur */
        4, 6, 3,      /* 23: Dark outline */
    /* Ocean shimmer 24-27: one traveling highlight, base sea stays fixed */
     3,10,26,      /* 24: Crest shadow */
     4,13,31,      /* 25: Crest rise */
    10,24,42,      /* 26: Sun glint */
     4,13,31,      /* 27: Crest fall */
    /* 28-31: unused */
     0, 0, 0,   0, 0, 0,   0, 0, 0,   0, 0, 0,
    /* Enemy plane 32-38 */
    18,18,22,      /* 32: Body dark */
    28,28,32,      /* 33: Body medium (main) */
    38,38,42,      /* 34: Body light */
    14,14,18,      /* 35: Wing dark */
    48,14, 6,      /* 36: Red detail */
    40,42,44,      /* 37: Cockpit glass */
     8, 8,12,      /* 38: Dark outline */
    /* Swarm scout ships 39-47 */
     4, 7,10,      /* 39: Outline */
     3,22,28,      /* 40: Teal shadow */
     8,40,48,      /* 41: Teal body */
    32,58,62,      /* 42: Metal highlight */
    58,10, 5,      /* 43: Red marking */
    63,46,10,      /* 44: Propeller flash */
     0, 0, 0,   0, 0, 0,   0, 0, 0,
    /* Bullets 48-52 */
    63,63,48,      /* 48: Bullet core (bright yellow-white) */
    63,56,24,      /* 49: Bullet glow */
    48,36, 8,      /* 50: Bullet trail */
    52, 8, 4,      /* 51: Enemy bullet core (red) */
    40, 6, 2,      /* 52: Enemy bullet rim */
    /* Power-up badge 53-55 */
     2,24,10,      /* 53: Green shadow */
     8,52,22,      /* 54: Green energy */
    48,63,34,      /* 55: Green highlight */
    /* Explosion/fire 56-63 */
    63,63,63,      /* 56: White flash */
    63,56,24,      /* 57: Yellow */
    63,44, 0,      /* 58: Orange */
    63,32, 0,      /* 59: Orange-red */
    56,16, 0,      /* 60: Deep orange */
    48, 8, 0,      /* 61: Red-orange */
    40, 0, 0,      /* 62: Red */
    24, 0, 0,      /* 63: Dark red */
    /* HUD 64-79 */
     0, 2, 3,       /* 64: Black blue */
     2, 7,10,       /* 65: Display glass */
     5,12,15,       /* 66: Panel */
     8,15,18,       /* 67: Dark edge */
    15,25,28,       /* 68: Edge */
    27,40,42,       /* 69: Edge highlight */
     0,18,22,       /* 70: Dark cyan */
     0,42,49,       /* 71: Cyan */
    30,61,63,       /* 72: Cyan highlight */
    26,12, 2,       /* 73: Dark amber */
    55,28, 4,       /* 74: Amber */
    63,50,18,       /* 75: Amber highlight */
    57, 8, 5,       /* 76: Alert red */
    28,34,35,       /* 77: Muted text */
    15,52,24,       /* 78: Ready green */
    63,63,63,       /* 79: White */
    /* Player jet 80-95: dedicated 16-color palette */
     1, 2, 4,       /* 80: Silhouette outline */
     3, 5, 9,       /* 81: Deep blue shadow */
     6, 9,14,       /* 82: Wing shadow */
    10,14,20,       /* 83: Fuselage blue-gray */
    15,20,27,       /* 84: Upper-surface blue-gray */
    22,28,35,       /* 85: Steel panel */
    31,38,45,       /* 86: Edge highlight */
     2, 5, 9,       /* 87: Canopy black-blue */
     5,13,20,       /* 88: Canopy blue */
    18,31,40,       /* 89: Canopy glint */
     5, 7,10,       /* 90: Missile shadow */
    24,28,30,       /* 91: Missile body */
    52,10, 5,       /* 92: Warning marking */
    12,14,16,       /* 93: Exhaust metal */
    45,50,54,       /* 94: Missile/highlight tip */
    62,63,59,       /* 95: Specular glint */
};

/*============================================================================
 * TILE GENERATION - Procedural tiles built at init time
 *============================================================================*/
static uint8_t g_tile_data[NUM_TILES][16][16];
static uint16_t g_tile_cache[NUM_TILES];

static void build_tile_ocean(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++)
            tile[y][x] = 2;

    /* Small swells stay away from tile edges, so arbitrary neighbors join. */
    for (x = 2; x <= 6; x++) tile[4][x] = 3;
    for (x = 4; x <= 8; x++) tile[5][x] = 3;
    for (x = 10; x <= 13; x++) tile[11][x] = 1;
    for (x = 8; x <= 11; x++) tile[12][x] = 3;
}

static void build_tile_ocean_wave(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++)
            tile[y][x] = 2;

    for (x = 3; x <= 12; x++) tile[7][x] = 3;
    for (x = 5; x <= 10; x++) tile[8][x] = 1;

    /* Only these sparse pixels animate through the four-color DAC cycle. */
    tile[6][6] = 24;
    tile[6][7] = 25;
    tile[6][8] = 26;
    tile[6][9] = 27;
    tile[5][8] = 25;
    tile[5][9] = 26;

    tile[13][2] = 24;
    tile[13][3] = 25;
    tile[13][4] = 26;
    tile[13][5] = 27;
}

static void build_tile_sand(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            uint8_t h = (uint8_t)((x * 5 + y * 9) & 0xFF);
            tile[y][x] = (h < 128) ? 8 : 9;
        }
}

static void build_tile_grass(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            uint8_t h = (uint8_t)((x * 11 + y * 7 + 23) & 0xFF);
            if (h < 100)      tile[y][x] = 10;
            else if (h < 200) tile[y][x] = 11;
            else              tile[y][x] = 12;
        }
}

static void build_tile_jungle(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            uint8_t h = (uint8_t)((x * 13 + y * 3 + 47) & 0xFF);
            if (h < 120)      tile[y][x] = 13;
            else if (h < 200) tile[y][x] = 10;
            else              tile[y][x] = 11;
        }
}

static void build_tile_runway(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            if (x == 7 || x == 8)
                tile[y][x] = ((y / 4) & 1) ? 15 : 6;
            else
                tile[y][x] = 15;
        }
}

static void build_tile_shore_n(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            if (y < 5)       tile[y][x] = 2;
            else if (y < 7)  tile[y][x] = 5;
            else if (y < 9)  tile[y][x] = 6;
            else if (y < 11) tile[y][x] = 9;
            else             tile[y][x] = 8;
        }
}

static void build_tile_shore_s(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            if (y < 5)       tile[y][x] = 8;
            else if (y < 7)  tile[y][x] = 9;
            else if (y < 9)  tile[y][x] = 6;
            else if (y < 11) tile[y][x] = 5;
            else             tile[y][x] = 2;
        }
}

static void build_tile_shore_e(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            if (x < 5)       tile[y][x] = 8;
            else if (x < 7)  tile[y][x] = 9;
            else if (x < 9)  tile[y][x] = 6;
            else if (x < 11) tile[y][x] = 5;
            else             tile[y][x] = 2;
        }
}

static void build_tile_shore_w(uint8_t tile[16][16])
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            if (x < 5)       tile[y][x] = 2;
            else if (x < 7)  tile[y][x] = 5;
            else if (x < 9)  tile[y][x] = 6;
            else if (x < 11) tile[y][x] = 9;
            else             tile[y][x] = 8;
        }
}

static void build_tile_corner(uint8_t tile[16][16], int flip_x, int flip_y)
{
    int x, y;
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            int cx = flip_x ? (15 - x) : x;
            int cy = flip_y ? (15 - y) : y;
            int d = cx + cy;
            if (d < 8)       tile[y][x] = 2;
            else if (d < 11) tile[y][x] = 5;
            else if (d < 13) tile[y][x] = 6;
            else if (d < 15) tile[y][x] = 9;
            else             tile[y][x] = 8;
        }
}

static void build_all_tiles(void)
{
    build_tile_ocean(g_tile_data[TILE_OCEAN]);
    build_tile_ocean_wave(g_tile_data[TILE_OCEAN_WAVE]);
    build_tile_sand(g_tile_data[TILE_SAND]);
    build_tile_grass(g_tile_data[TILE_GRASS]);
    build_tile_jungle(g_tile_data[TILE_JUNGLE]);
    build_tile_runway(g_tile_data[TILE_RUNWAY]);
    build_tile_shore_n(g_tile_data[TILE_SHORE_N]);
    build_tile_shore_s(g_tile_data[TILE_SHORE_S]);
    build_tile_shore_e(g_tile_data[TILE_SHORE_E]);
    build_tile_shore_w(g_tile_data[TILE_SHORE_W]);
    build_tile_corner(g_tile_data[TILE_CORNER_NW], 0, 0);
    build_tile_corner(g_tile_data[TILE_CORNER_NE], 1, 0);
    build_tile_corner(g_tile_data[TILE_CORNER_SW], 0, 1);
    build_tile_corner(g_tile_data[TILE_CORNER_SE], 1, 1);
}

/*============================================================================
 * SPRITE PIXEL DATA - Original 16x16 top-down aircraft art
 * Color 0 = transparent.  Values are palette indices.
 *============================================================================*/

/* Player: olive-green WWII fighter, facing up */
static const uint8_t g_player_pixels[16][16] = {
    { 0, 0, 0, 0, 0, 0, 0,22,22, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0,23,17,17,23, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,23,17,20,20,17,23, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,17,17,18,18,17,17, 0, 0, 0, 0, 0},
    { 0, 0, 0,19,19,17,17,18,18,17,17,19,19, 0, 0, 0},
    { 0, 0,19,19,17,17,17,18,18,17,17,17,19,19, 0, 0},
    { 0,19,19,21,17,17,17,18,18,17,17,17,21,19,19, 0},
    {23,19,18,17,17,17,17,18,18,17,17,17,17,18,19,23},
    { 0, 0, 0, 0,17,17,17,18,18,17,17,17, 0, 0, 0, 0},
    { 0, 0, 0, 0,17,21,17,18,18,17,21,17, 0, 0, 0, 0},
    { 0, 0, 0, 0,17,17,17,18,18,17,17,17, 0, 0, 0, 0},
    { 0, 0, 0, 0,19,17,17,18,18,17,17,19, 0, 0, 0, 0},
    { 0, 0, 0,23,19,17,17,18,18,17,17,19,23, 0, 0, 0},
    { 0, 0, 0, 0, 0,17,17,17,17,17,17, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0,23,17,17,23, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0,23, 0, 0, 0, 0, 0, 0, 0, 0},
};

/* Enemy: gray fighter, facing down */
static const uint8_t g_enemy_pixels[16][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0,38,38, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0,38,33,33,38, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0,38,35,33,33,34,34,33,33,35,38, 0, 0, 0},
    { 0, 0, 0, 0,35,33,33,34,34,33,33,35, 0, 0, 0, 0},
    { 0, 0, 0, 0,33,33,36,34,34,36,33,33, 0, 0, 0, 0},
    { 0, 0, 0,35,33,33,33,34,34,33,33,33,35, 0, 0, 0},
    { 0, 0,35,35,33,33,33,34,34,33,33,33,35,35, 0, 0},
    { 0,35,35,33,33,33,33,34,34,33,33,33,33,35,35, 0},
    {38,35,33,33,33,33,33,34,34,33,33,33,33,33,35,38},
    { 0, 0, 0, 0,33,33,33,34,34,33,33,33, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,33,33,34,34,33,33, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,38,33,37,37,33,38, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0,38,33,33,38, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0,38,38, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

/* Player bullet: bright vertical streak */
static const uint8_t g_bullet_pixels[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,49,49,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,48,48,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,49,48,48,49,0,0,0,0,0,0},
    {0,0,0,0,0,0,49,48,48,49,0,0,0,0,0,0},
    {0,0,0,0,0,0,49,48,48,49,0,0,0,0,0,0},
    {0,0,0,0,0,0,49,48,48,49,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,48,48,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,49,49,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,50,50,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,50,50,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
};

/* Enemy bullet: red round projectile */
static const uint8_t g_enemy_bullet_pixels[16][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,52,52,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,52,51,51,52,0,0,0,0,0,0},
    {0,0,0,0,0,52,51,51,51,51,52,0,0,0,0,0},
    {0,0,0,0,0,52,51,51,51,51,52,0,0,0,0,0},
    {0,0,0,0,0,0,52,51,51,52,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,52,52,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
};

static void build_sprite_from_data(const uint8_t px[16][16],
                                   uint8_t __far *out);

static void build_swarm_sprite(uint8_t frame, uint8_t __far *out)
{
    uint8_t pixels[16][16];
    int x, y;

    memset(pixels, 0, sizeof(pixels));
    /* Compact interceptor facing down: narrow fuselage and swept wings. */
    for (y = 3; y <= 13; y++) {
        pixels[y][7] = 39;
        pixels[y][8] = (y < 8) ? 42 : 41;
    }
    pixels[14][7] = 39;
    pixels[14][8] = 39;

    for (y = 6; y <= 9; y++) {
        int inset = y - 6;
        int left = 2 + inset;
        int right = 13 - inset;
        for (x = left; x <= right; x++) pixels[y][x] = 40;
        pixels[y][left] = 39;
        pixels[y][right] = 39;
    }
    pixels[7][4] = 43;
    pixels[7][11] = 43;
    pixels[11][5] = 39;
    pixels[11][10] = 39;
    pixels[12][6] = 40;
    pixels[12][9] = 40;

    if (frame == 0) {
        for (x = 4; x <= 11; x++) pixels[2][x] = 44;
    } else {
        pixels[1][5] = 44; pixels[2][6] = 44;
        pixels[3][9] = 44; pixels[4][10] = 44;
    }
    pixels[2][7] = 42;
    pixels[2][8] = 41;

    build_sprite_from_data(pixels, out);
}

static void build_swarm_explosion_sprite(uint8_t frame, uint8_t __far *out)
{
    static const uint8_t radii[EXPLODE_FRAMES] = { 3, 5, 7, 6 };
    static const uint8_t colors[EXPLODE_FRAMES][3] = {
        { 56, 57, 58 }, { 57, 58, 59 },
        { 58, 59, 60 }, { 60, 61, 62 }
    };
    uint8_t pixels[16][16];
    int radius_sq;
    int x, y;

    memset(pixels, 0, sizeof(pixels));
    radius_sq = (int)radii[frame] * (int)radii[frame];
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int dx = x - 7;
            int dy = y - 7;
            int dist = dx * dx + dy * dy;
            if (dist < radius_sq / 4)
                pixels[y][x] = colors[frame][0];
            else if (dist < radius_sq * 2 / 3)
                pixels[y][x] = colors[frame][1];
            else if (dist <= radius_sq)
                pixels[y][x] = colors[frame][2];
        }
    }
    build_sprite_from_data(pixels, out);
}

static void build_powerup_sprite(uint8_t frame, uint8_t __far *out)
{
    uint8_t pixels[16][16];
    static const uint8_t left_edge[10] = {
        7, 6, 5, 4, 3, 3, 4, 5, 6, 7
    };
    static const uint8_t right_edge[10] = {
        8, 9, 10, 11, 12, 12, 11, 10, 9, 8
    };
    int x, y;

    memset(pixels, 0, sizeof(pixels));
    for (y = 0; y < 10; y++) {
        int row = y + 3;
        for (x = left_edge[y]; x <= right_edge[y]; x++)
            pixels[row][x] = 54;
        pixels[row][left_edge[y]] = 53;
        pixels[row][right_edge[y]] = 53;
    }

    for (y = 5; y <= 9; y++) {
        pixels[y][6] = 55;
        pixels[y][9] = 55;
    }
    pixels[5][7] = 56;
    pixels[5][8] = 56;
    pixels[10][7] = 55;
    pixels[10][8] = 55;

    if (frame == 0) {
        pixels[2][7] = 55;  pixels[2][8] = 56;
        pixels[13][7] = 54; pixels[13][8] = 55;
        pixels[7][1] = 53;  pixels[7][2] = 55;
        pixels[8][13] = 55; pixels[8][14] = 53;
    } else {
        pixels[3][4] = 53;   pixels[4][3] = 55;
        pixels[11][12] = 55; pixels[12][11] = 53;
        pixels[3][11] = 55;  pixels[4][12] = 53;
        pixels[11][3] = 53;  pixels[12][4] = 55;
    }

    build_sprite_from_data(pixels, out);
}

/*============================================================================
 * RAM SPRITE BUFFERS (plane-major format for batch blitter)
 *============================================================================*/
static uint8_t __far g_player_ram[PLAYER_FRAMES][PLAYER_PARTS][256];
static uint8_t __far *g_player_bank_left;
static uint8_t __far g_bullet_ram[256];
static uint8_t __far g_enemy_bullet_ram[256];
static uint8_t __far g_swarm_ram[2][256];
static uint8_t __far g_swarm_explosion_ram[EXPLODE_FRAMES][256];
static uint8_t __far g_powerup_ram[2][256];

/* Combined enemy+explosion RAM sprite array.
 * Layout: [frame][256 bytes] - frame 0 = alive, frames 1-4 = explosion.
 * Composite actor does: sprite_ram + (current_frame * 256) to select frame. */
static uint8_t __far
    g_enemy_combined_ram[ENEMY_PARTS][TOTAL_ENEMY_FRAMES][256];
static uint8_t __far g_boss_ram[BOSS_PARTS][TOTAL_BOSS_FRAMES][256];

/* Convert 16x16 pixel array to plane-major RAM format */
static void build_sprite_from_data(const uint8_t px[16][16],
                                    uint8_t __far *out)
{
    int r, c;
    for (r = 0; r < 16; r++)
        for (c = 0; c < 16; c++)
            out[r * 16 + c] = px[r][c];
    retro_sprite_linear_to_plane_major(out, 256);
}

static void build_quadrant(const uint8_t pixels[32][32],
                           uint8_t quadrant,
                           uint8_t __far *out)
{
    uint8_t linear[16][16];
    uint8_t x, y;
    uint8_t source_x = (quadrant & 1) ? 16 : 0;
    uint8_t source_y = (quadrant & 2) ? 16 : 0;

    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            linear[y][x] = pixels[source_y + y][source_x + x];
        }
    }
    build_sprite_from_data(linear, out);
}

#define PLAYER_JET_OUTLINE       80
#define PLAYER_JET_DEEP_SHADOW   81
#define PLAYER_JET_WING_SHADOW   82
#define PLAYER_JET_BODY          83
#define PLAYER_JET_UPPER         84
#define PLAYER_JET_STEEL         85
#define PLAYER_JET_EDGE          86
#define PLAYER_JET_CANOPY_DARK   87
#define PLAYER_JET_CANOPY        88
#define PLAYER_JET_CANOPY_GLINT  89
#define PLAYER_JET_MISSILE_DARK  90
#define PLAYER_JET_MISSILE       91
#define PLAYER_JET_MARKING       92
#define PLAYER_JET_EXHAUST       93
#define PLAYER_JET_BRIGHT        94
#define PLAYER_JET_SPECULAR      95

static uint8_t player_jet_dither(uint8_t dark, uint8_t light,
                                 int x, int y, uint8_t light_level)
{
    static const uint8_t bayer4[4][4] = {
        { 0,  8,  2, 10 },
        { 12, 4, 14,  6 },
        { 3, 11,  1,  9 },
        { 15, 7, 13,  5 }
    };

    return bayer4[y & 3][x & 3] < light_level ? light : dark;
}

static void draw_player_jet_missile(uint8_t pixels[32][32],
                                    int x, int top, int bottom)
{
    int y;

    if (x < 0 || x >= 32 || top < 0 || bottom >= 32 || top >= bottom)
        return;

    pixels[top][x] = PLAYER_JET_SPECULAR;
    for (y = top + 1; y < bottom - 1; y++)
        pixels[y][x] = (y & 1) ? PLAYER_JET_MISSILE
                               : PLAYER_JET_STEEL;
    pixels[bottom - 1][x] = PLAYER_JET_MISSILE_DARK;
    pixels[bottom][x] = PLAYER_JET_OUTLINE;
}

static void build_player_jet32(uint8_t pixels[32][32], uint8_t bank_right)
{
    static const uint8_t wing_left[15] = {
        13, 12, 11, 9, 7, 5, 3, 1, 1, 2, 4, 6, 8, 10, 12
    };
    static const uint8_t wing_right[15] = {
        18, 19, 20, 22, 24, 26, 28, 30, 30, 29, 27, 25, 23, 21, 19
    };
    static const uint8_t bank_trim[15] = {
        0, 0, 1, 1, 2, 3, 4, 5, 5, 4, 3, 2, 1, 1, 0
    };
    static const uint8_t body_left[32] = {
        15,15,14,14,13,13,13,12,12,12,12,12,12,12,12,12,
        12,12,12,12,12,13,13,13,13,14,14,14,14,15,15,15
    };
    static const uint8_t body_right[32] = {
        16,16,17,17,18,18,18,19,19,19,19,19,19,19,19,19,
        19,19,19,19,19,18,18,18,18,17,17,17,17,16,16,16
    };
    int center_shift = bank_right ? 1 : 0;
    int right_outer = bank_right ? 25 : 30;
    int right_inner = bank_right ? 22 : 26;
    int x, y;

    memset(pixels, 0, 32 * 32);

    /* Broad delta wing and its dithered blue-gray upper surface. */
    for (y = 11; y <= 25; y++) {
        int row = y - 11;
        int left = wing_left[row];
        int right = wing_right[row];
        uint8_t left_level = bank_right ? 12 : 9;
        uint8_t right_level = bank_right ? 3 : 7;

        if (bank_right) right -= bank_trim[row];
        for (x = left; x <= right; x++) {
            uint8_t level = x < 16 + center_shift
                ? left_level : right_level;
            pixels[y][x] = player_jet_dither(
                PLAYER_JET_WING_SHADOW, PLAYER_JET_UPPER,
                x, y, level);
        }
        pixels[y][left] = PLAYER_JET_OUTLINE;
        pixels[y][right] = PLAYER_JET_OUTLINE;
        if (left + 1 < right)
            pixels[y][left + 1] = PLAYER_JET_EDGE;
    }

    /* Pixel-scale panel lines preserve the reference aircraft's plating. */
    for (x = 4; x <= (bank_right ? 24 : 27); x += 3) {
        int panel_y = 18 + ((x + 1) & 1);
        if (pixels[panel_y][x] != 0)
            pixels[panel_y][x] = PLAYER_JET_DEEP_SHADOW;
    }
    for (x = 8; x <= (bank_right ? 20 : 23); x += 4) {
        if (pixels[22][x] != 0) pixels[22][x] = PLAYER_JET_STEEL;
    }

    /* Horizontal stabilizers sit behind the delta wing. */
    for (y = 25; y <= 28; y++) {
        int left = 8 + (y - 25) * 2;
        int right = 23 - (y - 25) * 2;
        if (bank_right) right -= 2;
        for (x = left; x <= right; x++) {
            pixels[y][x] = player_jet_dither(
                PLAYER_JET_DEEP_SHADOW, PLAYER_JET_BODY,
                x, y, bank_right && x > 16 ? 3 : 8);
        }
        pixels[y][left] = PLAYER_JET_OUTLINE;
        pixels[y][right] = PLAYER_JET_OUTLINE;
    }

    /* Four visible stores echo the missiles in the supplied reference. */
    draw_player_jet_missile(pixels, 1, 17, 26);
    draw_player_jet_missile(pixels, 5, 16, 24);
    draw_player_jet_missile(pixels, right_inner, 16, 24);
    draw_player_jet_missile(pixels, right_outer, 17, 26);

    /* Central fuselage: pointed nose, broad spine, and tapered exhaust. */
    for (y = 0; y < 32; y++) {
        int left = body_left[y] + center_shift;
        int right = body_right[y] + center_shift;
        uint8_t body_level = bank_right ? 9 : 8;

        for (x = left; x <= right; x++) {
            pixels[y][x] = player_jet_dither(
                PLAYER_JET_BODY, PLAYER_JET_UPPER,
                x, y, body_level);
        }
        pixels[y][left] = PLAYER_JET_OUTLINE;
        pixels[y][right] = PLAYER_JET_OUTLINE;
        if (left + 1 < right && ((y + 1) & 3) == 0)
            pixels[y][left + 1] = PLAYER_JET_EDGE;
    }

    /* Nose highlight and dark framed canopy. */
    pixels[0][15 + center_shift] = PLAYER_JET_SPECULAR;
    pixels[1][15 + center_shift] = PLAYER_JET_EDGE;
    pixels[2][16 + center_shift] = PLAYER_JET_STEEL;
    for (y = 6; y <= 12; y++) {
        int inset = (y < 9) ? (9 - y) / 2 : (y - 9) / 3;
        int left = 13 + inset + center_shift;
        int right = 18 - inset + center_shift;
        for (x = left; x <= right; x++) pixels[y][x] = PLAYER_JET_CANOPY;
        pixels[y][left] = PLAYER_JET_CANOPY_DARK;
        pixels[y][right] = PLAYER_JET_CANOPY_DARK;
    }
    pixels[7][16 + center_shift] = PLAYER_JET_CANOPY_GLINT;
    pixels[8][15 + center_shift] = PLAYER_JET_CANOPY_GLINT;

    /* Intakes, centerline panels, warning marks, and twin exhaust detail. */
    pixels[13][12 + center_shift] = PLAYER_JET_DEEP_SHADOW;
    pixels[13][19 + center_shift] = PLAYER_JET_DEEP_SHADOW;
    pixels[14][13 + center_shift] = PLAYER_JET_STEEL;
    pixels[14][18 + center_shift] = PLAYER_JET_STEEL;
    for (y = 16; y <= 24; y += 2) {
        pixels[y][15 + center_shift] = PLAYER_JET_STEEL;
        pixels[y + 1][16 + center_shift] = PLAYER_JET_DEEP_SHADOW;
    }
    pixels[19][6] = PLAYER_JET_MARKING;
    pixels[20][7] = PLAYER_JET_MARKING;
    pixels[19][bank_right ? 22 : 25] = PLAYER_JET_MARKING;
    pixels[29][15 + center_shift] = PLAYER_JET_EXHAUST;
    pixels[29][16 + center_shift] = PLAYER_JET_EXHAUST;
    pixels[30][15 + center_shift] = PLAYER_JET_DEEP_SHADOW;
    pixels[30][16 + center_shift] = PLAYER_JET_EXHAUST;
    pixels[31][15 + center_shift] = PLAYER_JET_OUTLINE;
    pixels[31][16 + center_shift] = PLAYER_JET_OUTLINE;
}

static void build_aircraft32(uint8_t pixels[32][32],
                             uint8_t enemy,
                             uint8_t prop_frame)
{
    uint8_t body = enemy ? 33 : 17;
    uint8_t light = enemy ? 34 : 18;
    uint8_t wing = enemy ? 35 : 16;
    uint8_t detail = enemy ? 36 : 21;
    uint8_t glass = enemy ? 37 : 20;
    uint8_t outline = enemy ? 38 : 23;
    uint8_t prop = enemy ? 34 : 22;
    int x, y;

    memset(pixels, 0, 32 * 32);

    if (!enemy) {
        build_player_jet32(pixels, prop_frame != 0);
        return;
    }

    /* Main fuselage and tapered nose. */
    for (y = 4; y <= 28; y++) {
        int half = (y < 8) ? 2 : ((y < 23) ? 3 : 2);
        for (x = 16 - half; x <= 15 + half; x++) {
            pixels[y][x] = (x == 16 || x == 15) ? light : body;
        }
        pixels[y][16 - half] = outline;
        pixels[y][15 + half] = outline;
    }

    /* Swept wings, broad enough to read clearly at 320x200. */
    for (y = 11; y <= 18; y++) {
        int inset = y < 15 ? (14 - y) : (y - 15);
        int left = 2 + inset;
        int right = 29 - inset;
        for (x = left; x <= right; x++) {
            if (x < 12 || x > 19) pixels[y][x] = wing;
        }
        pixels[y][left] = outline;
        pixels[y][right] = outline;
    }

    /* Tailplane and vertical stabilizer. */
    for (y = 24; y <= 27; y++) {
        int left = 9 + (y - 24);
        int right = 22 - (y - 24);
        for (x = left; x <= right; x++) {
            if (x < 13 || x > 18) pixels[y][x] = wing;
        }
    }
    pixels[26][15] = detail;
    pixels[26][16] = detail;

    /* Cockpit canopy, markings, and engine glint. */
    for (y = 8; y <= 12; y++) {
        pixels[y][14] = glass;
        pixels[y][15] = glass;
        pixels[y][16] = glass;
        pixels[y][17] = glass;
    }
    pixels[14][7] = detail;
    pixels[14][8] = detail;
    pixels[14][23] = detail;
    pixels[14][24] = detail;
    pixels[6][15] = light;
    pixels[6][16] = light;

    /* Two-frame propeller animation. */
    if (prop_frame == 0) {
        for (x = 8; x <= 23; x++) pixels[2][x] = prop;
        pixels[1][15] = prop;
        pixels[1][16] = prop;
    } else {
        for (x = 10; x <= 21; x++) {
            pixels[2 + ((x - 10) >> 2)][x] = prop;
            pixels[5 - ((x - 10) >> 2)][31 - x] = prop;
        }
    }

    if (enemy) {
        uint8_t flipped[32][32];
        for (y = 0; y < 32; y++) {
            for (x = 0; x < 32; x++) {
                flipped[31 - y][x] = pixels[y][x];
            }
        }
        memcpy(pixels, flipped, sizeof(flipped));
    }
}

static void build_boss_part(const uint8_t pixels[32][64],
                            uint8_t part,
                            uint8_t __far *out)
{
    uint8_t linear[16][16];
    uint8_t x, y;
    uint8_t source_x = (part & 3) * 16;
    uint8_t source_y = (part >> 2) * 16;

    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            linear[y][x] = pixels[source_y + y][source_x + x];
        }
    }
    build_sprite_from_data(linear, out);
}

static void build_boss_aircraft(uint8_t pixels[32][64], uint8_t prop_frame)
{
    int x, y;

    memset(pixels, 0, 32 * 64);

    /* Long tapered wings. */
    for (y = 12; y <= 19; y++) {
        int inset = (y < 16) ? 16 - y : y - 15;
        int left = 2 + inset;
        int right = 61 - inset;
        for (x = left; x <= right; x++) pixels[y][x] = 35;
        pixels[y][left] = 38;
        pixels[y][right] = 38;
    }
    for (x = 7; x <= 56; x++) pixels[15][x] = 34;

    /* Central bomber fuselage, tail at top and glazed nose at bottom. */
    for (y = 3; y <= 29; y++) {
        int half = (y < 8) ? 2 : ((y > 24) ? 4 : 3);
        for (x = 32 - half; x <= 31 + half; x++) pixels[y][x] = 33;
        pixels[y][32 - half] = 38;
        pixels[y][31 + half] = 38;
        pixels[y][31] = 34;
    }
    pixels[30][29] = 38; pixels[30][30] = 37;
    pixels[30][31] = 37; pixels[30][32] = 37;
    pixels[30][33] = 37; pixels[30][34] = 38;

    /* Twin engine nacelles. */
    for (y = 10; y <= 25; y++) {
        for (x = 15; x <= 20; x++) pixels[y][x] = 33;
        for (x = 43; x <= 48; x++) pixels[y][x] = 33;
        pixels[y][15] = 38; pixels[y][48] = 38;
        pixels[y][18] = 34; pixels[y][45] = 34;
    }
    for (x = 16; x <= 19; x++) pixels[26][x] = 37;
    for (x = 44; x <= 47; x++) pixels[26][x] = 37;

    /* Hinomaru markings identify the Pacific-theater opponent. */
    for (y = 15; y <= 17; y++) {
        for (x = 7; x <= 11; x++) pixels[y][x] = 36;
        for (x = 52; x <= 56; x++) pixels[y][x] = 36;
    }
    pixels[14][9] = 36; pixels[18][9] = 36;
    pixels[14][54] = 36; pixels[18][54] = 36;

    /* Two animated propeller discs at the leading ends of the engines. */
    if (prop_frame == 0) {
        for (x = 10; x <= 25; x++) pixels[26][x] = 37;
        for (x = 38; x <= 53; x++) pixels[26][x] = 37;
    } else {
        for (x = 12; x <= 22; x++) {
            pixels[23 + ((x - 12) >> 1)][x] = 37;
            pixels[28 - ((x - 12) >> 1)][x + 30] = 37;
        }
    }
    pixels[26][17] = 34; pixels[26][18] = 33;
    pixels[26][45] = 34; pixels[26][46] = 33;
}

/* Build 4 procedural explosion frames into the combined array */
static void build_explosion_frames(void)
{
    static const uint8_t radii[4]    = { 6, 10, 14, 12 };
    static const uint8_t colors[4][3] = {
        { 56, 57, 58 },   /* White -> yellow -> orange */
        { 57, 58, 59 },   /* Yellow -> orange -> red-orange */
        { 58, 59, 60 },   /* Orange -> red-orange -> deep orange */
        { 60, 61, 62 },   /* Deep orange -> red-orange -> red (fading) */
    };
    int f, r, c, q;

    for (f = 0; f < EXPLODE_FRAMES; f++) {
        uint8_t pixels[32][32];
        int radius_sq = (int)radii[f] * (int)radii[f];

        memset(pixels, 0, sizeof(pixels));
        for (r = 0; r < 32; r++) {
            for (c = 0; c < 32; c++) {
                int dx = c - 15, dy = r - 15;
                int dist = dx * dx + dy * dy;
                if (dist < radius_sq / 4)
                    pixels[r][c] = colors[f][0];
                else if (dist < radius_sq * 2 / 3)
                    pixels[r][c] = colors[f][1];
                else if (dist <= radius_sq)
                    pixels[r][c] = colors[f][2];
            }
        }
        for (q = 0; q < ENEMY_PARTS; q++) {
            build_quadrant(pixels, (uint8_t)q,
                g_enemy_combined_ram[q][ENEMY_ALIVE_FRAMES + f]);
        }
    }
}

static void build_all_sprites(void)
{
    uint8_t pixels[32][32];
    uint8_t boss_pixels[32][64];
    int frame, quadrant, part;

    for (frame = PLAYER_FRAME_LEVEL;
         frame <= PLAYER_FRAME_BANK_RIGHT; frame++) {
        build_aircraft32(pixels, 0, (uint8_t)frame);
        for (quadrant = 0; quadrant < PLAYER_PARTS; quadrant++) {
            build_quadrant(pixels, (uint8_t)quadrant,
                           g_player_ram[frame][quadrant]);
        }
    }
    retro_sprite_mirror_32x32(
        (const uint8_t RETRO_FAR *)g_player_ram[PLAYER_FRAME_BANK_RIGHT],
        g_player_bank_left);

    build_sprite_from_data(g_bullet_pixels, g_bullet_ram);
    build_sprite_from_data(g_enemy_bullet_pixels, g_enemy_bullet_ram);
    build_swarm_sprite(0, g_swarm_ram[0]);
    build_swarm_sprite(1, g_swarm_ram[1]);
    for (frame = 0; frame < EXPLODE_FRAMES; frame++)
        build_swarm_explosion_sprite((uint8_t)frame,
                                     g_swarm_explosion_ram[frame]);
    build_powerup_sprite(0, g_powerup_ram[0]);
    build_powerup_sprite(1, g_powerup_ram[1]);

    for (frame = 0; frame < ENEMY_ALIVE_FRAMES; frame++) {
        build_aircraft32(pixels, 1, (uint8_t)frame);
        for (quadrant = 0; quadrant < ENEMY_PARTS; quadrant++) {
            build_quadrant(pixels, (uint8_t)quadrant,
                           g_enemy_combined_ram[quadrant][frame]);
        }
    }
    build_explosion_frames();

    for (frame = 0; frame < BOSS_ALIVE_FRAMES; frame++) {
        build_boss_aircraft(boss_pixels, (uint8_t)frame);
        for (part = 0; part < BOSS_PARTS; part++) {
            build_boss_part(boss_pixels, (uint8_t)part,
                            &g_boss_ram[part][frame][0]);
        }
    }
    for (part = 0; part < BOSS_PARTS; part++) {
        for (frame = 0; frame < EXPLODE_FRAMES; frame++) {
            _fmemcpy(&g_boss_ram[part][BOSS_ALIVE_FRAMES + frame][0],
                     &g_enemy_combined_ram[part & 3]
                        [ENEMY_ALIVE_FRAMES + frame][0],
                     256);
        }
    }
}

/*============================================================================
 * MAP GENERATION - Pacific ocean with island formations
 *============================================================================*/
static uint8_t g_map[MAP_WIDTH * MAP_HEIGHT];

static void place_island(int ix, int iy, int iw, int ih, uint8_t interior)
{
    int x, y;
    for (y = iy + 1; y < iy + ih - 1; y++)
        for (x = ix + 1; x < ix + iw - 1; x++)
            g_map[y * MAP_WIDTH + x] = interior;

    for (x = ix + 1; x < ix + iw - 1; x++) {
        g_map[iy * MAP_WIDTH + x] = TILE_SHORE_N;
        g_map[(iy + ih - 1) * MAP_WIDTH + x] = TILE_SHORE_S;
    }
    for (y = iy + 1; y < iy + ih - 1; y++) {
        g_map[y * MAP_WIDTH + ix] = TILE_SHORE_W;
        g_map[y * MAP_WIDTH + (ix + iw - 1)] = TILE_SHORE_E;
    }

    g_map[iy * MAP_WIDTH + ix] = TILE_CORNER_NW;
    g_map[iy * MAP_WIDTH + (ix + iw - 1)] = TILE_CORNER_NE;
    g_map[(iy + ih - 1) * MAP_WIDTH + ix] = TILE_CORNER_SW;
    g_map[(iy + ih - 1) * MAP_WIDTH + (ix + iw - 1)] = TILE_CORNER_SE;
}

static void place_runway(int cx, int iy, int ih)
{
    int y;
    for (y = iy + 2; y < iy + ih - 2; y++) {
        g_map[y * MAP_WIDTH + cx] = TILE_RUNWAY;
        g_map[y * MAP_WIDTH + cx + 1] = TILE_RUNWAY;
    }
}

static void generate_map(void)
{
    int x, y;

    for (y = 0; y < MAP_HEIGHT; y++)
        for (x = 0; x < MAP_WIDTH; x++) {
            uint8_t h = (uint8_t)((x * 7 + y * 13 + x * y * 3) & 0xFF);
            g_map[y * MAP_WIDTH + x] = (h < 200) ? TILE_OCEAN : TILE_OCEAN_WAVE;
        }

    /* Island formations (player starts near y=240, scrolls toward y=0) */
    place_island(9, 233, 5, 3, TILE_GRASS);
    place_island(2, 200, 5, 4, TILE_JUNGLE);
    place_island(15, 197, 5, 4, TILE_GRASS);
    place_island(4, 140, 14, 10, TILE_GRASS);
    place_runway(10, 140, 10);
    place_island(2, 90, 4, 3, TILE_JUNGLE);
    place_island(9, 85, 5, 4, TILE_GRASS);
    place_island(16, 88, 4, 3, TILE_JUNGLE);
    place_island(3, 25, 16, 14, TILE_JUNGLE);
    place_runway(10, 25, 14);
    {
        int cx, cy;
        for (cy = 30; cy < 35; cy++)
            for (cx = 6; cx < 10; cx++)
                g_map[cy * MAP_WIDTH + cx] = TILE_GRASS;
    }
}

/*============================================================================
 * ENGINE STATE
 *============================================================================*/
static retro_pageflip_t g_pageflip;
static retro_vram_cache_t g_vram_cache;
static retro_modex_tilemap_t g_tilemap;
static retro_camera_t g_camera;
static retro_viewport_t g_viewport;
static retro_palette_t g_palette_sys;
static uint8_t g_base_palette[768];
static retro_text_state_t g_hud_text;
static retro_level_t g_level;
static retro_goal_t g_level_goals[1];

static uint32_t g_score;
static uint32_t g_hud_score = 0xFFFFFFFFUL;
static uint8_t g_lives = PLAYER_LIVES_INITIAL;
static uint8_t g_hud_lives = 0xFF;
static uint8_t g_hud_status = 0xFF;
static uint8_t g_hud_boss_health = 0xFF;
static uint8_t g_stage = 1;
static uint8_t g_player_alive = 1;
static uint16_t g_player_explosion_timer;
static uint16_t g_player_respawn_timer;
static uint16_t g_player_invuln_timer = PLAYER_INVULN_FRAMES;
static uint8_t g_game_over;
static uint8_t g_level_complete;
static uint32_t g_frame_counter;
static uint8_t __far *g_fire_pcm;
static uint8_t __far *g_explode_pcm;
static uint8_t g_audio_ready;
static uint8_t g_boss_active;
static uint8_t g_boss_health = BOSS_HEALTH_MAX;
static uint8_t g_boss_goal_awarded;
static uint8_t g_boss_fire_timer;
static int8_t g_boss_move_dir = 1;
static int16_t g_boss_world_x;
static int16_t g_boss_world_y;
static int16_t g_boss_entry_world_y;
static int16_t g_boss_left_world_x;
static int16_t g_boss_right_world_x;
static retro_enemy_array_t g_boss_collision;
static uint8_t g_weapon_level = 1;
static uint16_t g_powerup_notice_timer;

enum {
    HUD_STATUS_READY,
    HUD_STATUS_RESPAWN,
    HUD_STATUS_POWERUP,
    HUD_STATUS_BOSS,
    HUD_STATUS_CLEAR,
    HUD_STATUS_GAME_OVER
};

static uint8_t current_hud_status(void)
{
    if (g_game_over) return HUD_STATUS_GAME_OVER;
    if (g_level_complete) return HUD_STATUS_CLEAR;
    if (!g_player_alive) return HUD_STATUS_RESPAWN;
    if (g_boss_active) return HUD_STATUS_BOSS;
    if (g_powerup_notice_timer > 0) return HUD_STATUS_POWERUP;
    return HUD_STATUS_READY;
}

static void score_to_str(uint32_t value, char *buffer, uint8_t width)
{
    int i;
    for (i = width - 1; i >= 0; i--) {
        buffer[i] = (char)('0' + (value % 10));
        value /= 10;
    }
    buffer[width] = '\0';
}

static void hud_fill_rect(uint16_t x, uint16_t y,
                          uint16_t width, uint16_t height,
                          uint8_t color)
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
            uint16_t offset = row * SCREEN_STRIDE;
            for (pixel_x = first_x; pixel_x < end_x; pixel_x += 4) {
                vram[offset + (pixel_x >> 2)] = color;
            }
        }
    }
}

static void draw_hud_background(void)
{
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);
    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);

    hud_fill_rect(0, 0, SCREEN_WIDTH, HUD_HEIGHT, HUD_BLACK);
    hud_fill_rect(0, 0, SCREEN_WIDTH, 2, HUD_CYAN);
    hud_fill_rect(0, 2, SCREEN_WIDTH, 1, HUD_CYAN_DARK);
    hud_fill_rect(0, 30, SCREEN_WIDTH, 1, HUD_EDGE_DARK);
    hud_fill_rect(0, 31, SCREEN_WIDTH, 1, HUD_BLACK);

    hud_fill_rect(4, 5, 126, 22, HUD_EDGE_DARK);
    hud_fill_rect(5, 6, 124, 20, HUD_PANEL);
    hud_fill_rect(8, 8, 118, 16, HUD_BG);
    hud_fill_rect(8, 8, 44, 1, HUD_CYAN);

    hud_fill_rect(134, 5, 62, 22, HUD_EDGE_DARK);
    hud_fill_rect(135, 6, 60, 20, HUD_PANEL);
    hud_fill_rect(138, 8, 54, 16, HUD_BG);
    hud_fill_rect(138, 23, 54, 1, HUD_AMBER_DARK);

    hud_fill_rect(200, 5, 116, 22, HUD_EDGE_DARK);
    hud_fill_rect(201, 6, 114, 20, HUD_PANEL);
    hud_fill_rect(204, 8, 108, 16, HUD_BG);
    hud_fill_rect(204, 8, 26, 1, HUD_AMBER);

    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
}

static void draw_hud_values(void)
{
    char score_buffer[9];
    char lives_buffer[2];
    char weapon_buffer[8];
    char boss_buffer[12];
    const char *status_text;
    uint8_t status = current_hud_status();

    score_to_str(g_score, score_buffer, 8);
    lives_buffer[0] = (char)('0' + (g_lives > 9 ? 9 : g_lives));
    lives_buffer[1] = '\0';
    weapon_buffer[0] = 'W'; weapon_buffer[1] = 'P';
    weapon_buffer[2] = 'N'; weapon_buffer[3] = ' ';
    weapon_buffer[4] = (char)('0' + g_weapon_level);
    weapon_buffer[5] = ' '; weapon_buffer[6] = ' ';
    weapon_buffer[7] = '\0';

    retro_text_set_color(&g_hud_text, HUD_MUTED, HUD_BG);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        8 * SCREEN_STRIDE + 2, "SCORE");
    retro_text_draw_string_modex_opaque(&g_hud_text,
        8 * SCREEN_STRIDE + 35, "LIVES");
    retro_text_draw_string_modex_opaque(&g_hud_text,
        8 * SCREEN_STRIDE + 52, weapon_buffer);

    retro_text_set_color(&g_hud_text, HUD_WHITE, HUD_BG);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        16 * SCREEN_STRIDE + 2, score_buffer);
    retro_text_set_color(&g_hud_text, HUD_AMBER_LIGHT, HUD_BG);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        16 * SCREEN_STRIDE + 35, lives_buffer);

    switch (status) {
        case HUD_STATUS_RESPAWN:   status_text = "RESPAWN     "; break;
        case HUD_STATUS_POWERUP:   status_text = "TWIN CANNON "; break;
        case HUD_STATUS_BOSS:
            boss_buffer[0] = 'B'; boss_buffer[1] = 'O';
            boss_buffer[2] = 'S'; boss_buffer[3] = 'S';
            boss_buffer[4] = ' ';
            boss_buffer[5] = (char)('0' + (g_boss_health / 10));
            boss_buffer[6] = (char)('0' + (g_boss_health % 10));
            boss_buffer[7] = '/'; boss_buffer[8] = '3';
            boss_buffer[9] = '2'; boss_buffer[10] = ' ';
            boss_buffer[11] = '\0';
            status_text = boss_buffer;
            break;
        case HUD_STATUS_CLEAR:     status_text = "STAGE CLEAR "; break;
        case HUD_STATUS_GAME_OVER: status_text = "MISSION LOST"; break;
        default:                   status_text = "FORMATION GO"; break;
    }
    retro_text_set_color(&g_hud_text,
        status == HUD_STATUS_GAME_OVER ? HUD_RED : HUD_CYAN_LIGHT,
        HUD_BG);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        16 * SCREEN_STRIDE + 52, status_text);

    g_hud_score = g_score;
    g_hud_lives = g_lives;
    g_hud_status = status;
    g_hud_boss_health = g_boss_health;
}

static void update_hud(void)
{
    uint8_t status = current_hud_status();
    if (g_hud_score != g_score || g_hud_lives != g_lives ||
        g_hud_status != status ||
        (status == HUD_STATUS_BOSS &&
         g_hud_boss_health != g_boss_health)) {
        draw_hud_values();
    }
}

/* Player pageflip state (single 16x16 sprite) */
static retro_pageflip_sprite_t g_player_pf[PLAYER_PARTS];

/* Composite actors for enemies (managed by composite actor + spawn systems) */
static retro_composite_actor_t g_enemy_actors[MAX_ENEMIES];
static retro_composite_actor_t g_boss_actor;

/* Shmup collision detector - bridges pool + spawn + composite actors */
static retro_shmup_collider_t g_collider;

/* Projectile pools */
static retro_projectile_pool_t g_bullet_pool;
static retro_projectile_pool_t g_enemy_bullet_pool;
static uint8_t g_fire_cooldown = 0;

/* Bullet pageflip state (per bullet, per page) */
static retro_pageflip_sprite_t g_bullet_pf[MAX_BULLETS];
static retro_pageflip_sprite_t g_ebullet_pf[MAX_ENEMY_BULLETS];

typedef enum {
    SWARM_SHIP_WAITING = 0,
    SWARM_SHIP_ACTIVE,
    SWARM_SHIP_EXPLODING,
    SWARM_SHIP_DESTROYED,
    SWARM_SHIP_ESCAPED
} swarm_ship_state_t;

typedef struct {
    int16_t world_x;
    int16_t world_y;
    int16_t screen_x;
    int16_t screen_y;
    uint8_t state;
    uint8_t explosion_timer;
} swarm_ship_t;

static swarm_ship_t g_swarm_ships[SWARM_SHIP_COUNT];
static retro_pageflip_sprite_t __far *g_swarm_pf;
static int16_t __far *g_swarm_route_x;
static int16_t __far *g_swarm_route_y;
static retro_enemy_array_t __far *g_swarm_collision;
static uint16_t g_swarm_frame;
static uint8_t g_swarm_started;
static uint8_t g_swarm_resolved;
static uint8_t g_swarm_destroyed;
static uint8_t g_swarm_failed;
static int16_t g_swarm_route_world_x;
static int16_t g_swarm_route_world_y;
static int16_t g_swarm_drop_world_x;
static int16_t g_swarm_drop_world_y;

static retro_powerup_manager_t __far *g_powerups;
static retro_pageflip_sprite_t __far *g_powerup_pf;
static uint16_t g_powerup_drift_fp;
static uint8_t g_powerup_motion_phase;

static const int8_t g_powerup_wave[64] = {
    0,  1,  2,  3,  5,  6,  7,  8,
    8,  9, 10, 11, 11, 12, 12, 12,
     12, 12, 12, 11, 11, 10, 10,  9,
    8,  8,  7,  6,  5,  3,  2,  1,
    0, -1, -2, -3, -5, -6, -7, -8,
     -8, -9,-10,-11,-11,-12,-12,-12,
    -12,-12,-12,-11,-11,-10,-10, -9,
     -8, -8, -7, -6, -5, -3, -2, -1
};

static const retro_powerup_definition_t g_powerup_definitions[] = {
    { POWERUP_WEAPON, RETRO_POWERUP_FLAG_STACK_LEVEL, 2, 14, 14,
    0, 0, 480, 0 }
};

/* Spawn manager */
static retro_spawn_manager_t g_spawn_mgr;
static int16_t g_enemy_spawn_world_x[MAX_ENEMIES];
static int16_t g_enemy_spawn_y[MAX_ENEMIES];
static retro_path_t g_enemy_paths[MAX_ENEMIES];

/* Player position */
static int16_t g_player_sx = 152;
static int16_t g_player_sy = 160;
static int16_t g_player_wx = 0;     /* world X (for camera tracking) */
static int16_t g_player_wy = 0;     /* world Y (for bullet spawning) */

/* Scroll state */
static int16_t g_scroll_x = 0, g_scroll_y = 0;
static int32_t g_scroll_x_fp = 0, g_scroll_y_fp = 0;

/* Sprite batch renderer */
static retro_sprite_batch_t g_batch;
static retro_sprite_batch_entry_t g_batch_vram[BATCH_VRAM_CAPACITY];
static retro_sprite_batch_entry_ram_t __far *g_batch_ram;

static uint16_t alloc_sprite_bg_vram(void)
{
    uint16_t background = retro_vram_cache_alloc(&g_vram_cache, 5, 16);

    if (background == VRAM_CACHE_INVALID) {
        printf("ERROR: VRAM sprite background cache exhausted\n");
        exit(1);
    }
    return background;
}

static void play_sfx(uint8_t sound, uint8_t priority)
{
    if (g_audio_ready) retro_sfx_play_simple(sound, priority);
}

static void init_audio(void)
{
    mod_config_t config;
    mod_sfx_def_t sound;
    mod_error_t result;
    uint16_t sample_index;
    uint16_t lfsr = 0xACE1;

    memset(&config, 0, sizeof(config));
    config.mix_freq = MOD_QUALITY_AUTO;
    config.master_volume = 48;
    config.interpolation = 1;
    config.stereo = 0;

    printf("Detecting Sound Blaster... ");
    result = retro_mod_init(&config);
    if (result != MOD_OK) {
        printf("not found; continuing without SFX\n");
        return;
    }

    g_fire_pcm = (uint8_t __far *)_fmalloc(512);
    g_explode_pcm = (uint8_t __far *)_fmalloc(2048);
    if (!g_fire_pcm || !g_explode_pcm) {
        printf("PCM allocation failed; continuing without SFX\n");
        if (g_fire_pcm) { _ffree(g_fire_pcm); g_fire_pcm = NULL; }
        if (g_explode_pcm) { _ffree(g_explode_pcm); g_explode_pcm = NULL; }
        retro_mod_shutdown();
        return;
    }

    /* Twin-pulse machine-gun crack with a short noise transient. */
    {
        uint16_t phase_a = 0, phase_b = 0;
        for (sample_index = 0; sample_index < 512; sample_index++) {
            int16_t envelope = (sample_index < 96) ? 127 :
                (int16_t)(((int32_t)(512 - sample_index) * 127) / 416);
            int16_t pulse_a, pulse_b, noise, mixed;

            phase_a += (uint16_t)(6100 - sample_index * 5);
            phase_b += (uint16_t)(4750 - sample_index * 3);
            pulse_a = (phase_a & 0x8000) ? 76 : -76;
            pulse_b = (phase_b & 0x8000) ? 44 : -44;
            lfsr ^= lfsr << 7; lfsr ^= lfsr >> 9; lfsr ^= lfsr << 8;
            noise = (int16_t)(int8_t)(lfsr & 0xFF);
            mixed = (pulse_a + pulse_b +
                    (sample_index < 100 ? (noise >> 1) : 0)) >> 1;
            mixed = (mixed * envelope) >> 7;
            if (mixed > 127) mixed = 127;
            if (mixed < -127) mixed = -127;
            g_fire_pcm[sample_index] = (uint8_t)(int8_t)mixed;
        }
    }

    memset(&sound, 0, sizeof(sound));
    sound.data = g_fire_pcm;
    sound.length = 512;
    sound.loop_start = 0xFFFF;
    sound.loop_end = 0xFFFF;
    sound.default_freq = 8000;
    sound.default_vol = 34;
    if (retro_sfx_register(SFX_FIRE, &sound) != MOD_OK) {
        retro_mod_shutdown();
        return;
    }

    /* Low thump plus two-stage filtered noise for aircraft explosions. */
    {
        int16_t filter_a = 0, filter_b = 0;
        uint16_t bass_phase = 0;
        lfsr = 0x1937;
        for (sample_index = 0; sample_index < 2048; sample_index++) {
            int16_t envelope, noise, mixed, bass = 0;

            if (sample_index < 64)
                envelope = (int16_t)(sample_index * 2);
            else
                envelope = (int16_t)(((int32_t)(2048 - sample_index) * 127)
                                      / 1984);

            lfsr ^= lfsr << 7; lfsr ^= lfsr >> 9; lfsr ^= lfsr << 8;
            noise = (int16_t)(int8_t)(lfsr & 0xFF);
            filter_a = (int16_t)((filter_a * 5 + noise * 3) >> 3);
            filter_b = (int16_t)((filter_b * 3 + filter_a) >> 2);

            if (sample_index < 300) {
                bass_phase += 380;
                bass = (bass_phase & 0x8000) ? 42 : -42;
                bass = (int16_t)(((int32_t)bass * (300 - sample_index)) / 300);
            }
            mixed = (int16_t)(((int32_t)filter_b * envelope) >> 7) + bass;
            if (mixed > 127) mixed = 127;
            if (mixed < -127) mixed = -127;
            g_explode_pcm[sample_index] = (uint8_t)(int8_t)mixed;
        }
    }

    memset(&sound, 0, sizeof(sound));
    sound.data = g_explode_pcm;
    sound.length = 2048;
    sound.loop_start = 0xFFFF;
    sound.loop_end = 0xFFFF;
    sound.default_freq = 7000;
    sound.default_vol = 44;
    if (retro_sfx_register(SFX_EXPLOSION, &sound) != MOD_OK) {
        retro_mod_shutdown();
        return;
    }

    g_audio_ready = 1;
    printf("OK (%u Hz, ready)\n", retro_mod_get_mix_freq());
}

/*============================================================================
 * ENEMY PATHS - Keyframe movement templates
 *============================================================================*/
static const retro_path_keyframe_t g_path0[] = {
    {   0,   0,   0 },
    {   0, 280, 180 },
};
static const retro_path_keyframe_t g_path1[] = {
    {   0,   0,   0 },
    { 160, 132,  90 },
    { 320, 280, 180 },
};
static const retro_path_keyframe_t g_path2[] = {
    {   0,   0,   0 },
    { -80,  82,  45 },
    {  80, 132,  90 },
    { -80, 182, 135 },
    {  80, 232, 180 },
    {   0, 280, 225 },
};
static const retro_path_keyframe_t g_path3[] = {
    {   0,   0,   0 },
    {  40,  80,  60 },
    {   0, 160, 120 },
    { -40, 240, 180 },
    {   0, 320, 240 },
};

/* One shared route, sampled once at startup and followed in sequence. */
static const retro_path_keyframe_t g_swarm_route[] = {
    {   0, -20,   0 },
    {   0,  20,  16 },
    { -20,  40,  28 },
    { -44,  48,  40 },
    { -64,  68,  52 },
    { -72,  96,  64 },
    { -64, 124,  76 },
    { -44, 144,  88 },
    { -16, 152, 100 },
    {  12, 144, 112 },
    {  32, 124, 124 },
    {  40,  96, 136 },
    {  32,  68, 148 },
    {  12,  48, 160 },
    { -16,  44, 168 },
    {-120, 210, 210 }
};

static void build_swarm_route(void)
{
    retro_path_t path;
    uint16_t frame;

    retro_path_init(&path, g_swarm_route,
        sizeof(g_swarm_route) / sizeof(g_swarm_route[0]), RETRO_PATH_ONCE);
    for (frame = 0; frame < SWARM_ROUTE_FRAMES; frame++) {
        retro_path_get_position(&path,
                                &g_swarm_route_x[frame],
                                &g_swarm_route_y[frame]);
        retro_path_update(&path);
    }
}

/*============================================================================
 * SPAWN DEFINITIONS
 * Sorted DESCENDING by trigger_y for reverse scroll.
 * max_scroll_y = MAP_HEIGHT * TILE_SIZE - SCREEN_HEIGHT = 3896
 *============================================================================*/
static const retro_spawn_def_t g_level_spawns[] = {
    { 3846,  160, -32,  0, 0, 0, 0 },
    { 3796,   80, -32,  0, 1, 0, 0 },
    { 3796,  240, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    { 3721,  160, -32,  0, 2, 0, 0 },
    { 3646,   60, -32,   0, 0, 0, 0 },
    { 3646,  144, -80,   0, 0, 0, 0 },
    { 3646,  228, -128,  0, 0, 0, 0 },
    { 3546,   60, -32,  0, 2, 0, 0 },
    { 3546,  260, -32,  0, 2, SPAWN_FLAG_MIRROR_X, 0 },
    { 3446,  160, -32,  0, 3, 0, 0 },
    { 3446,  120, -64,  0, 3, 0, 0 },
    { 3446,  200, -64,  0, 3, SPAWN_FLAG_MIRROR_X, 0 },
    { 3346,   80, -32,  0, 1, 0, 0 },
    { 3346,  240, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    { 3246,   60, -32,   0, 0, 0, 0 },
    { 3246,  120, -64,   0, 0, 0, 0 },
    { 3246,  180, -96,   0, 0, 0, 0 },
    { 3246,  240, -128,  0, 0, 0, 0 },
    { 3146,  160, -32,  0, 2, 0, 0 },
    { 3146,   80, -64,  0, 2, SPAWN_FLAG_MIRROR_X, 0 },
    { 3046,  160, -32,  0, 3, 0, 0 },
    { 2946,   60, -32,  0, 1, 0, 0 },
    { 2946,  260, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    { 2846,   80, -32,  0, 0, 0, 0 },
    { 2846,  160, -64,  0, 2, 0, 0 },
    { 2846,  240, -96,  0, 0, 0, 0 },
    { 2596,   72, -32,  0, 1, 0, 0 },
    { 2596,  248, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    { 2396,   64, -32,  0, 0, 0, 0 },
    { 2396,  128, -64,  0, 0, 0, 0 },
    { 2396,  192, -96,  0, 0, 0, 0 },
    { 2396,  256, -128, 0, 0, 0, 0 },
    { 2196,  160, -32,  0, 2, 0, 0 },
    { 2046,   80, -32,  0, 3, 0, 0 },
    { 2046,  240, -32,  0, 3, SPAWN_FLAG_MIRROR_X, 0 },
    { 1846,   56, -32,  0, 1, 0, 0 },
    { 1846,  112, -64,  0, 1, 0, 0 },
    { 1846,  208, -64,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    { 1846,  264, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    { 1596,  160, -32,  0, 2, 0, 0 },
    { 1446,   72, -32,  0, 0, 0, 0 },
    { 1446,  160, -72,  0, 0, 0, 0 },
    { 1446,  248, -112, 0, 0, 0, 0 },
    { 1196,   80, -32,  0, 3, 0, 0 },
    { 1196,  240, -32,  0, 3, SPAWN_FLAG_MIRROR_X, 0 },
    {  946,   56, -32,  0, 1, 0, 0 },
    {  946,  112, -64,  0, 1, 0, 0 },
    {  946,  208, -64,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    {  946,  264, -32,  0, 1, SPAWN_FLAG_MIRROR_X, 0 },
    {  696,  160, -32,  0, 2, 0, 0 },
    {  496,   80, -32,  0, 0, 0, 0 },
    {  496,  160, -64,  0, 0, 0, 0 },
    {  496,  240, -96,  0, 0, 0, 0 },
    {  296,  160, -32,  0, 3, 0, 0 },
};
#define NUM_SPAWNS (sizeof(g_level_spawns) / sizeof(g_level_spawns[0]))

/*============================================================================
 * SHMUP COLLIDER CALLBACK
 *
 * The shmup collider detects bullet vs enemy AABB overlaps and invokes this.
 * Transition enemy to EXPLODING state and despawn the bullet.
 *============================================================================*/
static int on_bullet_enemy_hit(uint8_t bi, uint8_t ei,
                                void *bullet_data, void *enemy_data,
                                void *user)
{
    retro_projectile_t *proj = (retro_projectile_t *)bullet_data;
    retro_composite_actor_t *actor = (retro_composite_actor_t *)enemy_data;
    (void)bi; (void)ei; (void)user;

    if (actor->anim_state == CSTATE_ALIVE) {
        retro_composite_set_state(actor, CSTATE_EXPLODING);
        g_score += SCORE_FIGHTER;
        play_sfx(SFX_EXPLOSION, 6);
    }
    retro_projectile_despawn(&g_bullet_pool, proj);
    return 1;   /* Consume bullet */
}

static void clear_enemy_bullets(void)
{
    uint16_t i;
    for (i = 0; i < g_enemy_bullet_pool.capacity; i++) {
        retro_projectile_despawn(&g_enemy_bullet_pool,
                                  &g_enemy_bullet_pool.projectiles[i]);
    }
}

static void damage_player(void)
{
    if (!g_player_alive || g_player_invuln_timer > 0 || g_game_over) return;

    g_player_alive = 0;
    g_player_explosion_timer = EXPLODE_FRAMES * EXPLODE_ANIM_SPEED;
    g_player_respawn_timer = PLAYER_RESPAWN_FRAMES;
    if (g_lives > 0) g_lives--;
    clear_enemy_bullets();
    play_sfx(SFX_EXPLOSION, 9);
}

static void on_enemy_player_hit(uint8_t enemy_idx,
                                void *enemy_data,
                                void *user)
{
    retro_composite_actor_t *actor =
        (retro_composite_actor_t *)enemy_data;
    (void)enemy_idx; (void)user;

    if (actor && actor->anim_state == CSTATE_ALIVE) {
        retro_composite_set_state(actor, CSTATE_EXPLODING);
    }
    damage_player();
}

static void on_enemy_bullet_player_hit(uint8_t bullet_idx,
                                       void *bullet_data,
                                       void *user)
{
    (void)bullet_idx; (void)bullet_data; (void)user;
    damage_player();
}

static int on_bullet_boss_hit(uint8_t bullet_idx,
                              uint8_t boss_idx,
                              void *bullet_data,
                              void *boss_data,
                              void *user)
{
    retro_projectile_t *projectile =
        (retro_projectile_t *)bullet_data;
    (void)bullet_idx; (void)boss_idx; (void)boss_data; (void)user;

    if (g_boss_actor.anim_state == CSTATE_ALIVE && g_boss_health > 0) {
        g_boss_health--;
        if (g_boss_health == 0) {
            retro_composite_set_state(&g_boss_actor, CSTATE_EXPLODING);
            g_score += SCORE_BOSS;
            clear_enemy_bullets();
            play_sfx(SFX_EXPLOSION, 12);
        }
    }
    retro_projectile_despawn(&g_bullet_pool, projectile);
    return 1;
}

static void on_boss_player_hit(uint8_t boss_idx,
                               void *boss_data,
                               void *user)
{
    (void)boss_idx; (void)boss_data; (void)user;
    damage_player();
}

static void update_player_lifecycle(void)
{
    if (g_player_alive) {
        if (g_player_invuln_timer > 0) g_player_invuln_timer--;
        return;
    }

    if (g_player_explosion_timer > 0) {
        g_player_explosion_timer--;
        return;
    }

    if (g_lives == 0) {
        g_game_over = 1;
        return;
    }

    if (g_player_respawn_timer > 0) {
        g_player_respawn_timer--;
        return;
    }

    g_player_wx = g_scroll_x + (SCREEN_WIDTH - 32) / 2;
    g_player_sy = GAME_HEIGHT - 44;
    g_player_alive = 1;
    g_player_invuln_timer = PLAYER_INVULN_FRAMES;
    g_fire_cooldown = FIRE_COOLDOWN;
}

static void on_powerup_collect(
    const retro_powerup_definition_t *definition,
    const retro_powerup_pickup_t *pickup,
    uint8_t level,
    void *user_data)
{
    (void)pickup;
    (void)user_data;

    if (definition->type == POWERUP_WEAPON) {
        g_weapon_level = (uint8_t)(level + 1);
        g_score += SCORE_POWERUP;
        g_powerup_notice_timer = 120;
        play_sfx(SFX_FIRE, 8);
    }
}

static int on_bullet_swarm_hit(uint8_t bullet_index,
                               uint8_t enemy_index,
                               void *bullet_data,
                               void *enemy_data,
                               void *user_data)
{
    retro_projectile_t *projectile = (retro_projectile_t *)bullet_data;
    swarm_ship_t *ship = (swarm_ship_t *)enemy_data;
    (void)bullet_index;
    (void)enemy_index;
    (void)user_data;

    if (ship->state != SWARM_SHIP_ACTIVE) return 0;

    ship->state = SWARM_SHIP_EXPLODING;
    ship->explosion_timer = EXPLODE_FRAMES * EXPLODE_ANIM_SPEED;
    g_swarm_destroyed++;
    g_swarm_drop_world_x = ship->world_x;
    g_swarm_drop_world_y = ship->world_y;
    g_score += SCORE_SWARM_SHIP;
    play_sfx(SFX_EXPLOSION, 5);
    retro_projectile_despawn(&g_bullet_pool, projectile);
    return 1;
}

static void on_swarm_player_hit(uint8_t enemy_index,
                                void *enemy_data,
                                void *user_data)
{
    swarm_ship_t *ship = (swarm_ship_t *)enemy_data;
    (void)enemy_index;
    (void)user_data;

    if (ship->state != SWARM_SHIP_ACTIVE) return;
    ship->state = SWARM_SHIP_ESCAPED;
    g_swarm_failed = 1;
    damage_player();
}

static void resume_normal_waves(int16_t page_scroll_y)
{
    while (g_spawn_mgr.next_spawn_index < g_spawn_mgr.spawn_count &&
           page_scroll_y <=
           g_spawn_mgr.spawns[g_spawn_mgr.next_spawn_index].trigger_y) {
        g_spawn_mgr.next_spawn_index++;
    }
    retro_spawn_manager_enable(&g_spawn_mgr, 1);
}

static void resolve_swarm(int16_t page_scroll_y)
{
    retro_powerup_pickup_t *pickup;

    if (g_swarm_resolved) return;
    g_swarm_resolved = 1;

    if (!g_swarm_failed && g_swarm_destroyed == SWARM_SHIP_COUNT) {
        pickup = retro_powerup_spawn(g_powerups, POWERUP_WEAPON,
                                     g_swarm_drop_world_x,
                                     g_swarm_drop_world_y,
                                     0);
        if (pickup != NULL) {
            g_powerup_motion_phase = 0;
            g_powerup_drift_fp = 0;
            g_score += SCORE_FORMATION;
        }
    }
    resume_normal_waves(page_scroll_y);
}

static void update_powerup_motion(int16_t page_scroll_y)
{
    retro_powerup_pickup_t *pickup;
    int16_t target_x;
    int16_t target_y;
    int16_t delta_x;
    int16_t delta_y;
    uint8_t next_phase;
    uint8_t index;

    for (index = 0; index < DEMO_POWERUP_SLOTS; index++) {
        pickup = &g_powerups->pickups[index];
        if (!pickup->active) continue;

        next_phase = (uint8_t)((g_powerup_motion_phase + 1) & 63);
        pickup->x += (int16_t)g_powerup_wave[next_phase] -
                     (int16_t)g_powerup_wave[g_powerup_motion_phase];
        g_powerup_motion_phase = next_phase;

        g_powerup_drift_fp += 0x0080;
        pickup->y += (int16_t)(g_powerup_drift_fp >> 8);
        g_powerup_drift_fp &= 0x00FF;

        if (!g_player_alive) continue;
        target_x = g_player_wx + 8;
        target_y = page_scroll_y + g_player_sy + 8;
        delta_x = target_x - pickup->x;
        delta_y = target_y - pickup->y;

        if (delta_x >= -72 && delta_x <= 72 &&
            delta_y >= -72 && delta_y <= 72) {
            if (delta_x > 1) pickup->x += 2;
            else if (delta_x < -1) pickup->x -= 2;
            else pickup->x += delta_x;

            if (delta_y > 1) pickup->y += 2;
            else if (delta_y < -1) pickup->y -= 2;
            else pickup->y += delta_y;
        }
    }
}

static void update_swarm(int16_t page_scroll_y)
{
    uint16_t route_frame;
    uint16_t bullet_index;
    uint8_t index;
    uint8_t complete;

    if (g_swarm_resolved) return;
    if (!g_swarm_started) {
        if (page_scroll_y > SWARM_TRIGGER_Y || !g_player_alive ||
            g_player_invuln_timer > 0) return;
        g_swarm_started = 1;
        g_swarm_frame = 0;
        g_swarm_route_world_x = g_scroll_x + SWARM_BASE_X;
        g_swarm_route_world_y = page_scroll_y;
    }

    retro_fast_collide_init_enemies(g_swarm_collision);

    for (index = 0; index < SWARM_SHIP_COUNT; index++) {
        swarm_ship_t *ship = &g_swarm_ships[index];
        uint16_t delay = (uint16_t)index * SWARM_STAGGER;

        if (ship->state == SWARM_SHIP_WAITING &&
            g_swarm_frame >= delay) {
            ship->state = SWARM_SHIP_ACTIVE;
        }
        if (ship->state == SWARM_SHIP_EXPLODING) {
            ship->screen_x = ship->world_x - g_scroll_x;
            ship->screen_y = ship->world_y - page_scroll_y;
            if (ship->explosion_timer > 0) ship->explosion_timer--;
            if (ship->explosion_timer == 0)
                ship->state = SWARM_SHIP_DESTROYED;
            continue;
        }
        if (ship->state != SWARM_SHIP_ACTIVE) continue;

        route_frame = g_swarm_frame - delay;
        if (route_frame >= SWARM_ROUTE_FRAMES) {
            ship->state = SWARM_SHIP_ESCAPED;
            g_swarm_failed = 1;
            continue;
        }

        ship->world_x = g_swarm_route_world_x +
                g_swarm_route_x[route_frame];
        ship->world_y = g_swarm_route_world_y +
                g_swarm_route_y[route_frame];
        ship->screen_x = ship->world_x - g_scroll_x;
        ship->screen_y = ship->world_y - page_scroll_y;

        if (ship->screen_x > -12 && ship->screen_x < SCREEN_WIDTH &&
            ship->screen_y > -12 && ship->screen_y < GAME_HEIGHT) {
            retro_fast_collide_add_enemy(g_swarm_collision,
                ship->screen_x + 2, ship->screen_y + 2,
                12, 12, ship);
        }
    }

    retro_fast_collide_init_bullets(&g_collider.bullets);
    for (bullet_index = 0; bullet_index < g_bullet_pool.capacity;
         bullet_index++) {
        retro_projectile_t *projectile =
            &g_bullet_pool.projectiles[bullet_index];
        if (!projectile->active) continue;
        retro_fast_collide_add_bullet(&g_collider.bullets,
            projectile->x - g_scroll_x,
            projectile->y - page_scroll_y,
            g_collider.bullet_w, g_collider.bullet_h,
            projectile);
    }
    retro_fast_collide_prepare_bullets(&g_collider.bullets);
    retro_fast_collide_prepare_enemies(g_swarm_collision);
    if (g_collider.bullets.count > 0 && g_swarm_collision->count > 0) {
        retro_fast_collide_bullets_vs_enemies(
            &g_collider.bullets, g_swarm_collision,
            on_bullet_swarm_hit, NULL);
    }

    if (g_player_alive && g_player_invuln_timer == 0 &&
        g_swarm_collision->count > 0) {
        retro_fast_collide_set_player(&g_collider.player,
            g_player_sx + 6, g_player_sy + 4,
            g_collider.player_w, g_collider.player_h);
        retro_fast_collide_enemies_vs_player(
            g_swarm_collision, &g_collider.player,
            on_swarm_player_hit, NULL);
    }

    complete = 1;
    for (index = 0; index < SWARM_SHIP_COUNT; index++) {
        if (g_swarm_ships[index].state == SWARM_SHIP_WAITING ||
            g_swarm_ships[index].state == SWARM_SHIP_ACTIVE ||
            g_swarm_ships[index].state == SWARM_SHIP_EXPLODING) {
            complete = 0;
            break;
        }
    }

    if (complete) resolve_swarm(page_scroll_y);
    if (g_swarm_frame < 0xFFFFU) g_swarm_frame++;
}

/*============================================================================
 * SPAWN CALLBACKS
 *============================================================================*/

static void init_enemy_path(uint8_t slot, const retro_spawn_def_t *def)
{
    const retro_path_keyframe_t *kf;
    uint8_t count;
    switch (def->path_id) {
        case 1:  kf = g_path1; count = sizeof(g_path1)/sizeof(g_path1[0]); break;
        case 2:  kf = g_path2; count = sizeof(g_path2)/sizeof(g_path2[0]); break;
        case 3:  kf = g_path3; count = sizeof(g_path3)/sizeof(g_path3[0]); break;
        default: kf = g_path0; count = sizeof(g_path0)/sizeof(g_path0[0]); break;
    }
    retro_path_init(&g_enemy_paths[slot], kf, count, RETRO_PATH_ONCE);
}

static int8_t on_enemy_spawn(const retro_spawn_def_t *def,
                              int16_t scroll_y, void *user)
{
    uint8_t part;
    int8_t slot;
    retro_enemy_slot_t *e;
    retro_composite_actor_t *actor;
    int16_t px, py;
    (void)user;

    slot = retro_spawn_manager_find_free_slot(&g_spawn_mgr);
    if (slot < 0 || slot >= MAX_ENEMIES) return -1;

    retro_spawn_manager_activate_slot(&g_spawn_mgr, (uint8_t)slot, def, scroll_y);
    e = &g_spawn_mgr.enemies[slot];
    actor = &g_enemy_actors[slot];

    init_enemy_path((uint8_t)slot, def);
    if (def->flags & SPAWN_FLAG_MIRROR_X)
        g_enemy_spawn_world_x[slot] = g_scroll_x + SCREEN_WIDTH -
                                      def->spawn_x - 32;
    else
        g_enemy_spawn_world_x[slot] = g_scroll_x + def->spawn_x;
    g_enemy_spawn_y[slot] = def->spawn_y;

    /* CRITICAL: clear per-page state to prevent stale background restores */
    for (part = 0; part < ENEMY_PARTS; part++) {
        actor->parts[part].bg_saved[0] = 0;
        actor->parts[part].bg_saved[1] = 0;
        actor->parts[part].vram_addr[0] = 0;
        actor->parts[part].vram_addr[1] = 0;
        actor->parts[part].clip_top[0] = 0;
        actor->parts[part].clip_top[1] = 0;
        actor->parts[part].clip_bottom[0] = 0;
        actor->parts[part].clip_bottom[1] = 0;
    }

    /* Activate composite actor */
    retro_composite_set_state(actor, CSTATE_ALIVE);
    actor->state = ACTOR_VISIBLE;

    e->fire_timer = 30 + (uint8_t)(slot * 10);
    e->user_data = (uint16_t)scroll_y;

    retro_path_get_position(&g_enemy_paths[slot], &px, &py);
    if (def->flags & SPAWN_FLAG_MIRROR_X)
        e->world_x = g_enemy_spawn_world_x[slot] - px;
    else
        e->world_x = g_enemy_spawn_world_x[slot] + px;
    e->world_y = scroll_y + def->spawn_y + py;
    e->screen_x = e->world_x - g_scroll_x;
    e->screen_y = e->world_y - scroll_y;
    retro_composite_set_position(actor, e->world_x, e->world_y);

    return slot;
}

static uint8_t on_enemy_update(retro_enemy_slot_t *e,
                                int16_t scroll_y, void *user)
{
    uint8_t slot;
    int16_t px, py;
    retro_composite_actor_t *actor;
    (void)user;

    slot = (uint8_t)(e - g_spawn_mgr.enemies);
    if (slot >= MAX_ENEMIES) return 0;

    actor = &g_enemy_actors[slot];

    if (e->state != ENEMY_STATE_ACTIVE) return 1;

    /* Explosion finished => deactivate slot */
    if (actor->anim_state == CSTATE_DEAD) {
        actor->state = ACTOR_HIDDEN;
        return 0;
    }

    /* Update path only while alive (not exploding) */
    if (actor->anim_state == CSTATE_ALIVE) {
        retro_path_update(&g_enemy_paths[slot]);
        if (retro_path_is_finished(&g_enemy_paths[slot])) {
            actor->state = ACTOR_HIDDEN;
            return 0;
        }
    }

    retro_path_get_position(&g_enemy_paths[slot], &px, &py);

    if (e->flags & SPAWN_FLAG_MIRROR_X)
        e->world_x = g_enemy_spawn_world_x[slot] - px;
    else
        e->world_x = g_enemy_spawn_world_x[slot] + px;

    e->world_y = e->user_data + g_enemy_spawn_y[slot] + py;
    e->screen_x = e->world_x - g_scroll_x;
    e->screen_y = e->world_y - scroll_y;

    if (e->screen_y > GAME_HEIGHT + 32 || e->screen_y < -64) {
        actor->state = ACTOR_HIDDEN;
        return 0;
    }

    /* Aimed spread fire: only when alive and on-screen */
    if (actor->anim_state == CSTATE_ALIVE &&
        e->screen_y > 0 && e->screen_y < GAME_HEIGHT - 32) {
        if (e->fire_timer > 0) {
            e->fire_timer--;
        } else {
            retro_pattern_fire_aimed_spread(&g_enemy_bullet_pool,
                e->world_x + 16, e->world_y + 32,
                g_player_wx + 16, g_player_wy,
                20, 3, ENEMY_BULLET_SPEED, 0);
            e->fire_timer = ENEMY_FIRE_RATE;
        }
    }

    retro_composite_set_position(actor, e->world_x, e->world_y);
    return 1;
}

/*============================================================================
 * COMPOSITE ACTOR ANIMATION UPDATE
 *
 * Advances animation timers and state transitions for all active enemies.
 * Manual update because the batch renderer handles VRAM calculation
 * separately from the composite_update path.
 *============================================================================*/
static void update_actor_animation(retro_composite_actor_t *actor,
                                   uint8_t part_count)
{
    const retro_anim_state_def_t *sdef;
    const retro_part_anim_t *pa;
    retro_part_instance_t *part;
    uint8_t part_index;

    if (actor->state == ACTOR_HIDDEN) return;
    if (!actor->anims || actor->anim_state >= actor->anims->state_count)
        return;

    sdef = &actor->anims->states[actor->anim_state];

    if (actor->anim_state_timer > 0) {
        actor->anim_state_timer--;
        if (actor->anim_state_timer == 0 &&
            sdef->next_state != actor->anim_state) {
            retro_composite_set_state(actor, sdef->next_state);
        }
    }

    if (sdef->part_anims) {
        for (part_index = 0; part_index < part_count; part_index++) {
            pa = &sdef->part_anims[part_index];
            part = &actor->parts[part_index];

            if (pa->frame_count > 1 && pa->speed > 0) {
                if (part->anim_timer > 0) part->anim_timer--;
                if (part->anim_timer == 0) {
                    part->anim_timer = pa->speed;
                    if (pa->flags & PART_FLAG_ANIM_LOOP) {
                        part->current_frame++;
                        if (part->current_frame >=
                            pa->start_frame + pa->frame_count)
                            part->current_frame = pa->start_frame;
                    } else if (part->current_frame <
                               pa->start_frame + pa->frame_count - 1) {
                        part->current_frame++;
                    }
                }
            }
        }
    }
}

static void update_composite_actors(void)
{
    int enemy;
    for (enemy = 0; enemy < MAX_ENEMIES; enemy++) {
        update_actor_animation(&g_enemy_actors[enemy], ENEMY_PARTS);
    }
}

static uint8_t boss_backgrounds_cleared(void)
{
    uint8_t part;
    for (part = 0; part < BOSS_PARTS; part++) {
        if (g_boss_actor.parts[part].bg_saved[0] ||
            g_boss_actor.parts[part].bg_saved[1]) return 0;
    }
    return 1;
}

static void start_boss(int16_t page_scroll_y)
{
    uint8_t part;

    g_boss_active = 1;
    g_boss_health = BOSS_HEALTH_MAX;
    g_boss_world_x = g_scroll_x + 128;
    g_boss_world_y = page_scroll_y - 32;
    g_boss_entry_world_y = page_scroll_y + 18;
    g_boss_left_world_x = g_scroll_x + 16;
    g_boss_right_world_x = g_scroll_x + SCREEN_WIDTH - 80;
    g_boss_move_dir = 1;
    g_boss_fire_timer = 45;
    g_boss_actor.state = ACTOR_VISIBLE;
    g_boss_actor.anim_state = CSTATE_DEAD;
    retro_composite_set_state(&g_boss_actor, CSTATE_ALIVE);
    retro_composite_set_position(&g_boss_actor,
                                 g_boss_world_x, g_boss_world_y);
    for (part = 0; part < BOSS_PARTS; part++) {
        g_boss_actor.parts[part].bg_saved[0] = 0;
        g_boss_actor.parts[part].bg_saved[1] = 0;
    }
    retro_spawn_manager_enable(&g_spawn_mgr, 0);
}

static void update_boss(int16_t page_scroll_y)
{
    int16_t boss_screen_x;
    int16_t boss_screen_y;

    if (!g_boss_active && !g_boss_goal_awarded &&
        page_scroll_y <= 176 && !g_game_over) {
        start_boss(page_scroll_y);
    }
    if (!g_boss_active) return;

    if (g_boss_actor.anim_state == CSTATE_ALIVE) {
        if (g_boss_world_y < g_boss_entry_world_y) {
            g_boss_world_y++;
        } else {
            g_boss_world_x += g_boss_move_dir;
            if (g_boss_world_x <= g_boss_left_world_x ||
                g_boss_world_x >= g_boss_right_world_x) {
                g_boss_move_dir = -g_boss_move_dir;
            }

            if (g_boss_fire_timer > 0) {
                g_boss_fire_timer--;
            } else {
                retro_pattern_fire_aimed_spread(&g_enemy_bullet_pool,
                    g_boss_world_x + 32,
                    g_boss_world_y + 30,
                    g_player_wx + 16, g_player_wy + 12,
                    28, 5, ENEMY_BULLET_SPEED, 0);
                g_boss_fire_timer = 52;
            }
        }

        boss_screen_x = g_boss_world_x - g_scroll_x;
        boss_screen_y = g_boss_world_y - page_scroll_y;
        retro_shmup_collider_sync_bullets_ex(
            &g_collider, &g_bullet_pool, g_scroll_x, page_scroll_y);
        retro_fast_collide_init_enemies(&g_boss_collision);
        retro_fast_collide_add_enemy(&g_boss_collision,
            boss_screen_x + 4, boss_screen_y + 3,
            56, 27, &g_boss_actor);
        retro_fast_collide_prepare_bullets(&g_collider.bullets);
        retro_fast_collide_prepare_enemies(&g_boss_collision);
        retro_fast_collide_bullets_vs_enemies(
            &g_collider.bullets, &g_boss_collision,
            on_bullet_boss_hit, NULL);

        if (g_player_alive && g_player_invuln_timer == 0) {
            retro_fast_collide_init_enemies(&g_boss_collision);
            retro_fast_collide_add_enemy(&g_boss_collision,
                boss_screen_x + 4, boss_screen_y + 3,
                56, 27, &g_boss_actor);
            retro_fast_collide_prepare_enemies(&g_boss_collision);
            retro_fast_collide_set_player(&g_collider.player,
                g_player_sx + 6, g_player_sy + 4,
                g_collider.player_w, g_collider.player_h);
            retro_fast_collide_enemies_vs_player(
                &g_boss_collision, &g_collider.player,
                on_boss_player_hit, NULL);
        }
    }

    retro_composite_set_position(&g_boss_actor,
                                 g_boss_world_x, g_boss_world_y);
    update_actor_animation(&g_boss_actor, BOSS_PARTS);

    if (g_boss_actor.anim_state == CSTATE_DEAD &&
        boss_backgrounds_cleared()) {
        g_boss_actor.state = ACTOR_HIDDEN;
        g_boss_active = 0;
        if (!g_boss_goal_awarded) {
            g_boss_goal_awarded = 1;
            retro_goal_add_progress(&g_level_goals[0], 1);
        }
    }
}

/*============================================================================
 * BULLET BATCH HELPER
 * Adds all active bullets from a pool to the batch, restoring inactive ones.
 *============================================================================*/
static void add_bullets_to_batch(retro_projectile_pool_t *pool,
                                  retro_pageflip_sprite_t *states,
                                  uint8_t __far *sprite_ram,
                                  uint8_t render_page,
                                  int16_t scroll_x, int16_t scroll_y)
{
    int i;
    for (i = 0; i < (int)pool->capacity; i++) {
        retro_projectile_t *p = &pool->projectiles[i];
        int16_t sx, sy, vy;
        uint16_t vram;
        uint8_t xo, ct = 0, cb = 0;

        if (!p->active) {
            retro_pageflip_sprite_restore(&states[i], &g_batch, render_page);
            continue;
        }

        sx = p->x - scroll_x;
        sy = p->y - scroll_y;

        if (sx + 16 <= 0 || sx >= SCREEN_WIDTH ||
            sy + 16 <= 0 || sy >= SCREEN_HEIGHT) {
            retro_pageflip_sprite_restore(&states[i], &g_batch, render_page);
            continue;
        }

        vy = sy;
        if (sy < 0) { ct = (uint8_t)(-sy); vy = 0; }
        if (sy + 16 > SCREEN_HEIGHT)
            cb = (uint8_t)(sy + 16 - SCREEN_HEIGHT);

        vram = retro_pageflip_calc_sprite_vram_ex(&g_pageflip, render_page,
                                                   sx, vy, scroll_x, scroll_y,
                                                   &xo);
        retro_pageflip_sprite_add(&states[i], &g_batch, render_page,
                                   vram, sprite_ram, xo, ct, cb);
    }
}

static void add_swarm_to_batch(uint8_t render_page,
                               int16_t page_scroll_y)
{
    uint8_t index;

    for (index = 0; index < SWARM_SHIP_COUNT; index++) {
        swarm_ship_t *ship = &g_swarm_ships[index];
        uint8_t __far *sprite_ram;
        uint8_t clip_top = 0;
        uint8_t clip_bottom = 0;
        int16_t visible_y;
        uint16_t vram;
        uint8_t x_offset;

           if ((ship->state != SWARM_SHIP_ACTIVE &&
               ship->state != SWARM_SHIP_EXPLODING) ||
            ship->screen_x + 16 <= 0 || ship->screen_x >= SCREEN_WIDTH ||
            ship->screen_y + 16 <= 0 || ship->screen_y >= GAME_HEIGHT) {
            retro_pageflip_sprite_restore(&g_swarm_pf[index], &g_batch,
                                           render_page);
            continue;
        }

        visible_y = ship->screen_y;
        if (visible_y < 0) {
            clip_top = (uint8_t)-visible_y;
            visible_y = 0;
        }
        if (ship->screen_y + 16 > GAME_HEIGHT)
            clip_bottom = (uint8_t)(ship->screen_y + 16 - GAME_HEIGHT);

        vram = retro_pageflip_calc_sprite_vram_ex(
            &g_pageflip, render_page, ship->screen_x, visible_y,
            g_scroll_x, page_scroll_y, &x_offset);
        if (ship->state == SWARM_SHIP_EXPLODING) {
            uint8_t elapsed = (uint8_t)(
                EXPLODE_FRAMES * EXPLODE_ANIM_SPEED -
                ship->explosion_timer);
            uint8_t frame = elapsed / EXPLODE_ANIM_SPEED;
            if (frame >= EXPLODE_FRAMES) frame = EXPLODE_FRAMES - 1;
            sprite_ram = g_swarm_explosion_ram[frame];
        } else {
            sprite_ram = g_swarm_ram[(g_frame_counter >> 2) & 1];
        }
        retro_pageflip_sprite_add(&g_swarm_pf[index], &g_batch,
            render_page, vram, sprite_ram,
            x_offset, clip_top, clip_bottom);
    }
}

static void add_powerups_to_batch(uint8_t render_page,
                                  int16_t page_scroll_y)
{
    uint8_t index;

    for (index = 0; index < DEMO_POWERUP_SLOTS; index++) {
        retro_powerup_pickup_t *pickup = &g_powerups->pickups[index];
        int16_t screen_x;
        int16_t screen_y;
        int16_t visible_y;
        uint8_t clip_top = 0;
        uint8_t clip_bottom = 0;
        uint8_t x_offset;
        uint16_t vram;

        screen_x = pickup->x - g_scroll_x;
        screen_y = pickup->y - page_scroll_y;
        if (!pickup->active || screen_x + 16 <= 0 ||
            screen_x >= SCREEN_WIDTH || screen_y + 16 <= 0 ||
            screen_y >= GAME_HEIGHT) {
            retro_pageflip_sprite_restore(&g_powerup_pf[index], &g_batch,
                                           render_page);
            continue;
        }

        visible_y = screen_y;
        if (visible_y < 0) {
            clip_top = (uint8_t)-visible_y;
            visible_y = 0;
        }
        if (screen_y + 16 > GAME_HEIGHT)
            clip_bottom = (uint8_t)(screen_y + 16 - GAME_HEIGHT);

        vram = retro_pageflip_calc_sprite_vram_ex(
            &g_pageflip, render_page, screen_x, visible_y,
            g_scroll_x, page_scroll_y, &x_offset);
        retro_pageflip_sprite_add(&g_powerup_pf[index], &g_batch,
            render_page, vram,
            g_powerup_ram[(g_frame_counter >> 2) & 1],
            x_offset, clip_top, clip_bottom);
    }
}

/*============================================================================
 * INITIALIZATION - Engine Systems (text mode, before graphics)
 *============================================================================*/
static void init_systems(void)
{
    int i, part;
    uint16_t tile_base;

    /* Build all procedural assets */
    build_all_tiles();
    build_all_sprites();
    build_swarm_route();

    /* Rows 0-31 are the fixed HUD. Tile frames occupy bounded cache rows. */
    retro_vram_cache_init_region(&g_vram_cache, SCREEN_STRIDE,
                                 CACHE_START_COL, CACHE_END_COL,
                                 HUD_HEIGHT, BUFFER_ROWS);

    /* Tile cache addresses */
    tile_base = retro_vram_cache_alloc(&g_vram_cache,
                                        NUM_TILES * 4, TILE_SIZE);
    if (tile_base == VRAM_CACHE_INVALID) {
        printf("ERROR: tile frames do not fit in VRAM cache\n");
        exit(1);
    }
    for (i = 0; i < NUM_TILES; i++)
        g_tile_cache[i] = tile_base + (i * 4);

    /* Page-flip system */
    retro_pageflip_init_custom(&g_pageflip,
                               PAGE_A_COL, PAGE_B_COL, PAGE_WIDTH,
                               SCREEN_STRIDE, BUFFER_ROWS);
    g_pageflip.vram_row_offset = 0;

    /* Sprite batch (VRAM entries reserved, RAM entries for all sprites) */
    retro_sprite_batch_init(&g_batch, g_batch_vram, BATCH_VRAM_CAPACITY,
                            SCREEN_STRIDE, SCREEN_STRIDE);
    retro_sprite_batch_init_ram(&g_batch, g_batch_ram, BATCH_RAM_CAPACITY);

    for (part = 0; part < PLAYER_PARTS; part++) {
        retro_pageflip_sprite_init_vram(&g_player_pf[part],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }

    /* Initialize composite actors for enemies + allocate scratch */
    for (i = 0; i < MAX_ENEMIES; i++) {
        retro_composite_init(&g_enemy_actors[i], &g_enemy_def, &g_enemy_anims);
        retro_composite_set_coord_mode(&g_enemy_actors[i], ACTOR_COORD_WORLD);
        retro_composite_set_stride(&g_enemy_actors[i], SCREEN_STRIDE);

        for (part = 0; part < ENEMY_PARTS; part++) {
            retro_composite_set_part_ram_vram_bg(&g_enemy_actors[i], part,
                &g_enemy_combined_ram[part][0][0],
                alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
        }
    }

    retro_composite_init(&g_boss_actor, &g_boss_def, &g_boss_anims);
    retro_composite_set_coord_mode(&g_boss_actor, ACTOR_COORD_WORLD);
    retro_composite_set_stride(&g_boss_actor, SCREEN_STRIDE);
    for (part = 0; part < BOSS_PARTS; part++) {
        retro_composite_set_part_ram_vram_bg(&g_boss_actor, part,
            &g_boss_ram[part][0][0],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }

    /* Player bullet pool + per-bullet scratch */
    {
        retro_projectile_pool_config_t cfg = {0};
        cfg.capacity = MAX_BULLETS;
        cfg.despawn_margin = 32;
        cfg.screen_stride = SCREEN_STRIDE;
        retro_projectile_pool_init(&g_bullet_pool, &cfg);
    }
    for (i = 0; i < MAX_BULLETS; i++) {
        retro_pageflip_sprite_init_vram(&g_bullet_pf[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }

    /* Enemy bullet pool + per-bullet scratch */
    {
        retro_projectile_pool_config_t cfg = {0};
        cfg.capacity = MAX_ENEMY_BULLETS;
        cfg.despawn_margin = 32;
        cfg.screen_stride = SCREEN_STRIDE;
        retro_projectile_pool_init(&g_enemy_bullet_pool, &cfg);
    }
    for (i = 0; i < MAX_ENEMY_BULLETS; i++) {
        retro_pageflip_sprite_init_vram(&g_ebullet_pf[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }

    for (i = 0; i < SWARM_SHIP_COUNT; i++) {
        retro_pageflip_sprite_init_vram(&g_swarm_pf[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }
    for (i = 0; i < DEMO_POWERUP_SLOTS; i++) {
        retro_pageflip_sprite_init_vram(&g_powerup_pf[i],
            alloc_sprite_bg_vram(), alloc_sprite_bg_vram());
    }

    if (retro_powerup_manager_init(g_powerups, g_powerup_definitions,
            sizeof(g_powerup_definitions) /
            sizeof(g_powerup_definitions[0])) != 0) {
        printf("ERROR: Could not initialize power-up manager\n");
        exit(1);
    }
    retro_powerup_manager_set_callbacks(g_powerups,
        on_powerup_collect, NULL, NULL);
    retro_powerup_manager_set_despawn_margin(g_powerups, 32);

    /* Spawn manager - reverse scroll for upward-scrolling shmup */
    retro_spawn_manager_init(&g_spawn_mgr, g_level_spawns, NUM_SPAWNS);
    retro_spawn_manager_set_spawn_callback(&g_spawn_mgr, on_enemy_spawn, NULL);
    retro_spawn_manager_set_update_callback(&g_spawn_mgr, on_enemy_update);
    retro_spawn_manager_set_reverse_scroll(&g_spawn_mgr, 1);
    retro_spawn_manager_enable(&g_spawn_mgr, 0);

    /* Shmup collision detector - bridges bullet pool + spawn + composites */
    retro_shmup_collider_init(&g_collider);
    g_collider.bullet_w = 16;
    g_collider.bullet_h = 16;
    g_collider.enemy_bullet_w = 10;
    g_collider.enemy_bullet_h = 10;
    g_collider.enemy_w  = 24;
    g_collider.enemy_h  = 24;
    g_collider.player_w = 20;
    g_collider.player_h = 24;
    g_collider.alive_state = CSTATE_ALIVE;
    g_collider.on_bullet_enemy = on_bullet_enemy_hit;
    g_collider.on_enemy_player = on_enemy_player_hit;
    g_collider.on_enemy_bullet_player = on_enemy_bullet_player_hit;

    retro_goal_init_destroy(&g_level_goals[0], 1);
    retro_goal_set_id(&g_level_goals[0], 1);
    retro_goal_set_description(&g_level_goals[0], "Destroy the enemy bomber");
    retro_level_init(&g_level, g_level_goals, 1, 1);
    retro_level_set_id(&g_level, 1);
    retro_level_start(&g_level);
}

/*============================================================================
 * INITIALIZATION - Graphics Mode, Tilemap, Camera (enters Mode X)
 *============================================================================*/
static void init_graphics(void)
{
    int i;
    int16_t world_w, world_h, max_sx, max_sy;
    int16_t cam_sx, cam_sy, pl_sx, pl_sy;

    retro_keyboard_init();
    retro_modex_init_ex(SCREEN_HEIGHT, SCREEN_STRIDE, NULL);
    retro_splitscreen_set(GAME_HEIGHT, 1);

    /* Upload palette */
    memset(g_base_palette, 0, sizeof(g_base_palette));
    memcpy(g_base_palette, g_palette_data, sizeof(g_palette_data));
    retro_palette_init(&g_palette_sys, g_base_palette);
    retro_palette_upload(&g_palette_sys);
    retro_palette_cycle_add(&g_palette_sys, 24, 4,
                            RETRO_PALETTE_CYCLE_FORWARD, 8);

    retro_text_init(&g_hud_text, retro_font_get_bios_8x8(), SCREEN_STRIDE);
    retro_text_set_color(&g_hud_text, HUD_WHITE, HUD_BG);

    /* Generate map and init tilemap */
    generate_map();
    {
        retro_modex_tilemap_config_t tc;
        memset(&tc, 0, sizeof(tc));
        tc.map_width = MAP_WIDTH;
        tc.map_height = MAP_HEIGHT;
        tc.tile_size = TILE_SIZE;
        tc.screen_width = SCREEN_WIDTH;
        tc.screen_height = GAME_HEIGHT;
        tc.screen_stride = SCREEN_STRIDE;
        tc.tile_cache_addr = g_tile_cache[0];
        tc.tile_stride = 64;
        tc.buffer_tiles_x = TILES_X;
        tc.primary_bytes = SCREEN_STRIDE;
        tc.buffer_pixel_rows = BUFFER_ROWS;
        tc.map_data = g_map;
        retro_modex_tilemap_init(&g_tilemap, &tc);
    }

    for (i = 0; i < NUM_TILES; i++)
        retro_modex_tilemap_upload_tile(&g_tilemap, i, g_tile_data[i]);

    /* Camera: shmup mode (auto-scroll Y, constrained X) */
    world_w = MAP_WIDTH * TILE_SIZE;
    world_h = MAP_HEIGHT * TILE_SIZE;
    max_sx = world_w - SCREEN_WIDTH;
    max_sy = world_h - GAME_HEIGHT;

    retro_camera_init(&g_camera, SCREEN_WIDTH, GAME_HEIGHT);
    retro_camera_set_bounds(&g_camera, 0, 0, world_w, world_h);
    retro_camera_set_mode(&g_camera, CAMERA_MODE_SHMUP);
    retro_camera_set_shmup(&g_camera, -SCROLL_SPEED_FP, 16, 0, 16, 1);

    retro_viewport_init(&g_viewport, 0, 0, SCREEN_WIDTH, GAME_HEIGHT);

    retro_camera_calc_shmup_start(&g_camera, max_sx, max_sy, 16, 16,
                                   &cam_sx, &cam_sy, &pl_sx, &pl_sy);
    retro_camera_set_position(&g_camera, cam_sx, cam_sy);
    g_player_sx = pl_sx;
    g_player_sy = pl_sy;
    g_player_wx = cam_sx + pl_sx;

    retro_camera_set_target(&g_camera, &g_player_wx, NULL);
    retro_camera_set_offset(&g_camera, 8, 0);

    retro_camera_get_shmup_scroll_fixed(&g_camera,
                                         &g_scroll_x_fp, &g_scroll_y_fp);
    g_scroll_x = (int16_t)(g_scroll_x_fp >> 8);
    g_scroll_y = (int16_t)(g_scroll_y_fp >> 8);
    retro_modex_tilemap_set_scroll_fixed(&g_tilemap,
                                          g_scroll_x_fp, g_scroll_y_fp);

    /* Fill both pages with initial tiles */
    retro_modex_tilemap_draw_initial_page(&g_tilemap, 0, &g_pageflip);
    retro_modex_tilemap_draw_initial_page(&g_tilemap, 1, &g_pageflip);
    draw_hud_background();
    draw_hud_values();
    retro_pageflip_flip(&g_pageflip, g_scroll_x, g_scroll_y);
}

/*============================================================================
 * MAIN
 *============================================================================*/
int main(void)
{
    int running = 1;
    uint16_t audio_refill_overruns = 0;

    if (!retro_require_386()) return 1;

    printf("1942 Pacific Theater - Engine Tech Demo\n");
    printf("========================================\n");
    printf("Demonstrates: pageflip, tilemap, camera, composite actors,\n");
    printf("  spawn/path, projectile pools, bullet patterns,\n");
    printf("  shmup collision, batch renderer, palette, viewport.\n\n");
    printf("Arrow keys: move, Space: fire, ESC: quit\n\n");

    g_batch_ram = (retro_sprite_batch_entry_ram_t __far *)
        _fmalloc(sizeof(*g_batch_ram) * BATCH_RAM_CAPACITY);
    g_swarm_pf = (retro_pageflip_sprite_t __far *)
        _fmalloc(sizeof(*g_swarm_pf) * SWARM_SHIP_COUNT);
    g_swarm_route_x = (int16_t __far *)
        _fmalloc(sizeof(*g_swarm_route_x) * SWARM_ROUTE_FRAMES);
    g_swarm_route_y = (int16_t __far *)
        _fmalloc(sizeof(*g_swarm_route_y) * SWARM_ROUTE_FRAMES);
    g_swarm_collision = (retro_enemy_array_t __far *)
        _fmalloc(sizeof(*g_swarm_collision));
    g_powerups = (retro_powerup_manager_t __far *)
        _fmalloc(sizeof(*g_powerups));
    g_powerup_pf = (retro_pageflip_sprite_t __far *)
        _fmalloc(sizeof(*g_powerup_pf) * DEMO_POWERUP_SLOTS);
    g_player_bank_left = (uint8_t __far *)
        _fmalloc(PLAYER_PARTS * 256U);

    if (!g_batch_ram || !g_swarm_pf || !g_swarm_route_x ||
        !g_swarm_route_y || !g_swarm_collision || !g_powerups ||
        !g_powerup_pf || !g_player_bank_left) {
        printf("ERROR: Could not allocate gameplay system state\n");
        return 1;
    }

    init_systems();
    init_audio();

    printf("Press any key to start...\n");
    getch();

    init_graphics();
    if (g_audio_ready && retro_mod_play_sfx_only() != MOD_OK) {
        retro_mod_shutdown();
        g_audio_ready = 0;
    }

    /*========================================================================
     * MAIN GAME LOOP
     * Render to the hidden page, then flip.
     * Follows the canonical shmup_pageflip pipeline:
     *   1. Input + movement
     *   2. Camera / scroll
     *   3. Fire bullets
     *   4. Update pools + spawn manager
     *   5. Shmup collision detection
     *   6. Composite actor animation
    *   7. Build sprite batch
    *   8. RAM restore, tile latch copies, RAM save/draw
    *   9. Page flip
     *  10. Commit frame state
     *========================================================================*/
    while (running) {
        int render_page = retro_pageflip_get_draw_page(&g_pageflip);
        int16_t page_scroll_y;
        int ei;
        uint16_t vram;
        uint8_t xo;

        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) { running = 0; break; }
        update_player_lifecycle();
        if (g_powerup_notice_timer > 0) g_powerup_notice_timer--;

        /*---- 1. Player movement ----*/
        if (g_player_alive && retro_key_down(KEY_LEFT) &&
            g_player_wx > g_scroll_x + 4)
            g_player_wx -= PLAYER_SPEED;
        if (g_player_alive && retro_key_down(KEY_RIGHT) &&
            g_player_wx < g_scroll_x + SCREEN_WIDTH - 36)
            g_player_wx += PLAYER_SPEED;
        if (g_player_alive && retro_key_down(KEY_UP) && g_player_sy > 4)
            g_player_sy -= 2;
        if (g_player_alive && retro_key_down(KEY_DOWN) &&
            g_player_sy < GAME_HEIGHT - 36)
            g_player_sy += 2;

        /*---- 2. Camera + scroll ----*/
        retro_camera_update(&g_camera);
        retro_camera_get_shmup_scroll_fixed(&g_camera,
                                             &g_scroll_x_fp, &g_scroll_y_fp);
        g_scroll_x = (int16_t)(g_scroll_x_fp >> 8);
        g_scroll_y = (int16_t)(g_scroll_y_fp >> 8);
        g_player_sx = g_player_wx - g_scroll_x;

        retro_modex_tilemap_set_scroll_fixed(&g_tilemap,
                                              g_scroll_x_fp, g_scroll_y_fp);
        {
            int16_t dummy;
            retro_modex_tilemap_get_scroll(&g_tilemap, &dummy, &page_scroll_y);
        }
        g_player_wy = g_player_sy + page_scroll_y;

        /*---- 3. Fire bullets ----*/
        if (g_fire_cooldown > 0) g_fire_cooldown--;
        if (g_player_alive && retro_key_down(KEY_SPACE) &&
            g_fire_cooldown == 0) {
            uint8_t fired = 0;
            if (g_weapon_level >= 2) {
                if (retro_projectile_fire(&g_bullet_pool,
                        g_player_wx + 4, g_player_wy - 8,
                        0, BULLET_SPEED, 0)) fired = 1;
                if (retro_projectile_fire(&g_bullet_pool,
                        g_player_wx + 16, g_player_wy - 8,
                        0, BULLET_SPEED, 0)) fired = 1;
            } else if (retro_projectile_fire(&g_bullet_pool,
                    g_player_wx + 8, g_player_wy - 8,
                    0, BULLET_SPEED, 0)) {
                fired = 1;
            }
            if (fired) {
                play_sfx(SFX_FIRE, 3);
            }
            g_fire_cooldown = FIRE_COOLDOWN;
        }

        /*---- 4. Update pools + spawn manager ----*/
        retro_projectile_pool_update(&g_bullet_pool,
                                      g_scroll_x, page_scroll_y);
        retro_projectile_pool_update(&g_enemy_bullet_pool,
                                      g_scroll_x, page_scroll_y);
        retro_spawn_manager_update(&g_spawn_mgr, page_scroll_y);
        update_swarm(page_scroll_y);
        retro_powerup_manager_update(g_powerups,
            g_scroll_x, page_scroll_y, SCREEN_WIDTH, GAME_HEIGHT);
        update_powerup_motion(page_scroll_y);
        if (g_player_alive) {
            retro_powerup_manager_collect(g_powerups,
                g_player_wx + 6, page_scroll_y + g_player_sy + 4,
                g_collider.player_w, g_collider.player_h);
        }

        /*---- 5. Shmup collision (brute-force AABB with callbacks) ----*/
        retro_shmup_collider_update_ex(&g_collider,
            &g_bullet_pool, &g_spawn_mgr,
            g_enemy_actors, MAX_ENEMIES,
            g_player_sx + 6, g_player_sy + 4,
            g_scroll_x, page_scroll_y);
        if (g_player_alive && g_player_invuln_timer == 0) {
            retro_shmup_collider_update_enemy_bullets_ex(
                &g_collider, &g_enemy_bullet_pool,
                g_player_sx + 6, g_player_sy + 4,
                g_scroll_x, page_scroll_y);
        }

        /*---- 6. Composite actor animation ----*/
        update_boss(page_scroll_y);
        update_composite_actors();
        if (g_game_over && retro_level_is_playing(&g_level)) {
            retro_level_force_fail(&g_level);
        } else {
            retro_level_update(&g_level);
        }
        if (retro_level_is_complete(&g_level)) g_level_complete = 1;

        /* Refill audio before the long hidden-page render phase. */
        if (g_audio_ready) retro_mod_service();

        /*==== 7. Batch build ====*/
        retro_sprite_batch_clear(&g_batch);

        /* Player sprite */
        {
            uint8_t draw_player = 0;
            uint8_t player_frame = 0;
            uint8_t explosion_frame = 0;
            int part;

            if (g_player_alive) {
                if (retro_key_down(KEY_RIGHT) && !retro_key_down(KEY_LEFT))
                    player_frame = PLAYER_FRAME_BANK_RIGHT;
                else if (retro_key_down(KEY_LEFT) && !retro_key_down(KEY_RIGHT))
                    player_frame = PLAYER_FRAME_BANK_LEFT;
                else
                    player_frame = PLAYER_FRAME_LEVEL;
                draw_player = (g_player_invuln_timer == 0 ||
                               (g_frame_counter & 4) == 0);
            } else if (g_player_explosion_timer > 0) {
                uint16_t elapsed = EXPLODE_FRAMES * EXPLODE_ANIM_SPEED -
                                   g_player_explosion_timer;
                explosion_frame = (uint8_t)(elapsed / EXPLODE_ANIM_SPEED);
                if (explosion_frame >= EXPLODE_FRAMES)
                    explosion_frame = EXPLODE_FRAMES - 1;
                draw_player = 1;
            }

            if (!draw_player) {
                for (part = 0; part < PLAYER_PARTS; part++) {
                    retro_pageflip_sprite_restore(&g_player_pf[part],
                                                   &g_batch, render_page);
                }
            } else {
                for (part = 0; part < PLAYER_PARTS; part++) {
                    uint8_t __far *sprite_ram;
                    int16_t part_x = g_player_sx + ((part & 1) ? 16 : 0);
                    int16_t part_y = g_player_sy + ((part & 2) ? 16 : 0);

                    if (g_player_alive) {
                        if (player_frame == PLAYER_FRAME_BANK_LEFT) {
                            sprite_ram = g_player_bank_left + part * 256U;
                        } else {
                            sprite_ram = &g_player_ram[player_frame][part][0];
                        }
                    } else {
                        sprite_ram = &g_enemy_combined_ram[part]
                            [ENEMY_ALIVE_FRAMES + explosion_frame][0];
                    }
                    vram = retro_pageflip_calc_sprite_vram_ex(
                        &g_pageflip, render_page, part_x, part_y,
                        g_scroll_x, page_scroll_y, &xo);
                    retro_pageflip_sprite_add(&g_player_pf[part],
                        &g_batch, render_page, vram,
                        sprite_ram, xo, 0, 0);
                }
            }
        }

        /* Enemy sprites (composite actors via batch integration) */
        {
            retro_enemy_slot_t *enemies =
                retro_spawn_manager_get_enemies(&g_spawn_mgr);
            for (ei = 0; ei < MAX_ENEMIES; ei++) {
                retro_enemy_slot_t *e = &enemies[ei];
                retro_composite_actor_t *actor = &g_enemy_actors[ei];
                int16_t actor_x, actor_y;
                int part;

                /* Inactive or dead => restore stale background only */
                if (e->state == ENEMY_STATE_INACTIVE ||
                    actor->anim_state == CSTATE_DEAD) {
                    for (part = 0; part < ENEMY_PARTS; part++) {
                        retro_composite_part_restore(actor, part,
                                                      &g_batch, render_page);
                    }
                    continue;
                }

                retro_composite_get_screen_position(actor,
                    g_scroll_x, page_scroll_y, &actor_x, &actor_y);

                /* Viewport culling */
                if (!retro_viewport_is_visible_screen(&g_viewport,
                        actor_x, actor_y, 32, 32)) {
                    for (part = 0; part < ENEMY_PARTS; part++) {
                        retro_composite_part_restore(actor, part,
                                                      &g_batch, render_page);
                    }
                    continue;
                }

                /* Each quadrant owns its clipping and page background. */
                for (part = 0; part < ENEMY_PARTS; part++) {
                    int16_t part_x = actor_x + ((part & 1) ? 16 : 0);
                    int16_t part_y = actor_y + ((part & 2) ? 16 : 0);
                    int16_t vy = part_y;
                    uint8_t ct = 0, cb = 0;

                    if (part_y + 16 <= 0 || part_y >= GAME_HEIGHT ||
                        part_x + 16 <= 0 || part_x >= SCREEN_WIDTH) {
                        retro_composite_part_restore(actor, part,
                                                      &g_batch, render_page);
                        continue;
                    }
                    if (part_y < 0) { ct = (uint8_t)(-part_y); vy = 0; }
                    if (part_y + 16 > GAME_HEIGHT)
                        cb = (uint8_t)(part_y + 16 - GAME_HEIGHT);

                    vram = retro_pageflip_calc_sprite_vram_ex(
                        &g_pageflip, render_page,
                        part_x, vy,
                        g_scroll_x, page_scroll_y, &xo);

                    retro_composite_part_add_to_batch(
                        actor, (uint8_t)part,
                        &g_batch, render_page,
                        vram, xo, ct, cb);
                }
            }
        }

        /* End-stage bomber: eight independently restored 16x16 parts. */
        if (g_boss_active) {
            int16_t actor_x, actor_y;
            int part;
            retro_composite_get_screen_position(&g_boss_actor,
                g_scroll_x, page_scroll_y, &actor_x, &actor_y);
            if (g_boss_actor.anim_state == CSTATE_DEAD) {
                for (part = 0; part < BOSS_PARTS; part++) {
                    retro_composite_part_restore(&g_boss_actor,
                        (uint8_t)part, &g_batch, render_page);
                }
            } else {
                for (part = 0; part < BOSS_PARTS; part++) {
                    int16_t part_x = actor_x + g_boss_parts[part].offset_x;
                    int16_t part_y = actor_y + g_boss_parts[part].offset_y;
                    int16_t vy = part_y;
                    uint8_t ct = 0, cb = 0;

                    if (part_y + 16 <= 0 || part_y >= GAME_HEIGHT ||
                        part_x + 16 <= 0 || part_x >= SCREEN_WIDTH) {
                        retro_composite_part_restore(&g_boss_actor,
                            (uint8_t)part, &g_batch, render_page);
                        continue;
                    }
                    if (part_y < 0) { ct = (uint8_t)(-part_y); vy = 0; }
                    if (part_y + 16 > GAME_HEIGHT)
                        cb = (uint8_t)(part_y + 16 - GAME_HEIGHT);

                    vram = retro_pageflip_calc_sprite_vram_ex(
                        &g_pageflip, render_page, part_x, vy,
                        g_scroll_x, page_scroll_y, &xo);
                    retro_composite_part_add_to_batch(&g_boss_actor,
                        (uint8_t)part, &g_batch, render_page,
                        vram, xo, ct, cb);
                }
            }
        }

        add_swarm_to_batch((uint8_t)render_page, page_scroll_y);
        add_powerups_to_batch((uint8_t)render_page, page_scroll_y);

        /* Player bullets + enemy bullets */
        add_bullets_to_batch(&g_bullet_pool, g_bullet_pf,
                             g_bullet_ram, render_page,
                             g_scroll_x, page_scroll_y);
        add_bullets_to_batch(&g_enemy_bullet_pool, g_ebullet_pf,
                             g_enemy_bullet_ram, render_page,
                             g_scroll_x, page_scroll_y);

        /*---- 8. Restore, stream, and save in one VRAM latch-copy session ----*/
        retro_sprite_batch_execute_restore_ram(&g_batch);

        modex_set_write_mode_1();
        retro_sprite_batch_execute_restore_no_mode(&g_batch);
        retro_modex_tilemap_stream_tiles_page_no_mode(
            &g_tilemap, render_page, &g_pageflip);
        retro_sprite_batch_execute_save_no_mode(&g_batch);
        modex_restore_write_mode_0();

        retro_sprite_batch_execute_save_ram(&g_batch);
        retro_sprite_batch_execute_draw(&g_batch);

        /*---- 9. Show the completed page ----*/
        retro_pageflip_flip(&g_pageflip, g_scroll_x, page_scroll_y);
        retro_palette_update(&g_palette_sys);
        update_hud();

        /* Presentation is complete; spend foreground time on audio now. */
        if (g_audio_ready) retro_mod_service();

        /*---- 10. Commit frame state ----*/
        {
            int ce;
            for (ce = 0; ce < MAX_ENEMIES; ce++)
                retro_composite_commit(&g_enemy_actors[ce], render_page);
            if (g_boss_active)
                retro_composite_commit(&g_boss_actor, render_page);
        }
        retro_projectile_pool_commit(&g_bullet_pool);
        retro_projectile_pool_commit(&g_enemy_bullet_pool);
        retro_modex_tilemap_commit_frame_page(&g_tilemap, render_page);
        g_frame_counter++;
    }

    /* Stop hardware callbacks and restore text mode before heap teardown so
     * any runtime diagnostics remain readable. */
    if (g_audio_ready) {
        audio_refill_overruns = retro_mod_get_refill_overruns();
        retro_mod_stop();
    }
    retro_keyboard_shutdown();
    retro_modex_shutdown();
    if (g_audio_ready) {
        retro_mod_shutdown();
        g_audio_ready = 0;
    }
    if (g_fire_pcm) { _ffree(g_fire_pcm); g_fire_pcm = NULL; }
    if (g_explode_pcm) { _ffree(g_explode_pcm); g_explode_pcm = NULL; }
    if (g_batch_ram) { _ffree(g_batch_ram); g_batch_ram = NULL; }
    if (g_swarm_pf) { _ffree(g_swarm_pf); g_swarm_pf = NULL; }
    if (g_swarm_route_x) { _ffree(g_swarm_route_x); g_swarm_route_x = NULL; }
    if (g_swarm_route_y) { _ffree(g_swarm_route_y); g_swarm_route_y = NULL; }
    if (g_swarm_collision) {
        _ffree(g_swarm_collision);
        g_swarm_collision = NULL;
    }
    if (g_powerups) { _ffree(g_powerups); g_powerups = NULL; }
    if (g_powerup_pf) { _ffree(g_powerup_pf); g_powerup_pf = NULL; }
    if (g_player_bank_left) {
        _ffree(g_player_bank_left);
        g_player_bank_left = NULL;
    }
    if (audio_refill_overruns != 0) {
        printf("Audio refill overruns: %u\n", audio_refill_overruns);
    }
    printf("Done.\n");
    fflush(stdout);
    {
        union REGS regs;
        regs.w.ax = 0x4C00;
        int86(0x21, &regs, &regs);
    }
    return 0;
}
