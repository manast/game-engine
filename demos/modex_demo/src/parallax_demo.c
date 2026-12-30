/*
 * parallax_demo.c - Horizontal Mode X split-screen parallax showcase
 *
 * The upper 136 lines alternate between two complete mirrored playfield pages.
 * Baked sky clouds ride the hardware-scrolled tilemap for free. Layered cloud
 * sprites move at independent subpixel rates and are finished on the hidden
 * page before it is shown. VGA Line Compare restarts the lower 64 lines at VRAM
 * offset zero, where four software-scrolled bands use the first 48 lines and a
 * fixed two-row HUD uses the final 16 lines.
 *
 * VRAM address map (one address selects one byte in each of four planes):
 *   0000-1F7F  Four parallax bands (48 * 168 bytes)
 *   1F80-29FF  Fixed 16-line HUD (16 * 168 bytes)
 *   2A00-887F  Upper playfield page A (144 * 168 bytes)
 *   8880-E6FF  Upper playfield page B (144 * 168 bytes)
 *   E700-F17F  Packed 16x16 tile cache (42 * 64 bytes)
 *   F180-F67F  Four runner frames (4 * 320 bytes, plane 0 cache)
 *   F680-F71F  Per-page runner precise background scratch
 *   F720-FF9F  Per-page layered-cloud background scratch
 *
 * Controls: arrows or A/D to run, Space/W/Up to jump, Esc to quit.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "retro/cpu.h"
#include "retro/font.h"
#include "retro/keyboard.h"
#include "retro/modex.h"
#include "retro/modex_band_scroller.h"
#include "retro/modex_blit.h"
#include "retro/modex_sprite_blit.h"
#include "retro/modex_tilemap.h"
#include "retro/pageflip.h"
#include "retro/splitscreen.h"
#include "retro/sprite_batch.h"
#include "retro/sprite_load.h"
#include "retro/vga.h"

#define SCREEN_WIDTH             320
#define SCREEN_HEIGHT            200
#define PLAYFIELD_HEIGHT         136
#define PARALLAX_HEIGHT           64
#define BAND_HEIGHT               48
#define SCREEN_STRIDE            168
#define PRIMARY_BYTES             84
#define HUD_VRAM_OFFSET (BAND_HEIGHT * SCREEN_STRIDE)
#define HUD_VALUE_ROW (HUD_VRAM_OFFSET + 8 * SCREEN_STRIDE)
#define HUD_FPS                    70
#define HUD_START_TIME             99
#define HUD_BG                     11
#define HUD_LABEL                  13
#define HUD_VALUE                  22

#define TILE_SIZE                 16
#define BUFFER_TILES_X            21
#define MAIN_BUFFER_ROWS         144
#define MAIN_ROW_OFFSET           64
#define MAIN_PAGE_BYTES (MAIN_BUFFER_ROWS * SCREEN_STRIDE)
#define PAGE_A_OFFSET            0x0000
#define PAGE_B_OFFSET   (PAGE_A_OFFSET + MAIN_PAGE_BYTES)
#define MAP_WIDTH                256
#define MAP_HEIGHT                 9
#define SKY_TILE_ROWS               5
#define MOUNTAIN_COLS               8
#define MOUNTAIN_ROWS               3
#define MOUNTAIN_WIDTH (MOUNTAIN_COLS * TILE_SIZE)

#define TILE_CACHE            0xE700
#define TILE_BYTES                 64
#define RUNNER_CACHE           0xF180
#define RUNNER_FRAME_BYTES        320
#define RUNNER_FRAME_COUNT           4
#define RUNNER_SCRATCH         0xF680
#define RUNNER_SCRATCH_BYTES       80
#define CLOUD_SCRATCH          0xF720
#define CLOUD_PHASES                 4
#define CLOUD_RENDER_PARTS           5
#define CLOUD_PROFILE_COUNT          5
#define CLOUD_PROFILE_PARTS         13
#define CLOUD_COUNT                  7
#define CLOUD_SCRATCH_SLOTS         17
#define CLOUD_PART_SCRATCH_BYTES    64
#define CLOUD_PAGE_SCRATCH_BYTES \
    (CLOUD_SCRATCH_SLOTS * CLOUD_PART_SCRATCH_BYTES)
#define CLOUD_MOTION_UNIT            8

#if CLOUD_SCRATCH + 2 * CLOUD_PAGE_SCRATCH_BYTES > 0x10000L
#error Cloud background scratch exceeds Mode X VRAM address space
#endif

#define MOVE_SPEED                  2
#define CAMERA_SCROLL_SPEED         2
#define GRAVITY                     1
#define JUMP_VELOCITY             -10
#define MAX_FALL_SPEED              7
#define RUNNER_GROUND_Y           112
#define CAMERA_ANCHOR_X           152
#define AUTO_TURN_FRAME           120
#define AUTO_TOTAL_FRAMES         240
#define AUTO_WRAP_TURN_FRAME      420
#define AUTO_WRAP_TOTAL_FRAMES    840

enum {
    CLOUD_WISP,
    CLOUD_PUFF,
    CLOUD_STREAK,
    CLOUD_BANK,
    CLOUD_CUMULUS
};

enum {
    TILE_SKY_BASE,
    TILE_SKY_LAST = TILE_SKY_BASE + SKY_TILE_ROWS - 1,
    TILE_MOUNTAIN_BASE = TILE_SKY_LAST + 1,
    TILE_MOUNTAIN_LAST = TILE_MOUNTAIN_BASE +
        MOUNTAIN_COLS * MOUNTAIN_ROWS - 1,
    TILE_GROUND = TILE_MOUNTAIN_LAST + 1,
    TILE_MEADOW_A,
    TILE_MEADOW_B,
    TILE_HILL_A,
    TILE_HILL_B,
    TILE_TREES_A,
    TILE_TREES_B,
    TILE_FOREGROUND_A,
    TILE_FOREGROUND_B,
    TILE_SKY_CLOUD_HIGH_LEFT,
    TILE_SKY_CLOUD_HIGH_RIGHT,
    TILE_SKY_CLOUD_LOW_LEFT,
    TILE_SKY_CLOUD_LOW_RIGHT,
    TILE_COUNT
};

static retro_modex_tilemap_t g_tilemap;
static retro_pageflip_t g_pageflip;
static retro_modex_band_scroller_t g_band_scroller;
static retro_text_state_t g_hud_text;
static uint8_t g_map[MAP_WIDTH * MAP_HEIGHT];
static uint8_t g_tiles[TILE_COUNT][TILE_SIZE][TILE_SIZE];
static uint8_t g_runner_frames[RUNNER_FRAME_COUNT][TILE_SIZE][TILE_SIZE];

typedef struct {
    int16_t x;
    int16_t y;
    int16_t motion_eighths;
    uint16_t vram[2][CLOUD_RENDER_PARTS];
    uint8_t drawn[2][CLOUD_RENDER_PARTS];
} cloud_sprite_t;

static cloud_sprite_t g_clouds[CLOUD_COUNT] = {
    {  18,  2, 0 },
    { 224, 10, 0 },
    {  92, 25, 0 },
    { 286, 34, 0 },
    {  12, 47, 0 },
    { 176, 59, 0 },
    { 274, 70, 0 }
};
static const uint8_t g_cloud_profiles[CLOUD_COUNT] = {
    CLOUD_CUMULUS, CLOUD_BANK, CLOUD_STREAK, CLOUD_STREAK,
    CLOUD_PUFF, CLOUD_PUFF, CLOUD_WISP
};
static const uint8_t g_cloud_speed_eighths[CLOUD_COUNT] = {
    10, 9, 7, 6, 5, 3, 2
};
static const uint8_t g_cloud_scratch_slots[CLOUD_COUNT] = {
    0, 5, 8, 10, 12, 14, 16
};
static const uint8_t g_cloud_profile_widths[CLOUD_PROFILE_COUNT] = {
    12, 24, 29, 44, 64
};
static const uint8_t g_cloud_profile_render_parts[CLOUD_PROFILE_COUNT] = {
    1, 2, 2, 3, 5
};
static const uint8_t g_cloud_profile_slots[CLOUD_PROFILE_COUNT] = {
    0, 1, 3, 5, 8
};
static uint8_t g_cloud_phase_parts[CLOUD_PHASES][CLOUD_PROFILE_PARTS]
                                  [TILE_SIZE][TILE_SIZE];
static uint16_t g_cloud_new_vram[CLOUD_COUNT][CLOUD_RENDER_PARTS];
static uint8_t g_cloud_new_drawn[CLOUD_COUNT][CLOUD_RENDER_PARTS];
static uint8_t g_cloud_new_x_offset[CLOUD_COUNT][CLOUD_RENDER_PARTS];
static uint8_t g_cloud_new_clip_left[CLOUD_COUNT][CLOUD_RENDER_PARTS];
static uint8_t g_cloud_left_clip[TILE_SIZE][TILE_SIZE];
static uint8_t g_cloud_phase[CLOUD_COUNT];
static retro_batch_bg_desc_t g_cloud_restore_descs[CLOUD_RENDER_PARTS];
static retro_batch_bg_desc_t g_cloud_save_descs[CLOUD_RENDER_PARTS];
static retro_batch_draw_ram_precise_desc_t
    g_cloud_draw_descs[CLOUD_RENDER_PARTS];

static const uint8_t g_band_patterns[4][8] = {
        { TILE_MEADOW_A, TILE_MEADOW_A, TILE_MEADOW_B, TILE_MEADOW_A,
            TILE_MEADOW_B, TILE_MEADOW_B, TILE_MEADOW_A, TILE_MEADOW_B },
    { TILE_HILL_A, TILE_HILL_B, TILE_HILL_A, TILE_HILL_A,
      TILE_HILL_B, TILE_HILL_A, TILE_HILL_B, TILE_HILL_B },
    { TILE_TREES_A, TILE_TREES_B, TILE_TREES_A, TILE_TREES_B,
      TILE_TREES_B, TILE_TREES_A, TILE_TREES_A, TILE_TREES_B },
    { TILE_FOREGROUND_A, TILE_FOREGROUND_B, TILE_FOREGROUND_A,
      TILE_FOREGROUND_A, TILE_FOREGROUND_B, TILE_FOREGROUND_B,
      TILE_FOREGROUND_A, TILE_FOREGROUND_B }
};

static const retro_modex_band_def_t g_band_defs[4] = {
    {  8,  4, 8, g_band_patterns[0] },
    {  8,  6, 8, g_band_patterns[1] },
    { 16,  8, 8, g_band_patterns[2] },
    { 16, 10, 8, g_band_patterns[3] }
};

static void format_hud_value(char *buffer, uint32_t value, uint8_t digits)
{
    uint8_t index;

    for (index = digits; index > 0; index--) {
        buffer[index - 1] = (char)('0' + value % 10);
        value /= 10;
    }
    buffer[digits] = '\0';
}

static void draw_hud_labels(void)
{
    retro_text_set_color(&g_hud_text, HUD_LABEL, HUD_BG);
    retro_text_draw_string_modex_opaque(&g_hud_text, HUD_VRAM_OFFSET,
        "LIVES    TIME     POWER    POINTS       ");
    retro_text_draw_string_modex_opaque(&g_hud_text, HUD_VALUE_ROW,
        "                                        ");
}

static void draw_hud_values(uint8_t lives, uint8_t time_left,
                            uint8_t powerups, uint32_t points)
{
    char value[8];

    retro_text_set_color(&g_hud_text, HUD_VALUE, HUD_BG);
    format_hud_value(value, lives, 1);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        HUD_VALUE_ROW + 2 * 2, value);
    format_hud_value(value, time_left, 2);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        HUD_VALUE_ROW + 9 * 2, value);
    format_hud_value(value, powerups, 2);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        HUD_VALUE_ROW + 19 * 2, value);
    format_hud_value(value, points, 7);
    retro_text_draw_string_modex_opaque(&g_hud_text,
        HUD_VALUE_ROW + 28 * 2, value);
}

static const uint8_t g_baked_cloud_high_x[] = {
    6, 47, 91, 142, 196, 239
};
static const uint8_t g_baked_cloud_low_x[] = {
    17, 68, 116, 171, 221
};

static const uint8_t g_palette[24 * 3] = {
     0,  0,  0,  /*  0 transparent / black */
    20, 28, 40,  /*  1 blue-gray upper sky */
    52, 27, 39,  /*  2 rose dusk horizon */
    39, 42, 45,  /*  3 cloud shadow */
    59, 59, 53,  /*  4 cloud light */
    34, 31, 30,  /*  5 distant stone */
    52, 47, 39,  /*  6 sunlit stone */
    17, 29, 13,  /*  7 distant moss */
    29, 42, 17,  /*  8 moss highlight */
     5, 14, 11,  /*  9 shrub shadow */
    12, 28, 13,  /* 10 shrub light */
     4,  8,  7,  /* 11 foreground shadow */
    12, 31,  8,  /* 12 foreground green */
    39, 53, 13,  /* 13 grass highlight */
    16, 14, 13,  /* 14 earth / dark stone */
    31, 26, 21,  /* 15 earth / stone highlight */
     5,  6, 11,  /* 16 runner outline */
    36, 10, 16,  /* 17 runner jacket */
    55, 24, 15,  /* 18 runner highlight */
    52, 36, 25,  /* 19 skin */
    28,  9,  8,  /* 20 hair */
     7,  7, 10,  /* 21 boots */
    60, 58, 48,  /* 22 eye / trim */
    52, 40, 11   /* 23 buckle */
};

