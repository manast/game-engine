/*
 * test_tilemap.c - Reference implementation for SMOOTH SCROLLING
 * 
 * ============================================================================
 * THIS CODE ACHIEVES SMOOTH SCROLLING - DO NOT MODIFY THE LOOP ORDER!
 * ============================================================================
 * 
 * The scrolling in this demo is smooth both horizontally and vertically.
 * The critical order of operations in the main loop is:
 * 
 *   1. retro_keyboard_update()           - Poll input (fast, no blocking)
 *   2. retro_modex_tilemap_set_scroll()  - Calculate new scroll position
 *   3. retro_vga_wait_vsync()            - Wait for vertical blanking period
 *   4. retro_modex_tilemap_apply_scroll()- Apply CRTC registers (MUST be in VBLANK!)
 *   5. retro_modex_tilemap_stream_tiles()- Draw new tiles (off-screen, safe)
 * 
 * WHY THIS WORKS:
 * - VBLANK wait prevents screen tearing
 * - Hardware scroll (CRTC Start Address + Pel Pan) is instant
 * - Tile streaming happens AFTER scroll, so new tiles are off-screen
 * - Direct keyboard polling via INT 9h gives responsive input
 * 
 * DO NOT:
 * - Stream tiles before retro_vga_wait_vsync() - causes visible popping
 * - Apply scroll outside VBLANK - causes tearing
 * - Use kbhit()/getch() - causes input lag and missed keys
 * ============================================================================
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "retro/modex_tilemap.h"
#include "retro/keyboard.h"
#include "retro/vga.h"
#include "retro/viewport.h"
#include "retro/actor.h"
#include "retro/modex_sprite_blit.h"
#include "retro/modex.h"              /* For palette functions */
#include "retro/animation.h"          /* Animation system */
#include "retro/collision.h"          /* Collision detection */
#include "retro/camera.h"             /* Camera system */
#include "retro/projectile.h"         /* Projectile pool system */
#include "retro/debug.h"              /* Debug visualization */
#include "retro/entity.h"             /* Entity lifecycle */
#include "retro/level.h"              /* Level and goal system */

/* Screen constants */
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    168     /* 84 primary + 84 mirror */
#define TILE_SIZE        16
#define TILES_X          21      /* Buffer width in tiles */
#define PRIMARY_BYTES    84      /* 21 tiles × 4 bytes */

/* Map dimensions - bigger for scrolling test */
#define MAP_WIDTH        60      /* 960 pixels */
#define MAP_HEIGHT       20      /* 320 pixels */

/* VRAM Layout */
#define TILE_CACHE       0xF800  /* Top of VRAM - 12 tiles */
#define TILE_STRIDE_B    64      /* Bytes per cached tile */

/* Sprite VRAM layout */
#define SPRITE_CACHE     0xE800  /* Below tile cache */
#define SPRITE_STRIDE    320     /* Bytes per 16x16 sprite (interleaved mask) */
#define BG_SCRATCH       0xD400  /* Background save area */

/* Animation frame VRAM offsets (each frame is 320 bytes) */
#define SPRITE_FRAME_0   (SPRITE_CACHE)
#define SPRITE_FRAME_1   (SPRITE_CACHE + 320)
#define SPRITE_FRAME_2   (SPRITE_CACHE + 640)
#define SPRITE_FRAME_3   (SPRITE_CACHE + 960)
#define SPRITE_FRAME_4   (SPRITE_CACHE + 1280)  /* Idle breathing frame */
#define NUM_ANIM_FRAMES  5

/* Extra sprite caches */
#define PLAYER_FRAMES_BYTES   (NUM_ANIM_FRAMES * SPRITE_STRIDE)
#define PLAYER_DEATH_FRAME    (SPRITE_CACHE + PLAYER_FRAMES_BYTES)
#define PLAYER_TOTAL_BYTES    (PLAYER_FRAMES_BYTES + SPRITE_STRIDE)

#define BULLET_CACHE          (SPRITE_CACHE + PLAYER_TOTAL_BYTES)
#define ENEMY_CACHE           (BULLET_CACHE + SPRITE_STRIDE)
#define ENEMY_DEATH_CACHE     (ENEMY_CACHE + SPRITE_STRIDE)

/* Player sprite index */
#define PLAYER_SPRITE_IDX 0

/* Tile indices */
#define T_SKY            0
#define T_GRASS_TOP      1
#define T_DIRT           2
#define T_CHECKER        3
#define NUM_TILES        4

/* Scroll speed */
#define SCROLL_SPEED     4

/* Physics - keep speeds < tile size to prevent tunneling */
#define GRAVITY          1
#define JUMP_VELOCITY    8
#define PLAYER_SPEED     2
#define MAX_FALL_SPEED   6

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Tilemap state */
static retro_modex_tilemap_t g_tilemap;

/* Simple map data - sky with grass at bottom */
static uint8_t g_map[MAP_HEIGHT * MAP_WIDTH];

/* Collision tile map - matches visual map */
static uint8_t g_collision_map[MAP_HEIGHT * MAP_WIDTH];
static retro_collision_t g_collision;
static retro_collision_box_t g_player_box;
static int16_t g_player_vel_y = 0;  /* Vertical velocity for jumping/falling */

/*============================================================================
 * TILE GRAPHICS - Simple test patterns
 *============================================================================*/

/* Sky - solid blue */
static const uint8_t tile_sky[16][16] = {
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
};

/* Grass top - green with lighter tops */
static const uint8_t tile_grass_top[16][16] = {
    { 2, 3, 3, 2, 3, 3, 2, 3, 3, 2, 3, 2, 3, 3, 2, 3},
    { 3, 2, 2, 3, 2, 2, 3, 2, 2, 3, 2, 3, 2, 2, 3, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2}
};

/* Dirt - brown */
static const uint8_t tile_dirt[16][16] = {
    { 4, 4, 4, 5, 4, 4, 5, 4, 4, 4, 5, 4, 4, 5, 4, 4},
    { 4, 5, 4, 4, 4, 5, 4, 4, 5, 4, 4, 4, 5, 4, 4, 4},
    { 5, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 5, 4, 4, 4, 5},
    { 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 5, 4},
    { 4, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 5, 4, 4},
    { 5, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 5, 4, 4, 4},
    { 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 5},
    { 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4},
    { 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4},
    { 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5},
    { 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 5, 4, 4, 5, 4},
    { 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 5, 4, 4},
    { 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 5, 4, 4, 4},
    { 5, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 5, 4, 4, 4, 5},
    { 4, 4, 4, 4, 4, 5, 4, 4, 4, 4, 5, 4, 4, 5, 4, 4},
    { 4, 5, 4, 5, 4, 4, 4, 4, 5, 4, 4, 4, 5, 4, 4, 4}
};

/* Checker pattern - for visibility testing */
static const uint8_t tile_checker[16][16] = {
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6},
    { 7, 7, 7, 7, 6, 6, 6, 6, 7, 7, 7, 7, 6, 6, 6, 6}
};

/* Pointer table for tiles */
static const uint8_t (*tiles[NUM_TILES])[16] = {
    tile_sky,
    tile_grass_top,
    tile_dirt,
    tile_checker
};

