/*
 * path_test.c - Simple test for the keyframe path system
 * 
 * Tests:
 * - 1 enemy following a keyframe path
 * - Enemy shoots bullets every second at the player
 * - Player can move and shoot
 * - Proper bullet spawn positions from enemy sprite
 * 
 * Controls:
 *   Arrow keys / WASD - Move ship
 *   Space / Z         - Fire
 *   ESC               - Exit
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
#include "retro/vram_assets.h"
#include "retro/path.h"

/*============================================================================
 * SCREEN CONSTANTS
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    256
#define TILE_SIZE        16
#define TILES_X          24
#define MAP_WIDTH        22
#define MAP_HEIGHT       100
#define BUFFER_PIXEL_ROWS 256
#define BUFFER_TILE_ROWS  16

/*============================================================================
 * VRAM LAYOUT
 *============================================================================*/
#define TILE_CACHE_COL   96
#define TILE_CACHE       0x0060
#define TILE_STRIDE_B    64
#define CACHE_START_COL  136
#define CACHE_END_COL    256
#define TILE_COLS        0
#define SPRITE_COLS      120
#define SCRATCH_COLS     0
#define SCRATCH_BASE     (TILE_CACHE + 16 * SCREEN_STRIDE)
#define SCRATCH_SPACING  4

/*============================================================================
 * GAMEPLAY CONSTANTS
 *============================================================================*/
#define PLAYER_SPEED     4
#define BULLET_SPEED     8
#define MAX_BULLETS      8
#define FIRE_COOLDOWN    8
#define ENEMY_BULLET_SPEED 4
#define ENEMY_FIRE_RATE  120     /* 2 seconds at 60fps */

/*============================================================================
 * TILE INDICES
 *============================================================================*/
#define T_SPACE_DARK     0
#define T_SPACE_STARS1   1
#define T_SPACE_STARS2   2
#define T_SPACE_STARS3   3
#define T_NEBULA_BLUE1   4
#define T_NEBULA_BLUE2   5
#define T_NEBULA_PURPLE1 6
#define T_NEBULA_PURPLE2 7
#define T_STAR_CLUSTER   8
#define T_NEBULA_MIX     9
#define NUM_TILES        10

/*============================================================================
 * PALETTE
 *============================================================================*/