static const uint8_t g_bayer8[8][8] = {
    {  0, 32,  8, 40,  2, 34, 10, 42 },
    { 48, 16, 56, 24, 50, 18, 58, 26 },
    { 12, 44,  4, 36, 14, 46,  6, 38 },
    { 60, 28, 52, 20, 62, 30, 54, 22 },
    {  3, 35, 11, 43,  1, 33,  9, 41 },
    { 51, 19, 59, 27, 49, 17, 57, 25 },
    { 15, 47,  7, 39, 13, 45,  5, 37 },
    { 63, 31, 55, 23, 61, 29, 53, 21 }
};

static uint8_t cloud_profile_pixel(uint8_t profile,
                                   int pixel_x, int pixel_y);

static void fill_tile(uint8_t tile_index, uint8_t color)
{
    memset(g_tiles[tile_index], color, sizeof(g_tiles[tile_index]));
}

static void make_sky_gradient_tile(uint8_t tile_index, uint8_t tile_row)
{
    int x, y;
    int gradient_height = SKY_TILE_ROWS * TILE_SIZE - 1;

    for (y = 0; y < TILE_SIZE; y++) {
        int world_y = tile_row * TILE_SIZE + y;
        int low_sky_mix = (world_y * 64) / gradient_height;

        for (x = 0; x < TILE_SIZE; x++) {
            g_tiles[tile_index][y][x] =
                g_bayer8[y & 7][x & 7] < low_sky_mix ? 2 : 1;
        }
    }
}