/*============================================================================
 * CHARACTER SPRITE - Cute Knight with proper walk animation
 * 
 * Palette usage:
 *   0 = transparent
 *   8 = skin tone
 *   9 = dark blue (armor shadow)
 *  10 = white (eyes, armor highlight)
 *  11 = bright blue (armor main)
 *  12 = red (plume/cape)
 *  13 = dark brown (boots)
 *  14 = yellow (visor/gold trim)
 * 
 * NOTE: The plume is ASYMMETRIC (shifted right) so you can verify
 * horizontal mirroring is working - when facing left, the plume
 * appears on the opposite side!
 *============================================================================*/

/* Frame 0: Idle / Standing - asymmetric plume on right side */
static const uint8_t sprite_frame0[16][16] = {
    { 0, 0, 0, 0, 0, 0,12,12,12,12,12, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 9,11,11,11, 9, 9,12, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,14,14,14,14,14,14,14, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8,10, 8, 8, 8,10, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8, 8, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,10,11,11,11,10,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 9,11,11,11,11,11, 9, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 8, 8, 9, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9,13,13, 9,13,13, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9,13,13, 9,13,13, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0,13,13,13, 0,13,13,13, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 9, 9, 0, 9, 9, 9, 0, 0, 0, 0, 0}
};

/* Frame 1: Walk - Right leg forward - asymmetric plume */
static const uint8_t sprite_frame1[16][16] = {
    { 0, 0, 0, 0, 0, 0,12,12,12,12,12, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 9,11,11,11, 9, 9,12, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,14,14,14,14,14,14,14, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8,10, 8, 8, 8,10, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8, 8, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 9,11,11,11,11,11,11,11,11,11, 9, 0, 0, 0},
    { 0, 0, 9,11,11,10,11,11,11,10,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 9,11,11,11,11,11, 9, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0,13,13, 8, 9, 8,13,13, 0, 0, 0, 0, 0},
    { 0, 0, 0,13,13, 9, 0, 9, 0, 9,13,13, 0, 0, 0, 0},
    { 0, 0,13,13, 9, 0, 0, 9, 0, 0, 9,13,13, 0, 0, 0},
    { 0, 0, 9, 9, 0, 0, 0, 9, 0, 0, 0, 9, 9, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0}
};

/* Frame 2: Walk - Passing position (legs together) - asymmetric plume */
static const uint8_t sprite_frame2[16][16] = {
    { 0, 0, 0, 0, 0, 0,12,12,12,12,12, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 9,11,11,11, 9, 9,12, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,14,14,14,14,14,14,14, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8,10, 8, 8, 8,10, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8, 8, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,10,11,11,11,10,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 9,11,11,11,11,11, 9, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 8,13,13,13, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 9,13,13,13, 9, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 9,13,13,13, 9, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,13,13, 0,13,13, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 9, 9, 0, 9, 9, 0, 0, 0, 0, 0, 0}
};