static const uint8_t g_palette[768] = {
    /* 0: Deep space black */
    0, 0, 2,
    /* 1-7: Space background gradients */
    0, 0, 3,   0, 0, 4,   0, 1, 5,   1, 1, 6,   1, 2, 7,   2, 2, 8,   2, 3, 9,
    /* 8-15: Stars */
    12, 12, 14,  18, 18, 22,  26, 28, 32,  36, 38, 44,
    52, 54, 58,  58, 60, 62,  62, 63, 63,  63, 63, 63,
    /* 16-31: Blue nebula */
    0, 0, 6,    0, 1, 9,    0, 2, 12,   1, 4, 16,
    2, 6, 20,   3, 9, 25,   4, 12, 30,  6, 16, 36,
    8, 20, 42,  12, 26, 48, 16, 32, 52, 22, 38, 56,
    28, 44, 58, 36, 50, 60, 44, 56, 62, 54, 60, 63,
    /* 32-47: Purple nebula */
    4, 0, 6,    7, 0, 10,   10, 1, 14,  14, 2, 19,
    18, 3, 24,  23, 5, 30,  28, 8, 36,  34, 12, 42,
    40, 16, 48, 46, 22, 52, 50, 28, 56, 54, 36, 58,
    57, 44, 60, 59, 52, 61, 61, 58, 62, 63, 62, 63,
    /* 48-63: Warm colors */
    63, 63, 50,  63, 60, 40,  63, 56, 32,  63, 50, 24,
    60, 44, 20,  55, 38, 16,  48, 32, 12,  40, 26, 10,
    8, 10, 14,   12, 14, 20,  16, 20, 28,  22, 26, 36,
    28, 34, 44,  36, 42, 52,  44, 50, 58,  52, 56, 62,
    /* 64-79: Player ship (cyan) */
    0, 6, 10,   0, 10, 16,   2, 16, 24,   6, 24, 34,
    12, 34, 44,  20, 44, 52,  30, 52, 58,  42, 58, 62,
    54, 62, 63,  63, 63, 63,  40, 50, 56,  28, 38, 46,
    16, 24, 32,  8, 14, 22,   4, 8, 14,    2, 4, 8,
    /* 80-95: Boss/enemy colors (red) */
    10, 2, 2,    16, 4, 4,    24, 8, 6,    32, 12, 8,
    40, 18, 12,  48, 24, 16,  54, 32, 22,  58, 40, 28,
    60, 48, 36,  62, 54, 44,  63, 58, 50,  63, 60, 54,
    56, 44, 32,  50, 36, 24,  44, 28, 16,  38, 22, 10,
    /* 96-127: More colors */
    16, 14, 20,  24, 20, 30,  32, 28, 40,  42, 38, 50,
    52, 48, 58,  58, 54, 60,  62, 58, 62,  56, 52, 58,
    48, 44, 52,  40, 38, 46,  32, 30, 38,  24, 24, 30,
    18, 18, 24,  12, 12, 18,  8, 8, 12,    4, 4, 8,
    63, 32, 16,  63, 40, 24,  63, 48, 32,  63, 54, 42,
    60, 28, 12,  55, 24, 8,   48, 20, 6,   40, 16, 4,
    32, 12, 2,   24, 8, 1,    18, 6, 0,    12, 4, 0,
    8, 2, 0,     5, 1, 0,     3, 0, 0,     1, 0, 0,
    /* 128-143: Exhaust flames */
    63, 63, 63,  63, 63, 52,  63, 60, 40,  63, 54, 28,
    63, 46, 18,  63, 38, 10,  60, 30, 6,   55, 24, 4,
    48, 18, 2,   40, 14, 1,   32, 10, 0,   24, 6, 0,
    16, 4, 2,    10, 2, 4,    6, 1, 4,     3, 0, 3,
    /* 144-159: Blue flame */
    63, 63, 63,  52, 58, 63,  40, 50, 63,  28, 42, 63,
    18, 34, 60,  12, 26, 55,  8, 20, 48,   4, 14, 40,
    2, 10, 32,   1, 6, 24,    0, 4, 18,    0, 2, 12,
    2, 1, 8,     4, 0, 6,     3, 0, 4,     2, 0, 2,
    /* 160-175: Green nebula */
    0, 6, 4,     0, 10, 6,    1, 16, 10,   2, 22, 14,
    4, 30, 20,   8, 38, 26,   14, 46, 34,  22, 52, 42,
    32, 56, 50,  42, 60, 56,  52, 62, 60,  58, 63, 62,
    48, 58, 54,  38, 50, 46,  28, 42, 36,  18, 32, 26,
    /* 176-191: Warm nebula */
    8, 2, 0,     14, 4, 0,    22, 8, 1,    32, 14, 2,
    44, 22, 4,   54, 32, 8,   60, 44, 16,  63, 54, 28,
    63, 60, 42,  63, 62, 54,  60, 56, 48,  54, 48, 40,
    46, 40, 32,  38, 32, 24,  28, 24, 18,  20, 16, 12,
    /* 192-207: Grey metals */
    8, 8, 10,    14, 14, 18,  22, 22, 28,  32, 32, 40,
    42, 44, 50,  52, 54, 58,  60, 61, 62,  63, 63, 63,
    56, 56, 58,  48, 48, 52,  40, 40, 44,  32, 32, 36,
    24, 24, 28,  18, 18, 22,  12, 12, 16,  8, 8, 10,
    /* 208-223: Twinkling */
    20, 22, 28,  28, 32, 40,  38, 44, 52,  50, 56, 60,
    63, 63, 63,  63, 63, 58,  63, 60, 50,  58, 54, 44,
    50, 46, 38,  42, 40, 34,  34, 34, 30,  28, 28, 26,
    22, 22, 24,  18, 18, 20,  14, 14, 16,  10, 10, 12,
    /* 224-239: Enemy ships */
    32, 8, 8,    44, 12, 12,  56, 20, 16,  63, 32, 24,
    63, 44, 36,  63, 54, 48,  56, 46, 40,  48, 38, 32,
    40, 30, 26,  32, 24, 20,  26, 18, 16,  20, 14, 12,
    16, 10, 8,   12, 8, 6,    8, 5, 4,     5, 3, 2,
    /* 240-255: UI/effects (bright yellow for bullets) */
    63, 63, 48,  63, 55, 32,  63, 45, 20,  63, 35, 10,
    0, 63, 0,    0, 48, 0,    0, 32, 0,    0, 16, 0,
    0, 63, 63,   0, 48, 63,   0, 32, 48,   0, 16, 32,
    63, 0, 63,   48, 0, 48,   32, 0, 32,   16, 0, 16
};