static void make_baked_cloud_pair(uint8_t first_tile, uint8_t tile_row,
                                  uint8_t profile, uint8_t cloud_x)
{
    int part, x, y;

    for (part = 0; part < 2; part++) {
        uint8_t tile_index = (uint8_t)(first_tile + part);

        make_sky_gradient_tile(tile_index, tile_row);
        for (y = 0; y < TILE_SIZE; y++) {
            for (x = 0; x < TILE_SIZE; x++) {
                int source_x = part * TILE_SIZE + x - cloud_x;
                uint8_t color = cloud_profile_pixel(profile, source_x, y);

                if (color != 0) g_tiles[tile_index][y][x] = color;
            }
        }
    }
}

static int mountain_top(int world_x)
{
    static const uint8_t ridge_height[16] = {
        14, 43, 12, 18, 36, 13, 10, 47,
        12, 20, 39, 11, 16, 44, 12, 18
    };
    int segment = (world_x >> 3) & 15;
    int next_segment = (segment + 1) & 15;
    int offset = world_x & 7;
    int height = (ridge_height[segment] * (8 - offset) +
                  ridge_height[next_segment] * offset) >> 3;

    return MOUNTAIN_ROWS * TILE_SIZE - height;
}

static void make_mountain_tiles(void)
{
    int tile_row, tile_col, x, y;

    for (tile_row = 0; tile_row < MOUNTAIN_ROWS; tile_row++) {
        for (tile_col = 0; tile_col < MOUNTAIN_COLS; tile_col++) {
            uint8_t tile_index = (uint8_t)(TILE_MOUNTAIN_BASE +
                tile_row * MOUNTAIN_COLS + tile_col);

            fill_tile(tile_index, 2);
            for (y = 0; y < TILE_SIZE; y++) {
                int world_y = tile_row * TILE_SIZE + y;

                for (x = 0; x < TILE_SIZE; x++) {
                    int world_x = tile_col * TILE_SIZE + x;
                    int top = mountain_top(world_x);

                    if (world_y >= top) {
                        int depth = world_y - top;
                        int left_top = mountain_top(
                            (world_x + MOUNTAIN_WIDTH - 1) &
                            (MOUNTAIN_WIDTH - 1));
                        int right_top = mountain_top(
                            (world_x + 1) & (MOUNTAIN_WIDTH - 1));
                        int slope = right_top - left_top;
                        uint8_t dither = g_bayer8[world_y & 7][world_x & 7];
                        uint8_t color = 5;

                        if (depth == 0) {
                            color = 6;
                        } else if (slope < 0 && depth < 14 &&
                                   dither < 42 - depth * 2) {
                            color = 6;
                        } else if (slope > 0 && depth < 18 &&
                                   dither > 45 + depth) {
                            color = 15;
                        } else if (depth > 8 &&
                                   ((world_y + world_x * 3) & 15) == 0) {
                            color = 6;
                        } else if (depth > 5 &&
                                   (world_x * 5 + world_y) % 23 == 0) {
                            color = 15;
                        }
                        g_tiles[tile_index][y][x] = color;
                    }
                }
            }
        }
    }
}

static void make_hill_tile(uint8_t tile_index, uint8_t variant)
{
    int x, y;
    int height;

    fill_tile(tile_index, 9);
    for (x = 0; x < TILE_SIZE; x++) {
        if (variant) {
            height = 9 + ((x + 3) / 5);
        } else {
            height = 8 + ((15 - x) / 5);
        }
        for (y = TILE_SIZE - height; y < TILE_SIZE; y++) {
            g_tiles[tile_index][y][x] =
                ((x * 3 + y + variant) & 7) == 0 ? 10 : 7;
        }
        g_tiles[tile_index][TILE_SIZE - height][x] = 8;
        if (((x + variant * 3) & 7) == 2 &&
            TILE_SIZE - height > 1) {
            g_tiles[tile_index][TILE_SIZE - height - 1][x] = 10;
        }
    }
}

static void make_meadow_tile(uint8_t tile_index, uint8_t variant)
{
    int x, y;
    int top;

    fill_tile(tile_index, 7);
    for (x = 0; x < TILE_SIZE; x++) {
        top = 1 + (((x + (variant ? 5 : 1)) >> 2) & 1);
        for (y = 0; y < top; y++) {
            g_tiles[tile_index][y][x] = 9;
        }
        g_tiles[tile_index][top][x] = 8;

        if (((x + variant * 3) & 7) == 2 && top > 2) {
            g_tiles[tile_index][top - 1][x] = 10;
            g_tiles[tile_index][top - 2][x] = 10;
        }
        for (y = top + 2; y < TILE_SIZE; y++) {
            if (((x * 3 + y * 5 + variant * 7) & 15) == 0) {
                g_tiles[tile_index][y][x] = 10;
            }
        }
        if (((x + variant * 5) & 7) == 5) {
            g_tiles[tile_index][8][x] = 13;
        }
    }
}

static void draw_tree(uint8_t tile_index, int center, int top)
{
    int x, y;
    int half_width;

    for (y = top; y < 15; y++) {
        half_width = (y - top) / 3 + 1;
        if (half_width > 4) half_width = 4;
        for (x = center - half_width; x <= center + half_width; x++) {
            if (x >= 0 && x < TILE_SIZE) {
                g_tiles[tile_index][y][x] =
                    ((x + y) & 3) ? 7 : 10;
            }
        }
    }
    if (center >= 0 && center < TILE_SIZE) {
        g_tiles[tile_index][14][center] = 14;
        g_tiles[tile_index][15][center] = 14;
    }
}