/* Frame 3: Walk - Left leg forward - asymmetric plume */
static const uint8_t sprite_frame3[16][16] = {
    { 0, 0, 0, 0, 0, 0,12,12,12,12,12, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 9,11,11,11, 9, 9,12, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9,14,14,14,14,14,14,14, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8,10, 8, 8, 8,10, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8, 8, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11,11, 9, 0, 0, 0},
    { 0, 0, 0, 0, 9,10,11,11,11,10,11,11, 9, 0, 0, 0},
    { 0, 0, 0, 9,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 9,11,11,11,11,11, 9, 9, 0, 0, 0, 0},
    { 0, 0, 0, 0,13,13, 8, 9, 8,13,13, 0, 0, 0, 0, 0},
    { 0, 0, 0,13,13, 9, 0, 9, 0, 9,13,13, 0, 0, 0, 0},
    { 0,13,13, 9, 0, 0, 0, 9, 0, 0, 9,13,13, 0, 0, 0},
    { 0, 9, 9, 0, 0, 0, 0, 9, 0, 0, 0, 9, 9, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Frame 4: Idle breathing - slightly raised - asymmetric plume */
static const uint8_t sprite_frame4[16][16] = {
    { 0, 0, 0, 0, 0,12,12,12,12,12,12, 0, 0, 0, 0, 0},
    { 0, 0, 0, 9, 9,11,11,11,11, 9, 9,12, 0, 0, 0, 0},
    { 0, 0, 9,11,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 9,14,14,14,14,14,14,14,14, 9, 0, 0, 0, 0},
    { 0, 0, 9, 8,10, 8, 8, 8, 8,10, 8, 9, 0, 0, 0, 0},
    { 0, 0, 9, 8, 8, 8, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8, 8, 8, 8, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 9,11,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 9,11,10,11,11,11,11,10,11, 9, 0, 0, 0, 0},
    { 0, 0, 9,11,11,11,11,11,11,11,11, 9, 0, 0, 0, 0},
    { 0, 0, 9, 9,11,11,11,11,11,11, 9, 9, 0, 0, 0, 0},
    { 0, 0, 0, 9, 8, 8, 8, 9, 8, 8, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9,13,13, 9,13,13, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9,13,13, 9,13,13, 9, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0,13,13,13, 0,13,13,13, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 9, 9, 9, 0, 9, 9, 9, 0, 0, 0, 0, 0}
};

/* Sprite frame pointer table for upload */
static const uint8_t (*sprite_frames[NUM_ANIM_FRAMES])[16] = {
    sprite_frame0,
    sprite_frame1,
    sprite_frame2,
    sprite_frame3,
    sprite_frame4
};

/* VRAM addresses for each animation frame */
static const uint16_t frame_vram_addrs[NUM_ANIM_FRAMES] = {
    SPRITE_FRAME_0,
    SPRITE_FRAME_1,
    SPRITE_FRAME_2,
    SPRITE_FRAME_3,
    SPRITE_FRAME_4
};

/*============================================================================
 * BULLET SYSTEM - Now using engine's projectile pool
 *============================================================================*/

/* Bullet constants */
#define MAX_BULLETS      4       /* Maximum active bullets */
#define BULLET_SPEED     6       /* Pixels per frame */
#define FIRE_COOLDOWN    12      /* Frames between shots */

/* Bullet VRAM layout (after player animation frames) */
#define BULLET_BG_START  (BG_SCRATCH + 64)  /* After player's bg slot (64 bytes) */

/*============================================================================
 * ENEMY SYSTEM
 *============================================================================*/

#define MAX_ENEMIES      4       /* Maximum active enemies */
#define ENEMY_SPEED      1       /* Pixels per frame (slower than player) */
#define ENEMY_PATROL_DIST 64     /* Pixels to patrol before turning */

/* Enemy VRAM layout (after bullet sprite) */
#define ENEMY_BG_START   (BULLET_BG_START + (MAX_BULLETS * 64))  /* After bullet bg slots */

/* Enemy structure - uses retro_entity_t for lifecycle management */
typedef struct {
    retro_entity_t entity;          /* Entity lifecycle (health, death) */
    retro_actor_t actor;            /* Actor for rendering */
    retro_collision_box_t box;      /* Collision box */
    int16_t start_x;                /* Patrol start position */
    int8_t direction;               /* 1=right, -1=left */
    uint16_t scratch_addr;          /* Background save slot */
    uint16_t next_vram_addr;        /* VRAM addr for upcoming draw */
    retro_actor_update_t render_action; /* Cached render action */
} enemy_t;

/* Enemy instances */
static enemy_t g_enemies[MAX_ENEMIES];
static uint8_t g_enemy_count = 0;

/* Projectile pool instance - replaces manual bullet_t array */
static retro_projectile_pool_t g_projectile_pool;
static uint8_t g_fire_cooldown = 0;
static int8_t g_player_facing = 1;  /* 1=right, -1=left */

/* Input state for single-action keys (prevents autofire when interrupts are disabled) */
static uint8_t g_jump_consumed = 0;   /* Set when jump triggers, cleared when key released */
static uint8_t g_fire_consumed = 0;   /* Set when fire triggers, cleared when key released */

/* Bullet sprite - 16x16 with small projectile in center */
static const uint8_t bullet_sprite[16][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0,14,14, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0,14,12,12,14, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,14,12,15,15,12,14, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,14,12,15,15,12,14, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,14,12,15,15,12,14, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,14,12,15,15,12,14, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0,14,12,12,14, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0,14,14, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Animation definitions */
static retro_anim_def_t g_anim_idle;
static retro_anim_def_t g_anim_walk;

/* Animation player for the character */
static retro_anim_player_t g_player_anim;

/* Actor state */
static retro_actor_t g_player;
static retro_viewport_t g_viewport;

/* Sprite VRAM addresses */
static uint16_t g_player_vram = 0;      /* Current VRAM position */
static uint16_t g_player_scratch = 0;   /* Background save slot */

/* Enemy sprite - Simple slime/blob creature */
static const uint8_t enemy_sprite[16][16] = {
    { 0, 0, 0, 0, 0, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 4, 2, 2, 2, 2, 2, 2, 4, 0, 0, 0, 0},
    { 0, 0, 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0, 0, 0},
    { 0, 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0, 0},
    { 0, 0, 4, 2,15,15, 2, 2, 2,15,15, 2, 2, 4, 0, 0},
    { 0, 4, 2, 2,15, 0, 2, 2, 2,15, 0, 2, 2, 2, 4, 0},
    { 0, 4, 2, 2,15,15, 2, 2, 2,15,15, 2, 2, 2, 4, 0},
    { 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0},
    { 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0},
    { 0, 4, 2, 2, 2, 6, 6, 6, 6, 6, 2, 2, 2, 2, 4, 0},
    { 0, 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0, 0},
    { 0, 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0, 0},
    { 0, 0, 0, 4, 2, 2, 2, 2, 2, 2, 2, 2, 4, 0, 0, 0},
    { 0, 0, 0, 0, 4, 4, 2, 2, 2, 2, 4, 4, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 4, 4, 4, 4, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* Enemy death sprite - Splat/explosion effect */
static const uint8_t enemy_death_sprite[16][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0},
    { 0, 0, 0, 2, 0, 0, 4, 0, 0, 4, 0, 0, 2, 0, 0, 0},
    { 0, 0, 2, 0, 0, 4, 2, 4, 4, 2, 4, 0, 0, 2, 0, 0},
    { 0, 0, 0, 0, 4, 2, 2, 2, 2, 2, 2, 4, 0, 0, 0, 0},
    { 0, 2, 0, 4, 2, 2, 4, 2, 2, 4, 2, 2, 4, 0, 2, 0},
    { 0, 0, 4, 2, 2, 4, 0, 4, 4, 0, 4, 2, 2, 4, 0, 0},
    { 0, 0, 0, 4, 2, 2, 4, 0, 0, 4, 2, 2, 4, 0, 0, 0},
    { 0, 0, 0, 4, 2, 2, 4, 0, 0, 4, 2, 2, 4, 0, 0, 0},
    { 0, 0, 4, 2, 2, 4, 0, 4, 4, 0, 4, 2, 2, 4, 0, 0},
    { 0, 2, 0, 4, 2, 2, 4, 2, 2, 4, 2, 2, 4, 0, 2, 0},
    { 0, 0, 0, 0, 4, 2, 2, 2, 2, 2, 2, 4, 0, 0, 0, 0},
    { 0, 0, 2, 0, 0, 4, 2, 4, 4, 2, 4, 0, 0, 2, 0, 0},
    { 0, 0, 0, 2, 0, 0, 4, 0, 0, 4, 0, 0, 2, 0, 0, 0},
    { 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * PLAYER STATE
 *============================================================================*/

/* Player entity for lifecycle management */
static retro_entity_t g_player_entity;

/*============================================================================
 * LEVEL SYSTEM
 *============================================================================*/

/* Goal IDs */
#define GOAL_ID_KILL_ENEMIES  1
#define GOAL_ID_REACH_EXIT    2
#define GOAL_ID_SURVIVE       3

/* Exit zone location (right side of map) */
#define EXIT_ZONE_X    ((MAP_WIDTH - 3) * TILE_SIZE)
#define EXIT_ZONE_Y    (10 * TILE_SIZE)
#define EXIT_ZONE_W    (2 * TILE_SIZE)
#define EXIT_ZONE_H    (3 * TILE_SIZE)

static retro_goal_t g_goals[3];
static retro_level_t g_level;
static uint8_t g_level_complete_shown = 0;

/*============================================================================
 * ENEMY FUNCTIONS
 *============================================================================*/

/* Spawn an enemy at the given world position */
static int spawn_enemy(int16_t x, int16_t y)
{
    int i;
    enemy_t *e;
    retro_entity_config_t ent_cfg;
    
    if (g_enemy_count >= MAX_ENEMIES) {
        return -1;  /* Pool full */
    }
    
    /* Find a dead slot */
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (retro_entity_is_dead(&g_enemies[i].entity)) {
            e = &g_enemies[i];
            
            /* Initialize entity: 1 health, 20-frame death animation */
            ent_cfg.max_health = 1;
            ent_cfg.death_timer_frames = 20;
            ent_cfg.invincible_frames = 0;
            ent_cfg.flash_rate = 0;
            ent_cfg.death_mode = ENTITY_DEATH_REMOVE;
            retro_entity_init_ex(&e->entity, &ent_cfg);
            
            /* Initialize actor */
            retro_actor_init(&e->actor, x, y, 16, 16, 0);
            
            /* Initialize collision box - enemies collide with player bullets */
            retro_collision_box_init(&e->box, x, y, 14, 14,
                                      COLLISION_LAYER_ENEMY,
                                      COLLISION_LAYER_BULLET);
            retro_collision_add(&g_collision, &e->box);
            
            e->start_x = x;
            e->direction = 1;  /* Start moving right */
            e->scratch_addr = ENEMY_BG_START + (i * 64);
            e->next_vram_addr = 0;   /* No pending draw yet */
            e->render_action = ACTOR_UPDATE_NONE;
            
            g_enemy_count++;
            return i;
        }
    }
    
    return -1;
}

/* Update all enemies (AI and physics) */
static void update_enemies(void)
{
    int i;
    enemy_t *e;
    int16_t dx;
    
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &g_enemies[i];
        
        /* Update entity lifecycle (handles death timer) */
        if (retro_entity_update(&e->entity)) {
            /* Entity just transitioned to DEAD - decrement count */
            g_enemy_count--;
        }
        
        /* Skip dead enemies */
        if (retro_entity_is_dead(&e->entity)) {
            continue;
        }
        
        /* Skip dying enemies (death animation playing, no movement) */
        if (retro_entity_is_dying(&e->entity)) {
            continue;
        }
        
        /* Simple patrol AI - only when alive */
        dx = e->direction * ENEMY_SPEED;
        e->actor.world_x += dx;
        
        /* Reverse direction at patrol boundaries */
        if (e->actor.world_x > e->start_x + ENEMY_PATROL_DIST) {
            e->direction = -1;
            e->actor.world_x = e->start_x + ENEMY_PATROL_DIST;
        } else if (e->actor.world_x < e->start_x - ENEMY_PATROL_DIST) {
            e->direction = 1;
            e->actor.world_x = e->start_x - ENEMY_PATROL_DIST;
        }
        
        /* Sync collision box with actor */
        e->box.aabb.x = e->actor.world_x + 1;  /* Slightly smaller hitbox */
        e->box.aabb.y = e->actor.world_y + 1;
        retro_collision_update(&g_collision, &e->box);
    }
}

/* Kill an enemy (called when bullet hits) */
static void kill_enemy(enemy_t *e)
{
    if (!retro_entity_can_take_damage(&e->entity)) {
        return;  /* Already dead or dying */
    }
    
    /* Kill the entity - starts death animation */
    retro_entity_kill(&e->entity);
    
    /* Remove from collision immediately so player can't hit dying enemy */
    retro_collision_remove(&g_collision, &e->box);
    
    /* Update kill goal progress */
    retro_goal_add_progress(&g_goals[0], 1);
}

/* Check bullet-enemy collisions */
static void check_bullet_enemy_collisions(void)
{
    int i, j;
    retro_projectile_t *proj;
    enemy_t *e;
    int16_t overlap_x, overlap_y;
    retro_aabb_t bullet_aabb;
    
    for (i = 0; i < (int)g_projectile_pool.capacity; i++) {
        proj = &g_projectile_pool.projectiles[i];
        
        if (!proj->active) {
            continue;
        }
        
        /* Create AABB for bullet (small centered hitbox) */
        bullet_aabb.x = proj->x + 4;
        bullet_aabb.y = proj->y + 4;
        bullet_aabb.width = 8;
        bullet_aabb.height = 8;
        
        for (j = 0; j < MAX_ENEMIES; j++) {
            e = &g_enemies[j];
            
            /* Only hit enemies that can take damage */
            if (!retro_entity_can_take_damage(&e->entity)) {
                continue;
            }
            
            /* Check collision */
            if (retro_aabb_intersects_ex(&bullet_aabb, &e->box.aabb,
                                          &overlap_x, &overlap_y)) {
                /* Hit! Kill enemy and despawn bullet */
                kill_enemy(e);
                proj->active = 0;
                g_projectile_pool.active_count--;
                break;  /* Bullet can only hit one enemy */
            }
        }
    }
}

/* Check player-enemy collisions (player takes damage on contact) */
static void check_player_enemy_collisions(void)
{
    int i;
    enemy_t *e;
    int16_t overlap_x, overlap_y;
    
    /* Skip if player can't take damage */
    if (!retro_entity_can_take_damage(&g_player_entity)) {
        return;
    }
    
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &g_enemies[i];
        
        /* Only alive enemies can hurt player */
        if (!retro_entity_is_alive(&e->entity)) {
            continue;
        }
        
        /* Check collision with player */
        if (retro_aabb_intersects_ex(&g_player_box.aabb, &e->box.aabb,
                                      &overlap_x, &overlap_y)) {
            /* Player hit! Apply damage (will trigger death since health=1) */
            retro_entity_damage(&g_player_entity, 1);
            return;  /* Only need to detect first hit */
        }
    }
}

/* Prepare enemy visibility + VRAM addresses using actor helper logic */
static void enemies_prepare_render(const retro_viewport_t *viewport)
{
    int i;
    enemy_t *e;
    
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &g_enemies[i];
        
        /* Dead enemies only need a one-time restore if they were visible */
        if (retro_entity_is_dead(&e->entity)) {
            if (e->actor.was_visible && e->actor.vram_addr != 0) {
                e->render_action = ACTOR_UPDATE_RESTORE;
                e->next_vram_addr = e->actor.vram_addr;
                e->actor.state = ACTOR_EXITING;
            } else {
                e->render_action = ACTOR_UPDATE_NONE;
                e->actor.state = ACTOR_HIDDEN;
            }
            continue;
        }
        
        {
            uint8_t x_offset;
            uint16_t new_vram = retro_modex_tilemap_calc_sprite_vram(&g_tilemap,
                                        e->actor.world_x,
                                        e->actor.world_y,
                                        &x_offset);
            e->actor.x_offset = x_offset;
            e->next_vram_addr = new_vram;
            e->render_action = retro_actor_update_visibility_ex(&e->actor,
                                                                 viewport,
                                                                 new_vram);
        }
    }
}

/* Restore all enemy backgrounds (Phase 1) */
static void enemies_restore_backgrounds(void)
{
    int i;
    enemy_t *e;
    
    /* Restore in reverse order (last drawn = first restored) */
    for (i = MAX_ENEMIES - 1; i >= 0; i--) {
        e = &g_enemies[i];
        
        /* Restore if we need to erase the old sprite position.
         * Unlike tiles, the saved background is always valid because
         * it was captured AFTER tile streaming in the previous frame.
         */
        if ((e->render_action == ACTOR_UPDATE_MOVE ||
             e->render_action == ACTOR_UPDATE_RESTORE) &&
            e->actor.vram_addr != 0) {
            modex_restore_bg_aligned(e->actor.vram_addr, e->scratch_addr, SCREEN_STRIDE);
        }
    }
}

/* Save all enemy backgrounds (Phase 2) */
static void enemies_save_backgrounds(void)
{
    int i;
    enemy_t *e;
    
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &g_enemies[i];
        
        if (e->render_action != ACTOR_UPDATE_DRAW &&
            e->render_action != ACTOR_UPDATE_MOVE) {
            continue;
        }
        
        modex_save_bg_aligned(e->next_vram_addr, e->scratch_addr, SCREEN_STRIDE);
    }
}

/* Draw all enemies (Phase 3) */
static void enemies_draw(void)
{
    int i;
    enemy_t *e;
    uint16_t sprite_src;
    
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &g_enemies[i];
        
        if (e->render_action != ACTOR_UPDATE_DRAW &&
            e->render_action != ACTOR_UPDATE_MOVE) {
            continue;
        }
        
        /* Select sprite: death splat for dying enemies, normal for alive */
        if (retro_entity_is_dying(&e->entity)) {
            sprite_src = ENEMY_DEATH_CACHE;
        } else {
            sprite_src = ENEMY_CACHE;
        }
        
        modex_sprite_blit_aligned(e->next_vram_addr, sprite_src, SCREEN_STRIDE);
        e->actor.vram_addr = e->next_vram_addr;
    }
}