/*============================================================================
 * PLAYER SHIP SPRITE (16x16)
 *============================================================================*/
static const uint8_t g_sprite_player[16][16] = {
    {0, 0, 0, 0, 0, 0, 0,72,72, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,71,73,73,71, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,70,72,74,74,72,70, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,69,71,73,75,75,73,71,69, 0, 0, 0, 0},
    {0, 0, 0,68,70,72,74,76,76,74,72,70,68, 0, 0, 0},
    {0, 0,67,69,71,73,75,77,77,75,73,71,69,67, 0, 0},
    {0,66,68,70,72,74,76,78,78,76,74,72,70,68,66, 0},
    {65,67,69,71,73,75,77,79,79,77,75,73,71,69,67,65},
    {64,66,68,70,72,74,76,78,78,76,74,72,70,68,66,64},
    {0,65,67,69,71,73,75,77,77,75,73,71,69,67,65, 0},
    {0, 0,66,68,70,72,74,76,76,74,72,70,68,66, 0, 0},
    {0, 0, 0,67,69,71,73,75,75,73,71,69,67, 0, 0, 0},
    {0, 0, 0, 0,68,70,72,74,74,72,70,68, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,69,71,73,73,71,69, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,70,72,72,70, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0,71,71, 0, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * ENEMY SHIP SPRITE (16x16)
 *============================================================================*/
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

/*============================================================================
 * BULLET SPRITE (16x16 - small centered projectile)
 *============================================================================*/
static const uint8_t g_sprite_bullet[16][16] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,144,144, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,144,145,145,144, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,144,145,146,146,145,144, 0, 0, 0, 0, 0, 0},
    {0, 0, 0,144,145,146,147,147,146,145,144, 0, 0, 0, 0, 0},
    {0, 0, 0,144,145,146,147,147,146,145,144, 0, 0, 0, 0, 0},
    {0, 0, 0,144,145,146,147,147,146,145,144, 0, 0, 0, 0, 0},
    {0, 0, 0,144,145,146,147,147,146,145,144, 0, 0, 0, 0, 0},
    {0, 0, 0, 0,144,145,146,146,145,144, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0,144,145,145,144, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0,144,144, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * ENEMY BULLET SPRITE (16x16 - bright yellow/orange plasma)
 *============================================================================*/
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

/*============================================================================
 * SIMPLE TILE GRAPHICS
 *============================================================================*/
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
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,11,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,13,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,10,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
};

/*============================================================================
 * GLOBAL STATE
 *============================================================================*/
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;
static uint8_t g_map[MAP_WIDTH * MAP_HEIGHT];
static retro_modex_tilemap_t g_tilemap;
static retro_viewport_t g_viewport;
static retro_camera_t g_camera;
static vram_assets_t g_assets;
static retro_actor_t g_player_actor;
static retro_actor_t g_enemy_actor;
static uint8_t g_running = 1;
static uint8_t g_fire_cooldown = 0;
static retro_projectile_pool_t g_bullet_pool;
static retro_projectile_pool_t g_enemy_bullet_pool;

/* VRAM cache addresses */
static uint16_t g_player_cache;
static uint16_t g_enemy_cache;
static uint16_t g_bullet_cache;
static uint16_t g_enemy_bullet_cache;
static uint16_t g_player_scratch;
static uint16_t g_enemy_scratch;
static uint16_t g_bullet_scratch_base;
static uint16_t g_enemy_bullet_scratch_base;

/* Enemy path and state */
static retro_path_t g_enemy_path;
static uint8_t g_enemy_fire_timer = 0;

/*============================================================================
 * ENEMY PATH DEFINITION
 * Enemy enters from top-right, curves left, then swoops down
 * Times are in frames (60 fps = 1 second)
 *============================================================================*/
static const retro_path_keyframe_t g_enemy_keyframes[] = {
    /* Start off-screen top-right */
    { 280, -20, 0 },
    /* Move to upper-right area */
    { 240, 40, 60 },
    /* Curve to center-top */
    { 160, 60, 120 },
    /* Sweep to left side */
    { 80, 80, 180 },
    /* Curve back to center */
    { 160, 100, 240 },
    /* Move down-right */
    { 220, 140, 300 },
    /* Exit bottom-right */
    { 280, 220, 360 }
};
#define NUM_ENEMY_KEYFRAMES (sizeof(g_enemy_keyframes) / sizeof(g_enemy_keyframes[0]))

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
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, SCREEN_STRIDE / 2);
}