static void make_tiles(void)
{
    int tile_row, x, y;

    for (tile_row = 0; tile_row < SKY_TILE_ROWS; tile_row++) {
        make_sky_gradient_tile(
            (uint8_t)(TILE_SKY_BASE + tile_row), (uint8_t)tile_row);
    }
    make_baked_cloud_pair(TILE_SKY_CLOUD_HIGH_LEFT, 1,
                          CLOUD_STREAK, 1);
    make_baked_cloud_pair(TILE_SKY_CLOUD_LOW_LEFT, 3,
                          CLOUD_PUFF, 4);
    make_mountain_tiles();

    fill_tile(TILE_GROUND, 14);
    for (x = 0; x < TILE_SIZE; x++) {
        g_tiles[TILE_GROUND][0][x] = 13;
        g_tiles[TILE_GROUND][1][x] = 12;
        g_tiles[TILE_GROUND][2][x] = 7;
        if ((x & 3) == 0) g_tiles[TILE_GROUND][5][x] = 15;
    }
    for (y = 4; y < TILE_SIZE; y++) {
        for (x = 0; x < TILE_SIZE; x++) {
            if (y == 9 || (x == ((y < 9) ? 0 : 8))) {
                g_tiles[TILE_GROUND][y][x] = 11;
            } else if (((x * 3 + y * 5) & 15) == 0) {
                g_tiles[TILE_GROUND][y][x] = 15;
            }
        }
    }

    make_meadow_tile(TILE_MEADOW_A, 0);
    make_meadow_tile(TILE_MEADOW_B, 1);
    make_hill_tile(TILE_HILL_A, 0);
    make_hill_tile(TILE_HILL_B, 1);

    fill_tile(TILE_TREES_A, 9);
    draw_tree(TILE_TREES_A, 4, 3);
    draw_tree(TILE_TREES_A, 12, 6);
    fill_tile(TILE_TREES_B, 9);
    draw_tree(TILE_TREES_B, 2, 7);
    draw_tree(TILE_TREES_B, 9, 2);
    draw_tree(TILE_TREES_B, 15, 8);

    fill_tile(TILE_FOREGROUND_A, 11);
    fill_tile(TILE_FOREGROUND_B, 11);
    for (y = 10; y < TILE_SIZE; y++) {
        for (x = 0; x < TILE_SIZE; x++) {
            g_tiles[TILE_FOREGROUND_A][y][x] =
                ((x + y) & 3) ? 12 : 10;
            g_tiles[TILE_FOREGROUND_B][y][x] =
                ((x * 3 + y) & 3) ? 12 : 10;
        }
    }
    for (x = 0; x < TILE_SIZE; x++) {
        if ((x & 1) == 0) {
            int blade_a = 2 + ((x * 5) & 5);
            int blade_b = 3 + ((x * 3 + 1) & 5);

            for (y = blade_a; y <= 11; y++) {
                g_tiles[TILE_FOREGROUND_A][y][x] = 12;
            }
            for (y = blade_b; y <= 11; y++) {
                int blade_x = x + (y < 7 ? 1 : 0);
                if (blade_x < TILE_SIZE) {
                    g_tiles[TILE_FOREGROUND_B][y][blade_x] = 12;
                }
            }
            g_tiles[TILE_FOREGROUND_A][blade_a][x] = 13;
            if (x + (blade_b < 7 ? 1 : 0) < TILE_SIZE) {
                g_tiles[TILE_FOREGROUND_B][blade_b]
                    [x + (blade_b < 7 ? 1 : 0)] = 13;
            }
        }
    }
}

static uint8_t map_sky_tile(int x, int y)
{
    const uint8_t *positions;
    uint8_t first_tile;
    int count, cloud;

    if (y == 1) {
        positions = g_baked_cloud_high_x;
        count = sizeof(g_baked_cloud_high_x);
        first_tile = TILE_SKY_CLOUD_HIGH_LEFT;
    } else if (y == 3) {
        positions = g_baked_cloud_low_x;
        count = sizeof(g_baked_cloud_low_x);
        first_tile = TILE_SKY_CLOUD_LOW_LEFT;
    } else {
        return (uint8_t)(TILE_SKY_BASE + y);
    }

    for (cloud = 0; cloud < count; cloud++) {
        if (x == positions[cloud]) return first_tile;
        if (x == positions[cloud] + 1) return (uint8_t)(first_tile + 1);
    }
    return (uint8_t)(TILE_SKY_BASE + y);
}

static void make_map(void)
{
    int x, y;

    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            uint8_t tile;

            if (y < SKY_TILE_ROWS) {
                tile = map_sky_tile(x, y);
            } else if (y < SKY_TILE_ROWS + MOUNTAIN_ROWS) {
                tile = (uint8_t)(TILE_MOUNTAIN_BASE +
                    (y - SKY_TILE_ROWS) * MOUNTAIN_COLS +
                    (x & (MOUNTAIN_COLS - 1)));
            } else {
                tile = TILE_GROUND;
            }
            g_map[y * MAP_WIDTH + x] = tile;
        }
    }
}

static void make_runner_frame(uint8_t frame)
{
    uint8_t (*pixels)[TILE_SIZE] = g_runner_frames[frame];
    int x, y;

    memset(pixels, 0, sizeof(g_runner_frames[frame]));

    for (y = 1; y <= 4; y++) {
        for (x = 6; x <= 9; x++) pixels[y][x] = 19;
    }
    pixels[1][6] = pixels[1][7] = pixels[1][8] = pixels[1][9] = 20;
    pixels[2][9] = 20;
    pixels[2][8] = 22;

    for (y = 5; y <= 10; y++) {
        for (x = 5; x <= 10; x++) {
            pixels[y][x] = ((x + y) & 3) ? 17 : 18;
        }
    }
    pixels[7][7] = pixels[7][8] = 23;

    if (frame == 0) {
        pixels[6][4] = pixels[7][3] = pixels[8][2] = 19;
        pixels[6][11] = pixels[7][12] = pixels[8][13] = 19;
        for (y = 11; y <= 14; y++) {
            pixels[y][5] = pixels[y][6] = 21;
            pixels[y][9] = pixels[y][10] = 21;
        }
        pixels[15][4] = pixels[15][5] = pixels[15][6] = 21;
        pixels[15][9] = pixels[15][10] = pixels[15][11] = 21;
    } else {
        pixels[6][4] = pixels[6][3] = pixels[7][2] = 19;
        pixels[7][11] = pixels[8][12] = pixels[9][13] = 19;
        pixels[11][5] = pixels[12][4] = pixels[13][3] = 21;
        pixels[14][2] = pixels[15][1] = pixels[15][2] = 21;
        pixels[11][9] = pixels[12][10] = pixels[13][11] = 21;
        pixels[14][12] = pixels[15][12] = pixels[15][13] = 21;
    }

    for (y = 1; y <= 10; y++) {
        if (pixels[y][4] != 0 && pixels[y][3] == 0) pixels[y][3] = 16;
        if (pixels[y][11] != 0 && pixels[y][12] == 0) pixels[y][12] = 16;
    }
}