/* Commit enemy actor states */
static void enemies_commit(void)
{
    int i;
    enemy_t *e;
    
    for (i = 0; i < MAX_ENEMIES; i++) {
        e = &g_enemies[i];
        retro_actor_commit_ex(&e->actor, &g_viewport);
        if (retro_entity_is_dead(&e->entity) &&
            e->render_action == ACTOR_UPDATE_RESTORE) {
            e->actor.vram_addr = 0;
        }
    }
}

/*============================================================================
 * MODE X INITIALIZATION (copied from working code)
 *============================================================================*/

static void modex_init(void)
{
    /* Set Mode 13h first via BIOS */
    union REGS regs;
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Disable Chain-4 (enable planar mode) */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Clear all VRAM (now 256KB accessible) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);  /* All planes */
    _fmemset(g_vram, 0, 0xFFFF);
    
    /* Disable doubleword mode (bit 6) and enable byte mode (bit 6 off) */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    
    /* Enable byte mode in Mode Control (bit 6 = 0) */
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set stride to 168 bytes (84 in CRTC terms, since it's stride/2) */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, 84);  /* 168/2 = 84 */
}

/*============================================================================
 * PALETTE - Using engine's retro_modex_palette_* functions
 *============================================================================*/

/* Game palette: RGB triplets (values 0-63 for VGA DAC) */
static const uint8_t g_game_palette[16 * 3] = {
    /* 0: Black / Transparent */   0,  0,  0,
    /* 1: Sky blue */             24, 40, 56,
    /* 2: Grass green */          16, 40, 16,
    /* 3: Light grass */          32, 56, 32,
    /* 4: Brown (dirt) */         32, 20,  8,
    /* 5: Light brown */          40, 28, 12,
    /* 6: Light gray (checker) */ 48, 48, 48,
    /* 7: Dark gray (checker) */  24, 24, 24,
    /* 8: Skin tone */            56, 44, 36,
    /* 9: Dark blue (armor shadow) */ 12, 16, 32,
    /* 10: White (eyes/highlight)*/ 63, 63, 63,
    /* 11: Bright blue (armor) */ 24, 36, 56,
    /* 12: Red (plume/cape) */    56, 16, 16,
    /* 13: Dark brown (boots) */  24, 16, 12,
    /* 14: Yellow (visor/gold) */ 56, 52, 24,
    /* 15: Magenta (debug) */     63,  0, 63
};