static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/*============================================================================
 * HELPER FUNCTIONS
 *============================================================================*/

static void upload_palette(void)
{
    uint16_t i;
    outp(0x3C8, 0);
    for (i = 0; i < 768; i++) {
        outp(0x3C9, g_palette[i]);
    }
}

static void upload_sprite(uint16_t cache_offset, const uint8_t *sprite_data)
{
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x01);
    _fmemcpy(g_vram + cache_offset, sprite_data, 320);
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

static void generate_simple_map(void)
{
    uint16_t x, y;
    uint16_t seed = 12345;
    
    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            seed = (seed * 25173 + 13849) & 0xFFFF;
            g_map[y * MAP_WIDTH + x] = ((seed >> 8) < 30) ? T_SPACE_STARS1 : T_SPACE_DARK;
        }
    }
}

/*============================================================================
 * MAIN
 *============================================================================*/
int main(void)
{
    retro_modex_tilemap_config_t config;
    int16_t max_scroll_x, max_scroll_y;
    uint16_t i;
    int16_t player_x, player_y;
    const uint8_t *tiles[NUM_TILES];
    
    /* Initialize keyboard */
    retro_keyboard_init();
    
    /* Initialize Mode X */
    modex_init();
    upload_palette();
    
    /* Set up tiles */
    tiles[T_SPACE_DARK] = (const uint8_t *)tile_space_dark;
    tiles[T_SPACE_STARS1] = (const uint8_t *)tile_stars1;
    for (i = 2; i < NUM_TILES; i++) {
        tiles[i] = (const uint8_t *)tile_space_dark;
    }
    
    /* Initialize VRAM assets */
    retro_vram_assets_init(&g_assets, VRAM_MODE_STRIDED, 
                           SCREEN_STRIDE, CACHE_START_COL, CACHE_END_COL);
    retro_vram_assets_configure_regions(&g_assets, TILE_COLS, SPRITE_COLS, SCRATCH_COLS);
    
    /* Upload sprites to VRAM cache */
    {
        #define SPRITE_BASE  (TILE_CACHE + 64 * SCREEN_STRIDE)
        
        g_player_cache = SPRITE_BASE;
        modex_upload_sprite_16x16_strided(g_player_cache, g_sprite_player, 0, SCREEN_STRIDE);
        
        g_enemy_cache = SPRITE_BASE + 20;
        modex_upload_sprite_16x16_strided(g_enemy_cache, g_sprite_enemy, 0, SCREEN_STRIDE);
        
        g_bullet_cache = SPRITE_BASE + 40;
        modex_upload_sprite_16x16_strided(g_bullet_cache, g_sprite_bullet, 0, SCREEN_STRIDE);
        
        g_enemy_bullet_cache = SPRITE_BASE + 60;
        modex_upload_sprite_16x16_strided(g_enemy_bullet_cache, g_sprite_enemy_bullet, 0, SCREEN_STRIDE);
    }
    
    /* Allocate scratch slots */
    g_player_scratch = SCRATCH_BASE;
    g_enemy_scratch = SCRATCH_BASE + SCRATCH_SPACING;
    g_bullet_scratch_base = SCRATCH_BASE + 2 * SCRATCH_SPACING;
    g_enemy_bullet_scratch_base = SCRATCH_BASE + 10 * SCRATCH_SPACING;
    
    /* Initialize player bullet pool */
    {
        retro_projectile_pool_config_t bullet_config;
        bullet_config.capacity = MAX_BULLETS;
        bullet_config.scratch_base = g_bullet_scratch_base;
        bullet_config.sprite_cache = g_bullet_cache;
        bullet_config.sprite_stride = 20;
        bullet_config.screen_stride = SCREEN_STRIDE;
        bullet_config.sprite_width = 16;
        bullet_config.sprite_height = 16;
        bullet_config.despawn_margin = 32;
        bullet_config.strided_mode = 1;
        bullet_config.src_stride = SCREEN_STRIDE;
        retro_projectile_pool_init(&g_bullet_pool, &bullet_config);
    }
    
    /* Initialize enemy bullet pool */
    {
        retro_projectile_pool_config_t enemy_bullet_config;
        enemy_bullet_config.capacity = MAX_BULLETS;
        enemy_bullet_config.scratch_base = g_enemy_bullet_scratch_base;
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
    
    /* Generate map */
    generate_simple_map();
    
    /* Configure tilemap */
    config.map_width = MAP_WIDTH;
    config.map_height = MAP_HEIGHT;
    config.tile_size = TILE_SIZE;
    config.screen_width = SCREEN_WIDTH;
    config.screen_height = SCREEN_HEIGHT;
    config.screen_stride = SCREEN_STRIDE;
    config.tile_cache_addr = TILE_CACHE;
    config.tile_stride = TILE_STRIDE_B;
    config.buffer_tiles_x = TILES_X;
    config.primary_bytes = SCREEN_STRIDE;
    config.buffer_pixel_rows = BUFFER_PIXEL_ROWS;
    config.map_data = g_map;
    
    retro_modex_tilemap_init(&g_tilemap, &config);
    retro_modex_tilemap_get_max_scroll(&g_tilemap, &max_scroll_x, &max_scroll_y);
    
    /* Upload tiles */
    for (i = 0; i < NUM_TILES; i++) {
        retro_modex_tilemap_upload_tile(&g_tilemap, i, tiles[i]);
    }
    
    /* Initialize viewport */
    retro_viewport_init(&g_viewport, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    
    /* Initialize camera - static for this test */
    retro_camera_init(&g_camera, SCREEN_WIDTH, SCREEN_HEIGHT);
    retro_camera_set_bounds(&g_camera, 0, 0, max_scroll_x, max_scroll_y);
    retro_camera_set_mode(&g_camera, CAMERA_MODE_MANUAL);
    g_camera.x = 0;
    g_camera.y = max_scroll_y / 2;  /* Start in middle of map */
    
    /* Initialize player */
    player_x = SCREEN_WIDTH / 2 - 8;
    player_y = SCREEN_HEIGHT - 40;
    retro_actor_init(&g_player_actor, player_x, player_y, 16, 16, g_player_scratch);
    
    /* Initialize enemy actor */
    retro_actor_init(&g_enemy_actor, 0, 0, 16, 16, g_enemy_scratch);
    
    /* Initialize enemy path */
    retro_path_init(&g_enemy_path, g_enemy_keyframes, NUM_ENEMY_KEYFRAMES, RETRO_PATH_LOOP);
    
    /* Initial tilemap draw */
    retro_modex_tilemap_set_scroll(&g_tilemap, g_camera.x, g_camera.y);
    retro_modex_tilemap_draw_initial(&g_tilemap);
    retro_modex_tilemap_apply_scroll(&g_tilemap);
    
    /*========================================================================
     * MAIN GAME LOOP
     *========================================================================*/
    while (g_running) {
        retro_actor_update_t player_action;
        retro_actor_update_t enemy_action;
        uint16_t player_vram, enemy_vram;
        uint8_t x_offset;
        int16_t enemy_x, enemy_y;
        uint8_t tiles_streamed;
        
        /* Poll keyboard */
        retro_keyboard_update();
        
        if (retro_key_down(KEY_ESC)) {
            g_running = 0;
            break;
        }
        
        /*--------------------------------------------------------------------
         * PLAYER INPUT
         *--------------------------------------------------------------------*/
        if (retro_key_down(KEY_LEFT) || retro_key_down(KEY_A)) {
            player_x -= PLAYER_SPEED;
        }
        if (retro_key_down(KEY_RIGHT) || retro_key_down(KEY_D)) {
            player_x += PLAYER_SPEED;
        }
        if (retro_key_down(KEY_UP) || retro_key_down(KEY_W)) {
            player_y -= PLAYER_SPEED;
        }
        if (retro_key_down(KEY_DOWN) || retro_key_down(KEY_S)) {
            player_y += PLAYER_SPEED;
        }
        
        /* Clamp to screen */
        if (player_x < 0) player_x = 0;
        if (player_x > SCREEN_WIDTH - 16) player_x = (SCREEN_WIDTH - 16) & ~3;
        if (player_y < 0) player_y = 0;
        if (player_y > SCREEN_HEIGHT - 16) player_y = SCREEN_HEIGHT - 16;
        
        /* Fire bullets */
        if (g_fire_cooldown > 0) g_fire_cooldown--;
        if ((retro_key_down(KEY_SPACE) || retro_key_down(KEY_Z)) && g_fire_cooldown == 0) {
            /* Fire from center-top of player sprite */
            int16_t bullet_x = player_x + g_camera.x;       /* World coords */
            int16_t bullet_y = (player_y - 8) + g_camera.y;
            retro_projectile_fire(&g_bullet_pool, bullet_x, bullet_y, 0, -BULLET_SPEED, 0);
            g_fire_cooldown = FIRE_COOLDOWN;
        }
        
        /*--------------------------------------------------------------------
         * UPDATE ENEMY PATH
         *--------------------------------------------------------------------*/
        retro_path_update(&g_enemy_path);
        retro_path_get_position(&g_enemy_path, &enemy_x, &enemy_y);
        
        /* Update enemy actor position */
        g_enemy_actor.world_x = enemy_x + g_camera.x;
        g_enemy_actor.world_y = enemy_y + g_camera.y;
        
        /*--------------------------------------------------------------------
         * ENEMY SHOOTING - Fire every ~1 second when on screen
         *--------------------------------------------------------------------*/
        if (g_enemy_fire_timer > 0) {
            g_enemy_fire_timer--;
        }
        /* Only fire if enemy is on screen */
        if (enemy_x >= -16 && enemy_x < SCREEN_WIDTH &&
            enemy_y >= -16 && enemy_y < SCREEN_HEIGHT) {
            if (g_enemy_fire_timer == 0) {
                /* Fire bullet from center-bottom of enemy sprite (world coords) */
                int16_t bullet_x = enemy_x + g_camera.x + 4;   /* Center of sprite */
                int16_t bullet_y = enemy_y + g_camera.y + 16;  /* Bottom of sprite */
                retro_projectile_fire(&g_enemy_bullet_pool, bullet_x, bullet_y, 
                                      0, ENEMY_BULLET_SPEED, 0);
                g_enemy_fire_timer = ENEMY_FIRE_RATE;
            }
        }
        
        /*--------------------------------------------------------------------
         * UPDATE BULLETS
         *--------------------------------------------------------------------*/
        retro_projectile_pool_update(&g_bullet_pool, g_camera.x, g_camera.y);
        retro_projectile_pool_update(&g_enemy_bullet_pool, g_camera.x, g_camera.y);
        
        /*--------------------------------------------------------------------
         * UPDATE ACTORS
         *--------------------------------------------------------------------*/
        g_player_actor.world_x = player_x + g_camera.x;
        g_player_actor.world_y = player_y + g_camera.y;
        
        retro_viewport_set_position(&g_viewport, g_camera.x, g_camera.y);
        
        /* Calculate VRAM addresses */
        player_vram = retro_modex_tilemap_calc_sprite_vram(&g_tilemap,
                          g_player_actor.world_x, g_player_actor.world_y, &x_offset);
        player_action = retro_actor_update_visibility_ex(&g_player_actor, &g_viewport, player_vram);
        
        enemy_vram = retro_modex_tilemap_calc_sprite_vram(&g_tilemap,
                          g_enemy_actor.world_x, g_enemy_actor.world_y, &x_offset);
        enemy_action = retro_actor_update_visibility_ex(&g_enemy_actor, &g_viewport, enemy_vram);
        
        /*--------------------------------------------------------------------
         * WAIT FOR VBLANK
         *--------------------------------------------------------------------*/
        retro_vga_wait_vsync();
        
        /* Apply scroll */
        retro_modex_tilemap_apply_scroll(&g_tilemap);
        retro_modex_tilemap_stream_tiles(&g_tilemap);
        tiles_streamed = retro_modex_tilemap_tiles_streamed(&g_tilemap);
        
        /*--------------------------------------------------------------------
         * RENDER PHASE
         *--------------------------------------------------------------------*/
        {
            /* PHASE 1: RESTORE backgrounds */
            retro_projectile_pool_restore(&g_bullet_pool, tiles_streamed);
            retro_projectile_pool_restore(&g_enemy_bullet_pool, tiles_streamed);
            
            if (g_player_actor.was_visible && 
                (player_action == ACTOR_UPDATE_MOVE || player_action == ACTOR_UPDATE_RESTORE)) {
                modex_restore_bg_aligned_strided(g_player_actor.vram_addr, g_player_scratch,
                                                  SCREEN_STRIDE, SCREEN_STRIDE);
            }
            
            if (g_enemy_actor.was_visible &&
                (enemy_action == ACTOR_UPDATE_MOVE || enemy_action == ACTOR_UPDATE_RESTORE)) {
                modex_restore_bg_aligned_strided(g_enemy_actor.vram_addr, g_enemy_scratch,
                                                  SCREEN_STRIDE, SCREEN_STRIDE);
            }
            
            /* PHASE 2: SAVE new backgrounds */
            if (enemy_action == ACTOR_UPDATE_DRAW || enemy_action == ACTOR_UPDATE_MOVE) {
                modex_save_bg_aligned_strided(enemy_vram, g_enemy_scratch,
                                               SCREEN_STRIDE, SCREEN_STRIDE);
                g_enemy_actor.vram_addr = enemy_vram;
            }
            
            if (player_action == ACTOR_UPDATE_DRAW || player_action == ACTOR_UPDATE_MOVE) {
                modex_save_bg_aligned_strided(player_vram, g_player_scratch,
                                               SCREEN_STRIDE, SCREEN_STRIDE);
                g_player_actor.vram_addr = player_vram;
            }
            
            retro_projectile_pool_save(&g_bullet_pool, &g_tilemap, g_camera.x, g_camera.y);
            retro_projectile_pool_save(&g_enemy_bullet_pool, &g_tilemap, g_camera.x, g_camera.y);
            
            /* PHASE 3: DRAW sprites (back to front) */
            if (enemy_action == ACTOR_UPDATE_DRAW || enemy_action == ACTOR_UPDATE_MOVE) {
                modex_sprite_blit_aligned_strided(enemy_vram, g_enemy_cache,
                                                   SCREEN_STRIDE, SCREEN_STRIDE);
            }
            
            if (player_action == ACTOR_UPDATE_DRAW || player_action == ACTOR_UPDATE_MOVE) {
                modex_sprite_blit_aligned_strided(player_vram, g_player_cache,
                                                   SCREEN_STRIDE, SCREEN_STRIDE);
            }
            
            /* Draw bullets on top */
            retro_projectile_pool_draw(&g_bullet_pool, g_camera.x, g_camera.y);
            retro_projectile_pool_draw(&g_enemy_bullet_pool, g_camera.x, g_camera.y);
        }
        
        /*--------------------------------------------------------------------
         * COMMIT FRAME STATE
         *--------------------------------------------------------------------*/
        retro_actor_commit_ex(&g_player_actor, &g_viewport);
        retro_actor_commit_ex(&g_enemy_actor, &g_viewport);
        retro_modex_tilemap_commit_frame(&g_tilemap);
    }
    
    /* Cleanup */
    retro_keyboard_shutdown();
    modex_shutdown();
    
    printf("Path Test Demo - Keyframe-based enemy movement\n");
    printf("Controls: Arrows/WASD=move, Space/Z=fire, ESC=exit\n");
    printf("Enemy follows a looping path and fires every second\n");
    
    return 0;
}