static void make_runner_mirrors(void)
{
    int frame, x, y;

    for (frame = 0; frame < 2; frame++) {
        for (y = 0; y < TILE_SIZE; y++) {
            for (x = 0; x < TILE_SIZE; x++) {
                g_runner_frames[frame + 2][y][TILE_SIZE - 1 - x] =
                    g_runner_frames[frame][y][x];
            }
        }
    }
}

static int cloud_circle(int pixel_x, int pixel_y,
                        int center_x, int center_y, int radius)
{
    int delta_x = pixel_x - center_x;
    int delta_y = pixel_y - center_y;

    return delta_x * delta_x + delta_y * delta_y <= radius * radius;
}

static uint8_t cloud_profile_pixel(uint8_t profile,
                                   int pixel_x, int pixel_y)
{
    int inside;
    int shadow_y;

    inside = 0;
    shadow_y = 11;
    switch (profile) {
    case CLOUD_WISP:
        inside = (pixel_x >= 1 && pixel_x <= 10 &&
                  pixel_y >= 8 && pixel_y <= 10) ||
            cloud_circle(pixel_x, pixel_y, 4, 8, 3) ||
            cloud_circle(pixel_x, pixel_y, 8, 7, 4);
        shadow_y = 10;
        break;
    case CLOUD_PUFF:
        inside = (pixel_x >= 2 && pixel_x <= 21 &&
                  pixel_y >= 9 && pixel_y <= 12) ||
            cloud_circle(pixel_x, pixel_y, 6, 9, 5) ||
            cloud_circle(pixel_x, pixel_y, 12, 6, 6) ||
            cloud_circle(pixel_x, pixel_y, 18, 9, 5);
        break;
    case CLOUD_STREAK:
        inside = (pixel_x >= 2 && pixel_x <= 27 &&
                  pixel_y >= 9 && pixel_y <= 11) ||
            cloud_circle(pixel_x, pixel_y, 6, 9, 4) ||
            cloud_circle(pixel_x, pixel_y, 13, 8, 5) ||
            cloud_circle(pixel_x, pixel_y, 21, 9, 4) ||
            cloud_circle(pixel_x, pixel_y, 26, 10, 3);
        shadow_y = 10;
        break;
    case CLOUD_BANK:
        inside = (pixel_x >= 3 && pixel_x <= 40 &&
                  pixel_y >= 9 && pixel_y <= 12) ||
            cloud_circle(pixel_x, pixel_y, 8, 9, 6) ||
            cloud_circle(pixel_x, pixel_y, 18, 7, 7) ||
            cloud_circle(pixel_x, pixel_y, 28, 6, 8) ||
            cloud_circle(pixel_x, pixel_y, 36, 9, 6);
        break;
    default:
        inside = (pixel_x >= 5 && pixel_x <= 58 &&
                  pixel_y >= 9 && pixel_y <= 12) ||
            cloud_circle(pixel_x, pixel_y, 12, 9, 7) ||
            cloud_circle(pixel_x, pixel_y, 25, 6, 9) ||
            cloud_circle(pixel_x, pixel_y, 40, 8, 8) ||
            cloud_circle(pixel_x, pixel_y, 52, 10, 6);
        break;
    }

    if (!inside) return 0;
    return (pixel_y >= shadow_y ||
            ((pixel_x + pixel_y + profile * 3) & 15) == 0) ? 3 : 4;
}

static void make_cloud_phase_parts(void)
{
    int profile, phase, part, pixel_x, pixel_y;

    memset(g_cloud_phase_parts, 0, sizeof(g_cloud_phase_parts));
    for (profile = 0; profile < CLOUD_PROFILE_COUNT; profile++) {
        for (phase = 0; phase < CLOUD_PHASES; phase++) {
            for (part = 0;
                 part < g_cloud_profile_render_parts[profile]; part++) {
                uint8_t slot = g_cloud_profile_slots[profile] + part;

                for (pixel_y = 0; pixel_y < TILE_SIZE; pixel_y++) {
                    for (pixel_x = 0; pixel_x < TILE_SIZE; pixel_x++) {
                        int source_x =
                            part * TILE_SIZE + pixel_x - phase;

                        if (source_x >= 0 &&
                            source_x < g_cloud_profile_widths[profile]) {
                            g_cloud_phase_parts[phase][slot]
                                [pixel_y][pixel_x] = cloud_profile_pixel(
                                    (uint8_t)profile, source_x, pixel_y);
                        }
                    }
                }
                retro_sprite_linear_to_plane_major(
                    (uint8_t __far *)g_cloud_phase_parts[phase][slot],
                    TILE_SIZE * TILE_SIZE);
            }
        }
    }
}

static void upload_assets(void)
{
    int tile_index, frame;

    for (tile_index = 0; tile_index < TILE_COUNT; tile_index++) {
        retro_modex_tilemap_upload_tile(&g_tilemap, (uint8_t)tile_index,
                                        g_tiles[tile_index]);
    }
    for (frame = 0; frame < RUNNER_FRAME_COUNT; frame++) {
        modex_upload_sprite_16x16(
            RUNNER_CACHE + (uint16_t)frame * RUNNER_FRAME_BYTES,
            g_runner_frames[frame], 0);
    }
}

static uint16_t page_vram_offset(int page)
{
    return retro_pageflip_get_page_col(&g_pageflip, page);
}

static uint16_t runner_scratch_addr(int page)
{
    return RUNNER_SCRATCH + (uint16_t)(page & 1) * RUNNER_SCRATCH_BYTES;
}

static uint16_t cloud_scratch_addr(int page, int cloud, int part)
{
    return CLOUD_SCRATCH +
        (uint16_t)(page & 1) * CLOUD_PAGE_SCRATCH_BYTES +
        (uint16_t)g_cloud_scratch_slots[cloud] *
            CLOUD_PART_SCRATCH_BYTES +
        (uint16_t)part * 4;
}

static uint16_t cloud_scratch_stride(int cloud)
{
    return (uint16_t)g_cloud_profile_render_parts[
        g_cloud_profiles[cloud]] * 4;
}

static int cloud_span_is_contiguous(const uint16_t *vram,
                                    const uint8_t *drawn,
                                    int render_parts)
{
    int part;

    for (part = 0; part < render_parts; part++) {
        if (!drawn[part] ||
            vram[part] != (uint16_t)(vram[0] + part * 4)) {
            return 0;
        }
    }
    return 1;
}