static void setup_palette(void)
{
    retro_modex_palette_set_range(0, 16, g_game_palette);
}

/*============================================================================
 * GENERATE MAP - with variation for scroll testing
 *============================================================================*/

static void generate_map(void)
{
    int x, y;
    
    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            /* Vary ground height based on x position */
            int ground_y = 12 + (x / 10) % 4;  /* Ground height varies 12-15 */
            
            if (y < ground_y - 1) {
                /* Sky - no collision */
                g_map[y * MAP_WIDTH + x] = T_SKY;
                g_collision_map[y * MAP_WIDTH + x] = TILE_COLLISION_NONE;
            } else if (y == ground_y - 1) {
                /* Grass top - platform (can jump through from below) */
                g_map[y * MAP_WIDTH + x] = T_GRASS_TOP;
                g_collision_map[y * MAP_WIDTH + x] = TILE_COLLISION_PLATFORM;
            } else if (y < ground_y + 2) {
                /* Dirt - solid */
                g_map[y * MAP_WIDTH + x] = T_DIRT;
                g_collision_map[y * MAP_WIDTH + x] = TILE_COLLISION_SOLID;
            } else {
                /* Checker at bottom - solid */
                g_map[y * MAP_WIDTH + x] = T_CHECKER;
                g_collision_map[y * MAP_WIDTH + x] = TILE_COLLISION_SOLID;
            }
        }
    }
}

/*============================================================================
 * SPRITE UPLOAD - Use engine function from modex_sprite_blit.h
 * modex_upload_sprite_16x16(vram_addr, sprite[16][16], transparent_color)
 *============================================================================*/
#define upload_sprite_to_vram(sprite, addr) modex_upload_sprite_16x16((addr), (sprite), 0)

/*============================================================================
 * SPRITE RENDERING - Using aligned mode (4-pixel boundary) for speed
 * 
 * The sprite blit functions are from retro/modex_sprite_blit.h
 * VRAM address calculation is now handled by the engine:
 *   retro_modex_tilemap_calc_sprite_vram()
 *============================================================================*/

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    retro_modex_tilemap_config_t config;
    retro_projectile_pool_config_t proj_config;
    retro_collision_config_t col_config;
    int i;
    int16_t max_scroll_x, max_scroll_y;
    int running = 1;
    int player_moving = 0;
    retro_move_result_t move_result = {0};  /* Zero-init to prevent jump on first frame */
    int was_in_air = 0;  /* Track if player was airborne (for landing shake) */
    
    /* Camera state */
    retro_camera_t camera;
    
    /* Sprite state */
    uint16_t sprite_src;
    retro_actor_update_t update_action;
    
    /* Animation frame indices for VRAM cache positions (0-4)
     * Frames: 0=idle, 1=walk_right_foot, 2=passing, 3=walk_left_foot, 4=breathing
     * 
     * Walk cycle uses 4 frames for smooth motion:
     *   Frame 1 -> 0 -> 3 -> 0 (stride, plant, stride, plant)
     * This creates a natural walking rhythm at a readable speed.
     */
    static const uint16_t idle_frames[] = {0, 0, 0, 4, 4, 4, 4, 0};  /* Slow breathing */
    static const uint16_t walk_frames[] = {1, 0, 3, 0};  /* 4-frame walk cycle */
    
    /* Initialize Mode X */
    modex_init();
    setup_palette();
    
    /* Initialize keyboard handler - MUST call shutdown before exit! */
    retro_keyboard_init();
    
    /* Generate simple map */
    generate_map();
    
    /* Initialize collision system
     * Note: cell_size is for the spatial grid (sprite-vs-sprite).
     * Use 32 to keep grid within 40x26 limit (60 tiles / 2 = 30 cells).
     * Tile collision uses tile_size independently.
     */
    col_config.world_width = MAP_WIDTH * TILE_SIZE;
    col_config.world_height = MAP_HEIGHT * TILE_SIZE;
    col_config.cell_size = 32;  /* Larger cells to fit grid limit */
    col_config.tile_collision_map = g_collision_map;
    col_config.tile_map_width = MAP_WIDTH;
    col_config.tile_map_height = MAP_HEIGHT;
    col_config.tile_size = TILE_SIZE;
    if (retro_collision_init(&g_collision, &col_config) != 0) {
        /* Fallback to text mode and print error */
        union REGS regs;
        regs.w.ax = 0x0003;
        int86(0x10, &regs, &regs);
        printf("ERROR: Failed to initialize collision system!\n");
        printf("Grid would be %dx%d, max is 40x26\n",
               (MAP_WIDTH * TILE_SIZE + 31) / 32,
               (MAP_HEIGHT * TILE_SIZE + 31) / 32);
        return 1;
    }
    
    /* Initialize viewport */
    retro_viewport_init(&g_viewport, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    
    /* Initialize camera - follows player with platformer mode (ground-locked Y) */
    retro_camera_init(&camera, SCREEN_WIDTH, SCREEN_HEIGHT);
    retro_camera_set_bounds(&camera, 0, 0, 
                            MAP_WIDTH * TILE_SIZE, 
                            MAP_HEIGHT * TILE_SIZE);
    retro_camera_set_target(&camera, &g_player.world_x, &g_player.world_y);
    retro_camera_set_offset(&camera, -8, -8);  /* Center 16x16 sprite */
    retro_camera_set_mode(&camera, CAMERA_MODE_PLATFORMER);
    retro_camera_set_smooth_speed(&camera, 10);  /* Responsive but smooth */
    
    /* Initialize player actor - place in center of world */
    retro_actor_init(&g_player, 160, 100, 16, 16, PLAYER_SPRITE_IDX);
    g_player_scratch = BG_SCRATCH;  /* First scratch slot */
    
    /* Initialize player entity (lifecycle: 1 health, 60-frame death, flash rate 2) */
    {
        retro_entity_config_t player_cfg;
        player_cfg.max_health = 1;
        player_cfg.death_timer_frames = 60;   /* 1 second at 60fps */
        player_cfg.invincible_frames = 0;
        player_cfg.flash_rate = 2;            /* Flash every 4 frames during death */
        player_cfg.death_mode = ENTITY_DEATH_RESPAWN;
        retro_entity_init_ex(&g_player_entity, &player_cfg);
        retro_entity_set_spawn(&g_player_entity, 160, 100);
    }
    
    /* Initialize player collision box (same position/size as actor) */
    retro_collision_box_init(&g_player_box, 160, 100, 16, 16, 
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    
    /* Upload all animation frames to VRAM cache */
    for (i = 0; i < NUM_ANIM_FRAMES; i++) {
        upload_sprite_to_vram(sprite_frames[i], frame_vram_addrs[i]);
    }
    
    /* Upload bullet sprite to VRAM cache */
    upload_sprite_to_vram(bullet_sprite, BULLET_CACHE);
    
    /* Upload enemy sprites to VRAM cache */
    upload_sprite_to_vram(enemy_sprite, ENEMY_CACHE);
    upload_sprite_to_vram(enemy_death_sprite, ENEMY_DEATH_CACHE);
    
    /* Initialize enemies (all start as dead via entity system) */
    for (i = 0; i < MAX_ENEMIES; i++) {
        /* Init entity with dead state so spawn_enemy finds empty slots */
        retro_entity_init(&g_enemies[i].entity, 1, 0);
        g_enemies[i].entity.state = ENTITY_STATE_DEAD;
    }
    
    /* Spawn enemies at ground level (ground_y varies 12-15 tiles, use 11*16=176 to be on grass) */
    spawn_enemy(300, 11 * 16);   /* Right of player start */
    spawn_enemy(500, 11 * 16);   /* Further right */
    spawn_enemy(700, 10 * 16);   /* Higher platform area */
    
    /* Initialize level with goals */
    /* Goal 1: Kill all 3 enemies (required) */
    retro_goal_init_kill(&g_goals[0], 3);
    retro_goal_set_id(&g_goals[0], GOAL_ID_KILL_ENEMIES);
    retro_goal_set_description(&g_goals[0], "Kill 3 enemies");
    
    /* Goal 2: Reach the exit zone (required) */
    retro_goal_init_reach(&g_goals[1], EXIT_ZONE_X, EXIT_ZONE_Y, EXIT_ZONE_W, EXIT_ZONE_H);
    retro_goal_set_id(&g_goals[1], GOAL_ID_REACH_EXIT);
    retro_goal_set_description(&g_goals[1], "Reach the exit");
    
    /* Goal 3: Survive for 30 seconds (optional bonus) */
    retro_goal_init_survive(&g_goals[2], 60 * 30);
    retro_goal_set_id(&g_goals[2], GOAL_ID_SURVIVE);
    retro_goal_set_required(&g_goals[2], 0);  /* Optional */
    retro_goal_set_description(&g_goals[2], "Survive 30 seconds");
    
    /* Level: need 2 of 3 goals (kill enemies + reach exit, or survive + one of them) */
    retro_level_init(&g_level, g_goals, 3, 2);
    retro_level_set_id(&g_level, 1);
    retro_level_start(&g_level);
    
    /* Initialize projectile pool */
    proj_config.capacity = MAX_BULLETS;
    proj_config.scratch_base = BULLET_BG_START;
    proj_config.sprite_cache = BULLET_CACHE;
    proj_config.sprite_stride = SPRITE_STRIDE;  /* Same format as player sprites */
    proj_config.screen_stride = SCREEN_STRIDE;
    proj_config.sprite_width = 16;
    proj_config.sprite_height = 16;
    proj_config.despawn_margin = 32;
    retro_projectile_pool_init(&g_projectile_pool, &proj_config);
    
    /* Initialize animation definitions */
    /* Idle: breathing cycle - slow and subtle */
    retro_anim_def_init(&g_anim_idle, idle_frames, 8, 12, ANIM_MODE_LOOP);
    
    /* Walk: 4 frames at 12 ticks per frame (~5 fps at 60Hz)
     * This gives a readable, classic platformer walk speed.
     * Total cycle = 48 ticks = ~0.8 seconds per full walk cycle.
     */
    retro_anim_def_init(&g_anim_walk, walk_frames, 4, 12, ANIM_MODE_LOOP);
    
    /* Initialize animation player with idle animation */
    retro_anim_player_init(&g_player_anim, &g_anim_idle);
    retro_anim_player_play(&g_player_anim);
    
    /* Set initial sprite source */
    sprite_src = frame_vram_addrs[retro_anim_player_get_frame(&g_player_anim)];
    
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
    config.primary_bytes = PRIMARY_BYTES;
    config.map_data = g_map;
    
    /* Initialize tilemap */
    retro_modex_tilemap_init(&g_tilemap, &config);
    
    /* Get max scroll values */
    retro_modex_tilemap_get_max_scroll(&g_tilemap, &max_scroll_x, &max_scroll_y);
    
    /* Upload tiles to VRAM cache */
    for (i = 0; i < NUM_TILES; i++) {
        retro_modex_tilemap_upload_tile(&g_tilemap, i, tiles[i]);
    }
    
    /* Draw initial screen of tiles */
    retro_modex_tilemap_draw_initial(&g_tilemap);
    
    /* Snap camera to player's initial position */
    retro_camera_snap_to_target(&camera);
    retro_modex_tilemap_set_scroll(&g_tilemap, camera.x, camera.y);
    retro_viewport_set_position(&g_viewport, camera.x, camera.y);
    
    /* Apply scroll */
    retro_modex_tilemap_apply_scroll(&g_tilemap);
    
    /* Main loop - WASD to move, ESC to quit, camera follows player */
    while (running) {
        /* Update keyboard state (once per frame) */
        retro_keyboard_update();
        
        /* Check for ESC to quit */
        if (retro_key_down(KEY_ESC)) {
            running = 0;
            continue;
        }
        
        /* TAB: Toggle debug visualization mode */
        if (retro_key_pressed(KEY_TAB)) {
            if (retro_debug_is_enabled(RETRO_DEBUG_VISUAL)) {
                retro_debug_disable(RETRO_DEBUG_VISUAL);
                /* Flash white briefly to confirm debug OFF */
                outp(0x3C8, 1); outp(0x3C9, 63); outp(0x3C9, 63); outp(0x3C9, 63);
            } else {
                retro_debug_enable(RETRO_DEBUG_VISUAL);
                /* Flash cyan briefly to confirm debug ON */
                outp(0x3C8, 1); outp(0x3C9, 0); outp(0x3C9, 63); outp(0x3C9, 63);
            }
        }
        
        /* Arrow keys: toggle camera mode (for demo purposes) */
        if (retro_key_pressed(KEY_UP)) {
            /* Cycle through camera modes */
            retro_camera_mode_t mode = camera.mode;
            if (mode == CAMERA_MODE_PLATFORMER) {
                retro_camera_set_mode(&camera, CAMERA_MODE_SMOOTH);
            } else if (mode == CAMERA_MODE_SMOOTH) {
                retro_camera_set_mode(&camera, CAMERA_MODE_DEADZONE);
                retro_camera_set_deadzone(&camera, 80, 80, 60, 60);
            } else if (mode == CAMERA_MODE_DEADZONE) {
                retro_camera_set_mode(&camera, CAMERA_MODE_LOOKAHEAD);
                retro_camera_set_lookahead(&camera, 40, 20, 4);
            } else if (mode == CAMERA_MODE_LOOKAHEAD) {
                retro_camera_set_mode(&camera, CAMERA_MODE_INSTANT);
            } else {
                retro_camera_set_mode(&camera, CAMERA_MODE_PLATFORMER);
            }
        }
        
        /* DOWN arrow: trigger screen shake (demo) */
        if (retro_key_pressed(KEY_DOWN)) {
            retro_camera_shake(&camera, 8, 15, SHAKE_TYPE_DECAY);
        }
        
        /* Track if player was in air (for landing shake) */
        was_in_air = !move_result.on_ground;
        
        /* Update player entity (handles death timer, state transitions) */
        if (retro_entity_update(&g_player_entity)) {
            /* Player just transitioned to DEAD - respawn */
            retro_entity_respawn(&g_player_entity);
            g_player.world_x = g_player_entity.spawn_x;
            g_player.world_y = g_player_entity.spawn_y;
            g_player_box.aabb.x = g_player_entity.spawn_x;
            g_player_box.aabb.y = g_player_entity.spawn_y;
            g_player_vel_y = 0;
            retro_camera_snap_to_target(&camera);
        }
        
        /* Handle player input and movement (only when alive) */
        if (retro_entity_is_dying(&g_player_entity)) {
            player_moving = 0;  /* No animation update while dying */
        }
        /* Handle WASD keys for moving the sprite with collision detection */
        else {
            int16_t dx = 0, dy = 0;
            player_moving = 0;
            
            /* Horizontal movement */
            if (retro_key_down(KEY_A)) {
                dx = -PLAYER_SPEED;
                player_moving = 1;
                g_player_facing = -1;  /* Face left */
            }
            if (retro_key_down(KEY_D)) {
                dx = PLAYER_SPEED;
                player_moving = 1;
                g_player_facing = 1;   /* Face right */
            }
            
            /* Fire bullet (Space) - use consumed state to prevent autofire
             * even when key_pressed edge is missed due to disabled interrupts */
            if (g_fire_cooldown > 0) {
                g_fire_cooldown--;
            }
            if (retro_key_down(KEY_SPACE)) {
                if (!g_fire_consumed && g_fire_cooldown == 0) {
                    /* Spawn bullet at player center, offset in firing direction */
                    int16_t bullet_x = g_player.world_x + (g_player_facing > 0 ? 12 : -4);
                    int16_t bullet_y = g_player.world_y + 4;
                    int16_t bullet_vx = g_player_facing * BULLET_SPEED;
                    retro_projectile_fire(&g_projectile_pool, bullet_x, bullet_y, bullet_vx, 0, 0);
                    g_fire_cooldown = FIRE_COOLDOWN;
                    g_fire_consumed = 1;  /* Prevent repeat until key released */
                }
            } else {
                g_fire_consumed = 0;  /* Key released, allow next press */
            }
            
            /* Jump (W) - use consumed state to prevent bunny hopping */
            if (retro_key_down(KEY_W)) {
                if (!g_jump_consumed && move_result.on_ground) {
                    g_player_vel_y = -JUMP_VELOCITY;
                    g_jump_consumed = 1;  /* Prevent repeat until key released */
                }
            } else {
                g_jump_consumed = 0;  /* Key released, allow next jump */
            }
            
            /* Apply gravity */
            g_player_vel_y += GRAVITY;
            if (g_player_vel_y > MAX_FALL_SPEED) g_player_vel_y = MAX_FALL_SPEED;
            dy = g_player_vel_y;
            
            /* Move with collision detection */
            retro_collision_move_and_slide(&g_collision, &g_player_box, dx, dy, &move_result);
            
            /* Sync actor position with collision box */
            g_player.world_x = g_player_box.aabb.x;
            g_player.world_y = g_player_box.aabb.y;
            
            /* Cancel velocity if blocked */
            if (move_result.on_ground || move_result.hit_ceiling) {
                g_player_vel_y = 0;
            }
            
            /* Update camera grounded state for CAMERA_MODE_PLATFORMER */
            retro_camera_set_grounded(&camera, move_result.on_ground);
            
            /* Clamp to world bounds */
            if (g_player.world_x < 0) {
                g_player.world_x = 0;
                g_player_box.aabb.x = 0;
            }
            if (g_player.world_y < 0) {
                g_player.world_y = 0;
                g_player_box.aabb.y = 0;
            }
            /* Bottom bound - stop at bottom of world */
            if (g_player.world_y > (MAP_HEIGHT * TILE_SIZE) - 16) {
                g_player.world_y = (MAP_HEIGHT * TILE_SIZE) - 16;
                g_player_box.aabb.y = g_player.world_y;
                g_player_vel_y = 0;
            }
        }
        
        /* Switch animation based on movement state */
        if (player_moving) {
            if (g_player_anim.def != &g_anim_walk) {
                retro_anim_player_set(&g_player_anim, &g_anim_walk);
                retro_anim_player_play(&g_player_anim);
            }
        } else {
            if (g_player_anim.def != &g_anim_idle) {
                retro_anim_player_set(&g_player_anim, &g_anim_idle);
                retro_anim_player_play(&g_player_anim);
            }
        }
        
        /* Update animation (advances frames based on timing) */
        retro_anim_player_update(&g_player_anim);
        
        /* Get current animation frame's VRAM address */
        sprite_src = frame_vram_addrs[retro_anim_player_get_frame(&g_player_anim)];
        
        /* Screen shake on landing (if we were in air and now on ground) */
        if (was_in_air && move_result.on_ground) {
            retro_camera_shake(&camera, 3, 6, SHAKE_TYPE_DECAY);
        }
        
        /* Update bullets - engine handles movement, lifetime, and off-screen despawn */
        retro_projectile_pool_update(&g_projectile_pool, camera.x, camera.y);
        
        /* Update enemies (AI, movement) */
        update_enemies();
        
        /* Check bullet-enemy collisions */
        check_bullet_enemy_collisions();
        
        /* Check player-enemy collisions */
        {
            uint8_t was_alive = retro_entity_is_alive(&g_player_entity);
            check_player_enemy_collisions();
            /* Big shake when player gets hit */
            if (was_alive && retro_entity_is_dying(&g_player_entity)) {
                retro_camera_shake(&camera, 12, 30, SHAKE_TYPE_DECAY);
            }
        }
        
        /* Update level system */
        if (retro_level_is_playing(&g_level)) {
            /* Check if player reached exit zone */
            retro_level_check_reach_goals(&g_level, 
                g_player.world_x, g_player.world_y, 16, 16);
            
            /* Update level (checks completion, updates survive goal timer) */
            if (retro_level_update(&g_level)) {
                if (retro_level_is_complete(&g_level) && !g_level_complete_shown) {
                    g_level_complete_shown = 1;
                    /* Victory shake! */
                    retro_camera_shake(&camera, 6, 30, SHAKE_TYPE_SINE);
                }
            }
        }
        
        /* Update camera (calculates new scroll position based on player) */
        retro_camera_update(&camera);
        
        /* Apply camera position to tilemap and viewport */
        retro_modex_tilemap_set_scroll(&g_tilemap, camera.x, camera.y);
        retro_viewport_set_position(&g_viewport, camera.x, camera.y);
        
        /* Calculate new VRAM position first (needed for visibility check) */
        {
            uint8_t x_offset;
            uint16_t new_vram = retro_modex_tilemap_calc_sprite_vram(&g_tilemap,
                                    g_player.world_x, g_player.world_y, &x_offset);
            
            /* Use the extended visibility function that detects camera scroll
             * by comparing VRAM addresses */
            update_action = retro_actor_update_visibility_ex(&g_player, &g_viewport, new_vram);
            
            /* NOTE: We removed the tiles_streamed forced redraw - it's not needed!
             * The visibility_ex function already detects VRAM address changes from scrolling.
             * The old code was causing unnecessary sprite redraws every scroll frame.
             */
            
            /* Force redraw if animation frame changed */
            if (update_action == ACTOR_UPDATE_NONE && 
                g_player.state == ACTOR_VISIBLE &&
                retro_anim_player_frame_changed(&g_player_anim)) {
                update_action = ACTOR_UPDATE_MOVE;  /* Force redraw for new frame */
            }
            
            /* DEBUG: Flash color based on actor update state
             * Enable with: retro_debug_enable(RETRO_DEBUG_VISUAL);
             * Colors: GREEN=DRAW, RED=RESTORE, YELLOW=MOVE, BLUE=NONE
             */
            retro_debug_flash_actor_state(update_action);
            
            /* Store for use in rendering section */
            g_player.x_offset = x_offset;
            
            /* Prepare enemy render actions (before VBLANK for efficiency) */
            enemies_prepare_render(&g_viewport);
            
            /* Wait for VBLANK */
            retro_vga_wait_vsync();
            
            /* Apply hardware scroll */
            retro_modex_tilemap_apply_scroll(&g_tilemap);
            
            /* Stream new tiles FIRST - before sprite rendering
             * This ensures the background we save is the fresh tile data,
             * not stale data that will be overwritten.
             */
            retro_modex_tilemap_stream_tiles(&g_tilemap);
            
            /* Check if tiles were streamed - affects sprite restore logic */
            {
                uint8_t tiles_streamed = retro_modex_tilemap_tiles_streamed(&g_tilemap);
            
                /* ===== SPRITE RENDERING (after tile streaming) ===== */
                /* 
                 * Render order for correct overlap:
                 *   Bottom: Player
                 *   Middle: Enemies
                 *   Top:    Projectiles (bullets)
                 * 
                 * Phase 1: RESTORE in reverse draw order (projectiles, enemies, player)
                 * Phase 2: SAVE in draw order (player, enemies, projectiles)
                 * Phase 3: DRAW in draw order (player, enemies, projectiles)
                 * 
                 * If tiles were streamed, skip restore - fresh tiles are the background.
                 */
                
                /* ===== PHASE 1: RESTORE ALL BACKGROUNDS ===== */
                
                /* Restore projectiles first (drawn last = restore first) */
                retro_projectile_pool_restore(&g_projectile_pool, tiles_streamed);
                
                /* Restore enemies */
                enemies_restore_backgrounds();
                
                /* Restore player */
                if (g_player.was_visible && 
                    (update_action == ACTOR_UPDATE_MOVE || update_action == ACTOR_UPDATE_RESTORE)) {
                    modex_restore_bg_aligned(g_player.vram_addr, g_player_scratch, SCREEN_STRIDE);
                }
            }
            
            /* ===== PHASE 2: SAVE ALL NEW BACKGROUNDS ===== */
            
            /* Save player background first (drawn first = save first) */
            if (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE) {
                modex_save_bg_aligned(new_vram, g_player_scratch, SCREEN_STRIDE);
            }
            
            /* Save enemy backgrounds */
            enemies_save_backgrounds();
            
            /* Save projectile backgrounds (on top of enemies) */
            retro_projectile_pool_save(&g_projectile_pool, &g_tilemap, camera.x, camera.y);
            
            /* ===== PHASE 3: DRAW ALL SPRITES ===== */
            
            /* Draw player (flash when dying - use entity system's flash logic) */
            if (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE) {
                if (retro_entity_should_draw(&g_player_entity)) {
                    /* Use mirrored blit when facing left, normal when facing right */
                    if (g_player_facing < 0) {
                        modex_sprite_blit_aligned_mirror(new_vram, sprite_src, SCREEN_STRIDE);
                    } else {
                        modex_sprite_blit_aligned(new_vram, sprite_src, SCREEN_STRIDE);
                    }
                }
                g_player.vram_addr = new_vram;
            }
            
            /* Draw enemies (on top of player) */
            enemies_draw();
            
            /* Draw projectiles (on top of enemies) */
            retro_projectile_pool_draw(&g_projectile_pool, camera.x, camera.y);
        }
        
        /* Commit actor state with viewport tracking */
        retro_actor_commit_ex(&g_player, &g_viewport);
        
        /* Commit enemy states */
        enemies_commit();
        
        /* Commit tilemap frame state for next frame's tile streaming detection */
        retro_modex_tilemap_commit_frame(&g_tilemap);
    }
    
    /* Shutdown keyboard handler - MUST call before exit! */
    retro_keyboard_shutdown();
    
    /* Fade out before exiting */
    retro_modex_palette_fade_out(16, 20);
    
    /* Return to text mode */
    {
        union REGS regs;
        regs.w.ax = 0x0003;
        int86(0x10, &regs, &regs);
    }
    
    printf("Tilemap scroll test complete.\n");
    printf("Final scroll: x=%d, y=%d\n", camera.x, camera.y);
    
    /* Print level results */
    printf("\n=== LEVEL RESULTS ===\n");
    printf("Level state: %s\n", retro_level_state_name(g_level.state));
    printf("Goals completed: %d/%d (required: %d)\n", 
           retro_level_get_goals_completed(&g_level),
           g_level.goal_count,
           retro_level_get_goals_required(&g_level));
    printf("Time survived: %d seconds\n", g_level.time_elapsed / 60);
    printf("\nGoal details:\n");
    for (i = 0; i < 3; i++) {
        printf("  [%s] %s: %d/%d %s\n",
               retro_goal_is_complete(&g_goals[i]) ? "X" : " ",
               g_goals[i].description,
               g_goals[i].current,
               g_goals[i].target,
               g_goals[i].required ? "" : "(bonus)");
    }
    
    return 0;
}