static void move_clouds(int16_t direction)
{
    int cloud;

    for (cloud = 0; cloud < CLOUD_COUNT; cloud++) {
        int width = g_cloud_profile_widths[g_cloud_profiles[cloud]];
        int wrap_width = SCREEN_WIDTH + width;

        g_clouds[cloud].motion_eighths +=
            (int16_t)(direction * g_cloud_speed_eighths[cloud]);
        while (g_clouds[cloud].motion_eighths >= CLOUD_MOTION_UNIT) {
            g_clouds[cloud].x--;
            g_clouds[cloud].motion_eighths -= CLOUD_MOTION_UNIT;
        }
        while (g_clouds[cloud].motion_eighths <= -CLOUD_MOTION_UNIT) {
            g_clouds[cloud].x++;
            g_clouds[cloud].motion_eighths += CLOUD_MOTION_UNIT;
        }

        if (g_clouds[cloud].x <= -width) {
            g_clouds[cloud].x += wrap_width;
        } else if (g_clouds[cloud].x >= SCREEN_WIDTH) {
            g_clouds[cloud].x -= wrap_width;
        }
    }
}

static void make_cloud_left_clip(const uint8_t __far *source,
                                 uint8_t clip_left)
{
    uint8_t *dest = &g_cloud_left_clip[0][0];
    int row, column;

    memset(dest, 0, TILE_SIZE * TILE_SIZE);
    for (row = 0; row < TILE_SIZE; row++) {
        for (column = clip_left; column < TILE_SIZE; column++) {
            uint8_t source_offset = (uint8_t)(
                row * TILE_SIZE + (column & 3) * 4 + (column >> 2));
            int dest_column = column - clip_left;
            uint8_t dest_offset = (uint8_t)(
                row * TILE_SIZE + (dest_column & 3) * 4 +
                (dest_column >> 2));

            dest[dest_offset] = source[source_offset];
        }
    }
}

static void prepare_cloud_sprites(int page)
{
    int cloud, part;
    int16_t canvas_x;
    int16_t part_x;
    uint16_t page_offset = page_vram_offset(page);
    uint8_t ignored_offset;

    for (cloud = 0; cloud < CLOUD_COUNT; cloud++) {
        int render_parts = g_cloud_profile_render_parts[
            g_cloud_profiles[cloud]];

        retro_modex_tilemap_calc_sprite_vram_screen(
            &g_tilemap, g_clouds[cloud].x, g_clouds[cloud].y,
            &g_cloud_phase[cloud]);
        canvas_x = g_clouds[cloud].x - g_cloud_phase[cloud];

        for (part = 0; part < render_parts; part++) {
            part_x = canvas_x + part * TILE_SIZE;
            g_cloud_new_drawn[cloud][part] = 0;
            g_cloud_new_clip_left[cloud][part] = 0;
            if (part_x + TILE_SIZE > 0 && part_x < SCREEN_WIDTH) {
                int16_t draw_x = part_x;

                if (draw_x < 0) {
                    g_cloud_new_clip_left[cloud][part] =
                        (uint8_t)-draw_x;
                    draw_x = 0;
                }
                g_cloud_new_vram[cloud][part] =
                    retro_modex_tilemap_calc_sprite_vram_screen(
                        &g_tilemap, draw_x, g_clouds[cloud].y,
                        &g_cloud_new_x_offset[cloud][part]) + page_offset;
                g_cloud_new_drawn[cloud][part] = 1;
            }
        }
    }
}

static void restore_cloud_group(int cloud, int page)
{
    int part;
    int render_parts = g_cloud_profile_render_parts[g_cloud_profiles[cloud]];
    uint16_t scratch_stride = cloud_scratch_stride(cloud);
    uint16_t restore_count = 0;

    for (part = 0; part < render_parts; part++) {
        if (g_clouds[cloud].drawn[page][part]) {
            g_cloud_restore_descs[restore_count].screen_vram =
                g_clouds[cloud].vram[page][part];
            g_cloud_restore_descs[restore_count].scratch_vram =
                cloud_scratch_addr(page, cloud, part);
            restore_count++;
        }
    }

    if (restore_count == 0) return;

    if (render_parts == CLOUD_RENDER_PARTS &&
        cloud_span_is_contiguous(g_clouds[cloud].vram[page],
                                 g_clouds[cloud].drawn[page],
                                 render_parts)) {
        modex_restore_bg_80x16(
            g_clouds[cloud].vram[page][0],
            cloud_scratch_addr(page, cloud, 0),
            SCREEN_STRIDE, scratch_stride);
    } else {
        modex_batch_restore_save_bg(
            (retro_batch_bg_desc_t __far *)g_cloud_restore_descs,
            restore_count,
            (retro_batch_bg_desc_t __far *)g_cloud_save_descs,
            0, SCREEN_STRIDE, scratch_stride);
    }
}

static void save_draw_cloud_group(int cloud, int page)
{
    int part;
    int profile = g_cloud_profiles[cloud];
    int render_parts = g_cloud_profile_render_parts[profile];
    uint16_t scratch_stride = cloud_scratch_stride(cloud);
    uint16_t save_count = 0;
    uint16_t draw_count = 0;

    for (part = 0; part < render_parts; part++) {
        if (g_cloud_new_drawn[cloud][part]) {
            uint8_t __far *source = (uint8_t __far *)
                g_cloud_phase_parts[g_cloud_phase[cloud]]
                    [g_cloud_profile_slots[profile] + part];

            if (g_cloud_new_clip_left[cloud][part] != 0) {
                make_cloud_left_clip(
                    source, g_cloud_new_clip_left[cloud][part]);
                source = (uint8_t __far *)g_cloud_left_clip;
            }

            g_cloud_save_descs[save_count].screen_vram =
                g_cloud_new_vram[cloud][part];
            g_cloud_save_descs[save_count].scratch_vram =
                cloud_scratch_addr(page, cloud, part);
            save_count++;

            g_cloud_draw_descs[draw_count].dest_vram =
                g_cloud_new_vram[cloud][part];
            g_cloud_draw_descs[draw_count].x_offset =
                g_cloud_new_x_offset[cloud][part];
            g_cloud_draw_descs[draw_count].rows = 0;
            g_cloud_draw_descs[draw_count].src_ram = source;
            draw_count++;
        }
    }

    if (render_parts == CLOUD_RENDER_PARTS &&
        cloud_span_is_contiguous(g_cloud_new_vram[cloud],
                                 g_cloud_new_drawn[cloud], render_parts)) {
        modex_save_bg_80x16(
            g_cloud_new_vram[cloud][0],
            cloud_scratch_addr(page, cloud, 0),
            SCREEN_STRIDE, scratch_stride);
    } else if (save_count != 0) {
        modex_batch_restore_save_bg(
            (retro_batch_bg_desc_t __far *)g_cloud_restore_descs,
            0,
            (retro_batch_bg_desc_t __far *)g_cloud_save_descs,
            save_count, SCREEN_STRIDE, scratch_stride);
    }
    modex_batch_draw_color0_ram_clipped(
        (retro_batch_draw_ram_precise_desc_t __far *)g_cloud_draw_descs,
        draw_count, SCREEN_STRIDE, TILE_SIZE);

    for (part = 0; part < render_parts; part++) {
        g_clouds[cloud].vram[page][part] = g_cloud_new_vram[cloud][part];
        g_clouds[cloud].drawn[page][part] =
            g_cloud_new_drawn[cloud][part];
    }
}

int main(int argc, char *argv[])
{
    retro_modex_state_t video_state;
    retro_modex_tilemap_config_t config;
    retro_modex_band_scroller_config_t band_config;
    retro_modex_band_result_t band_result;
    int16_t player_x = 64;
    int16_t player_y = RUNNER_GROUND_Y;
    int16_t velocity_y = 0;
    int16_t camera_x = 0;
    int16_t max_camera_x;
    int16_t ignored_max_y;
    int16_t old_camera_x;
    int16_t camera_delta;
    int16_t direction;
    int16_t move_x;
    int16_t desired_camera;
    int cloud;
    uint16_t runner_vram[2] = { 0, 0 };
    uint16_t new_runner_vram;
    uint16_t runner_source;
    uint16_t animation_tick = 0;
    uint8_t x_offset;
    uint8_t facing_left = 0;
    uint8_t on_ground = 1;
    uint8_t running = 1;
    uint8_t auto_mode = 0;
    uint8_t runner_drawn[2] = { 0, 0 };
    uint16_t auto_frame = 0;
    uint16_t auto_turn_frame = AUTO_TURN_FRAME;
    uint16_t auto_total_frames = AUTO_TOTAL_FRAMES;
    int16_t furthest_player_x = player_x;
    uint16_t hud_frame_tick = 0;
    uint32_t hud_points = 0;
    uint8_t hud_lives = 3;
    uint8_t hud_time_left = HUD_START_TIME;
    uint8_t hud_powerups = 0;
    uint8_t shown_hud_time = 0xFF;
    uint8_t shown_hud_powerups = 0xFF;
    uint32_t shown_hud_points = 0xFFFFFFFFUL;
    int page;
    int arg;

    if (!retro_require_386()) return 1;

    for (arg = 1; arg < argc; arg++) {
        if (strcmp(argv[arg], "-auto") == 0) auto_mode = 1;
        if (strcmp(argv[arg], "-auto-wrap") == 0) {
            auto_mode = 1;
            auto_turn_frame = AUTO_WRAP_TURN_FRAME;
            auto_total_frames = AUTO_WRAP_TOTAL_FRAMES;
        }
    }

    make_tiles();
    make_map();
    make_runner_frame(0);
    make_runner_frame(1);
    make_runner_mirrors();
    make_cloud_phase_parts();

    memset(&band_config, 0, sizeof(band_config));
    band_config.base_offset = 0;
    band_config.screen_stride = SCREEN_STRIDE;
    band_config.tile_cache_addr = TILE_CACHE;
    band_config.tile_stride = TILE_BYTES;
    band_config.band_count = 4;
    band_config.bands = g_band_defs;
    band_result = retro_modex_band_scroller_init(
        &g_band_scroller, &band_config);
    if (band_result != RETRO_MODEX_BAND_OK) {
        printf("Could not configure Mode X bands (%d).\n", band_result);
        return 1;
    }

    if (retro_modex_init_ex(SCREEN_HEIGHT, SCREEN_STRIDE, &video_state) !=
        RETRO_MODEX_OK) {
        printf("Could not initialize 320x200 Mode X.\n");
        return 1;
    }

    retro_modex_palette_set_range(0, 24, g_palette);
    retro_keyboard_init();
    retro_text_init(&g_hud_text, retro_font_get_bios_8x8(), SCREEN_STRIDE);

    retro_pageflip_init_custom(&g_pageflip,
        PAGE_A_OFFSET, PAGE_B_OFFSET, MAIN_PAGE_BYTES,
        SCREEN_STRIDE, MAIN_BUFFER_ROWS);
    g_pageflip.vram_row_offset = MAIN_ROW_OFFSET;

    memset(&config, 0, sizeof(config));
    config.map_width = MAP_WIDTH;
    config.map_height = MAP_HEIGHT;
    config.tile_size = TILE_SIZE;
    config.screen_width = SCREEN_WIDTH;
    config.screen_height = PLAYFIELD_HEIGHT;
    config.screen_stride = SCREEN_STRIDE;
    config.tile_cache_addr = TILE_CACHE;
    config.tile_stride = TILE_BYTES;
    config.buffer_tiles_x = BUFFER_TILES_X;
    config.primary_bytes = PRIMARY_BYTES;
    config.buffer_pixel_rows = MAIN_BUFFER_ROWS;
    config.vram_row_offset = MAIN_ROW_OFFSET;
    config.map_data = g_map;
    retro_modex_tilemap_init(&g_tilemap, &config);
    retro_modex_tilemap_get_max_scroll(&g_tilemap, &max_camera_x,
                                        &ignored_max_y);

    upload_assets();
    retro_modex_tilemap_set_scroll(&g_tilemap, 0, 0);
    retro_modex_tilemap_draw_initial_page(&g_tilemap, 0, &g_pageflip);
    retro_modex_tilemap_draw_initial_page(&g_tilemap, 1, &g_pageflip);
    band_result = retro_modex_band_scroller_draw_initial(&g_band_scroller);
    if (band_result != RETRO_MODEX_BAND_OK) {
        retro_keyboard_shutdown();
        retro_modex_shutdown();
        printf("Could not draw Mode X bands (%d).\n", band_result);
        return 1;
    }
    draw_hud_labels();
    draw_hud_values(hud_lives, hud_time_left, hud_powerups, hud_points);
    shown_hud_time = hud_time_left;
    shown_hud_powerups = hud_powerups;
    shown_hud_points = hud_points;

    retro_splitscreen_set(PLAYFIELD_HEIGHT, 1);

    for (page = 0; page < 2; page++) {
        prepare_cloud_sprites(page);
        for (cloud = 0; cloud < CLOUD_COUNT; cloud++) {
            save_draw_cloud_group(cloud, page);
        }
        runner_vram[page] = retro_modex_tilemap_calc_sprite_vram(
            &g_tilemap, player_x, player_y, &x_offset) +
            page_vram_offset(page);
        modex_save_bg_latch(runner_vram[page], runner_scratch_addr(page),
                            SCREEN_STRIDE);
        modex_sprite_blit_fast(runner_vram[page], RUNNER_CACHE,
                               SCREEN_STRIDE, x_offset);
        runner_drawn[page] = 1;
    }
    retro_pageflip_flip(&g_pageflip, 0, 0);

    while (running) {
        int render_page = retro_pageflip_get_draw_page(&g_pageflip);

        retro_keyboard_update();
        if (!auto_mode && retro_key_down(KEY_ESC)) {
            running = 0;
            continue;
        }

        move_x = 0;
        if (auto_mode) {
            if (auto_frame < auto_turn_frame) {
                move_x = MOVE_SPEED;
                facing_left = 0;
            } else {
                move_x = -MOVE_SPEED;
                facing_left = 1;
            }
        } else if ((retro_key_down(KEY_RIGHT) || retro_key_down(KEY_D)) &&
            !(retro_key_down(KEY_LEFT) || retro_key_down(KEY_A))) {
            move_x = MOVE_SPEED;
            facing_left = 0;
        } else if ((retro_key_down(KEY_LEFT) || retro_key_down(KEY_A)) &&
                   !(retro_key_down(KEY_RIGHT) || retro_key_down(KEY_D))) {
            move_x = -MOVE_SPEED;
            facing_left = 1;
        }

        player_x += move_x;
        if (player_x < 0) player_x = 0;
        if (player_x > MAP_WIDTH * TILE_SIZE - TILE_SIZE) {
            player_x = MAP_WIDTH * TILE_SIZE - TILE_SIZE;
        }
        if (player_x > furthest_player_x) {
            furthest_player_x = player_x;
            hud_points = (uint32_t)furthest_player_x * 10UL;
            hud_powerups = (uint8_t)(furthest_player_x / 768);
            if (hud_powerups > 9) hud_powerups = 9;
        }
        if (++hud_frame_tick >= HUD_FPS) {
            hud_frame_tick = 0;
            if (hud_time_left > 0) hud_time_left--;
        }

        if (on_ground && ((auto_mode &&
                   (auto_frame == 70 ||
                    auto_frame == auto_turn_frame + 50)) ||
                  retro_key_pressed(KEY_SPACE) ||
                          retro_key_pressed(KEY_W) ||
                          retro_key_pressed(KEY_UP))) {
            velocity_y = JUMP_VELOCITY;
            on_ground = 0;
        }

        if (!on_ground) {
            velocity_y += GRAVITY;
            if (velocity_y > MAX_FALL_SPEED) velocity_y = MAX_FALL_SPEED;
            player_y += velocity_y;
            if (player_y >= RUNNER_GROUND_Y) {
                player_y = RUNNER_GROUND_Y;
                velocity_y = 0;
                on_ground = 1;
            }
        }

        if (move_x != 0) animation_tick++;
        else animation_tick = 0;

        old_camera_x = camera_x;
        desired_camera = player_x - CAMERA_ANCHOR_X;
        if (desired_camera < 0) desired_camera = 0;
        if (desired_camera > max_camera_x) desired_camera = max_camera_x;
        if (desired_camera > camera_x + CAMERA_SCROLL_SPEED) {
            camera_x += CAMERA_SCROLL_SPEED;
        } else if (desired_camera < camera_x - CAMERA_SCROLL_SPEED) {
            camera_x -= CAMERA_SCROLL_SPEED;
        } else {
            camera_x = desired_camera;
        }
        camera_delta = camera_x - old_camera_x;
        direction = camera_delta > 0 ? 1 : (camera_delta < 0 ? -1 : 0);

        if (direction != 0) {
            move_clouds(direction);
            band_result = retro_modex_band_scroller_prepare(
                &g_band_scroller, direction);
            if (band_result != RETRO_MODEX_BAND_OK) {
                running = 0;
                continue;
            }
        }

        retro_modex_tilemap_set_scroll(&g_tilemap, camera_x, 0);
        prepare_cloud_sprites(render_page);
        new_runner_vram = retro_modex_tilemap_calc_sprite_vram(
            &g_tilemap, player_x, player_y, &x_offset) +
            page_vram_offset(render_page);
        runner_source = RUNNER_CACHE;
        if (!on_ground || (move_x != 0 && ((animation_tick >> 2) & 1))) {
            runner_source += RUNNER_FRAME_BYTES;
        }
        if (facing_left) runner_source += 2 * RUNNER_FRAME_BYTES;

        if (runner_drawn[render_page]) {
            modex_restore_bg_latch(runner_vram[render_page],
                runner_scratch_addr(render_page), SCREEN_STRIDE);
        }
        for (cloud = CLOUD_COUNT - 1; cloud >= 0; cloud--) {
            restore_cloud_group(cloud, render_page);
        }

        retro_modex_tilemap_stream_tiles_page(
            &g_tilemap, render_page, &g_pageflip);

        for (cloud = 0; cloud < CLOUD_COUNT; cloud++) {
            save_draw_cloud_group(cloud, render_page);
        }
        modex_save_bg_latch(new_runner_vram,
                    runner_scratch_addr(render_page),
                            SCREEN_STRIDE);
        modex_sprite_blit_fast(new_runner_vram, runner_source,
                               SCREEN_STRIDE, x_offset);

        runner_vram[render_page] = new_runner_vram;
        runner_drawn[render_page] = 1;
        retro_modex_tilemap_commit_frame_page(&g_tilemap, render_page);

        retro_pageflip_flip(&g_pageflip,
            camera_x % (BUFFER_TILES_X * TILE_SIZE), 0);

        if (direction != 0) {
            band_result = retro_modex_band_scroller_apply(
                &g_band_scroller);
            if (band_result != RETRO_MODEX_BAND_OK) running = 0;
        }

        if (hud_time_left != shown_hud_time ||
            hud_powerups != shown_hud_powerups ||
            hud_points != shown_hud_points) {
            draw_hud_values(hud_lives, hud_time_left,
                            hud_powerups, hud_points);
            shown_hud_time = hud_time_left;
            shown_hud_powerups = hud_powerups;
            shown_hud_points = hud_points;
        }

        if (auto_mode && ++auto_frame >= auto_total_frames) running = 0;
    }

    retro_keyboard_shutdown();
    retro_splitscreen_disable();
    retro_modex_shutdown();

    if (band_result != RETRO_MODEX_BAND_OK) {
        printf("Mode X band scroller failed (%d).\n", band_result);
        return 1;
    }

    printf("Mode X parallax demo complete.\n");
    printf("Sparse sky clouds moved with the hardware tilemap.\n");
    printf("Seven cloud sprites shifted at independent depth rates.\n");
    printf("Main hardware playfield shifted at 2 pixels per frame.\n");
    printf("Four bands averaged 4, 6, 8, and 10 pixels per camera step.\n");
    if (auto_mode) {
        printf("Auto smoke completed %u right/left frames.\n",
               auto_total_frames);
    }
    return 0;
}
