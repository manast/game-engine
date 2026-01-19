/*
 * test_sprite_vram.c - Unit tests for sprite VRAM address calculation
 * 
 * Tests both WORLD coordinate and SCREEN coordinate modes.
 * 
 * WORLD coordinates: sprite.world_x/y is position in the world
 *   screen_pos = world_pos - scroll
 *   Used by: platformers, adventure games
 * 
 * SCREEN coordinates: sprite.x/y is position on screen (0,0 = top-left)
 *   The sprite stays at same screen position when camera scrolls.
 *   Used by: shmups, UI elements
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

/* Test framework */
static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (!(cond)) { \
        printf("FAIL: %s\n  %s\n", __func__, msg); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define TEST_ASSERT_EQ(expected, actual, msg) do { \
    if ((expected) != (actual)) { \
        printf("FAIL: %s\n  %s\n  Expected: %d, Got: %d\n", \
               __func__, msg, (int)(expected), (int)(actual)); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define TEST_PASS() do { \
    printf("PASS: %s\n", __func__); \
    g_tests_passed++; \
} while(0)

/*============================================================================
 * VRAM CALCULATION FUNCTIONS (extracted for testing)
 *============================================================================*/

/* Configuration for horizontal scroller (stride 168) */
typedef struct {
    int16_t scroll_x;
    int16_t scroll_y;
    uint16_t screen_stride;      /* Bytes per row (e.g., 168 for horiz) */
    uint16_t buffer_tiles_x;     /* Buffer width in tiles (e.g., 21) */
    uint16_t buffer_pixel_rows;  /* Buffer height in pixels (e.g., 0 = no wrap) */
    uint16_t tile_size;          /* Pixels per tile (16) */
} tilemap_config_t;

/* Configuration for vertical scroller (stride 256, circular buffer) */
typedef struct {
    int16_t scroll_x;
    int16_t scroll_y;
    uint16_t screen_stride;      /* 256 for wide stride */
    uint16_t buffer_tiles_x;     /* 24 for shmup */
    uint16_t buffer_pixel_rows;  /* 256 for circular buffer */
    uint16_t tile_size;          /* 16 */
} vscroll_config_t;

/*
 * Calculate VRAM address for sprite at WORLD coordinates.
 * The sprite's screen position = world_pos - scroll_pos.
 * 
 * Used by: platformers, adventure games where sprites move in the world
 */
uint16_t calc_sprite_vram_world(const tilemap_config_t *cfg,
                                 int16_t world_x, int16_t world_y,
                                 uint8_t *x_offset)
{
    int16_t screen_x, screen_y;
    int16_t buffer_width_px;
    int16_t crtc_byte_x;
    int16_t sprite_byte_x;
    int16_t buf_pixel_y;
    
    /* Screen position = world position - scroll */
    screen_x = world_x - cfg->scroll_x;
    screen_y = world_y - cfg->scroll_y;
    
    /* Buffer width in pixels */
    buffer_width_px = cfg->buffer_tiles_x * cfg->tile_size;
    
    /* CRTC start byte (where VGA starts reading for screen row 0) */
    crtc_byte_x = (cfg->scroll_x % buffer_width_px) >> 2;
    
    /* Sprite's byte position = CRTC start + screen X offset */
    sprite_byte_x = crtc_byte_x + (screen_x >> 2);
    
    /* Sub-pixel offset (0-3) */
    *x_offset = screen_x & 3;
    
    /* Y position in buffer (with optional circular wrap) */
    if (cfg->buffer_pixel_rows > 0) {
        buf_pixel_y = (cfg->scroll_y + screen_y) % cfg->buffer_pixel_rows;
    } else {
        buf_pixel_y = world_y;  /* No wrap, world Y = buffer Y */
    }
    
    return (uint16_t)buf_pixel_y * cfg->screen_stride + sprite_byte_x;
}

/*
 * Calculate VRAM address for sprite at SCREEN coordinates.
 * The sprite's position is relative to the screen (0,0 = top-left corner).
 * When scroll changes, the sprite stays at the same screen position.
 * 
 * Used by: shmups, UI elements, HUD
 * 
 * Math:
 *   buf_origin = scroll % buffer_size  (where VGA starts reading)
 *   sprite_buf_pos = buf_origin + screen_pos
 *   vram = sprite_buf_pos (with wrap)
 */
uint16_t calc_sprite_vram_screen(const vscroll_config_t *cfg,
                                  int16_t screen_x, int16_t screen_y,
                                  uint8_t *x_offset)
{
    int16_t buffer_width_px;
    int16_t buf_origin_x;     /* Where VGA starts reading horizontally */
    int16_t buf_origin_y;     /* Where VGA starts reading vertically */
    int16_t sprite_buf_x;     /* Sprite's X position in buffer */
    int16_t sprite_buf_y;     /* Sprite's Y position in buffer */
    int16_t sprite_byte_x;
    
    /* Buffer dimensions in pixels */
    buffer_width_px = cfg->buffer_tiles_x * cfg->tile_size;
    
    /* Buffer origin (where screen starts in the circular buffer) */
    buf_origin_x = cfg->scroll_x % buffer_width_px;
    buf_origin_y = cfg->scroll_y % cfg->buffer_pixel_rows;
    
    /* Sprite's buffer position = origin + screen position */
    sprite_buf_x = buf_origin_x + screen_x;
    sprite_buf_y = (buf_origin_y + screen_y) % cfg->buffer_pixel_rows;
    
    /* Convert X to byte offset (4 pixels per byte in Mode X) */
    sprite_byte_x = sprite_buf_x >> 2;
    
    /* Sub-pixel offset (0-3) */
    *x_offset = sprite_buf_x & 3;
    
    return (uint16_t)sprite_buf_y * cfg->screen_stride + sprite_byte_x;
}

/*============================================================================
 * TEST CASES - WORLD COORDINATES (platformer style)
 *============================================================================*/

void test_world_no_scroll(void)
{
    tilemap_config_t cfg = {
        .scroll_x = 0, .scroll_y = 0,
        .screen_stride = 168,
        .buffer_tiles_x = 21,
        .buffer_pixel_rows = 0,  /* No vertical wrap */
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram;
    
    /* Sprite at world (100, 50), no scroll -> screen (100, 50) */
    vram = calc_sprite_vram_world(&cfg, 100, 50, &x_offset);
    
    /* Expected: row 50, byte 100/4 = 25 */
    TEST_ASSERT_EQ(50 * 168 + 25, vram, "VRAM at (100,50) no scroll");
    TEST_ASSERT_EQ(0, x_offset, "x_offset at 100 (divisible by 4)");
    
    TEST_PASS();
}

void test_world_with_scroll(void)
{
    tilemap_config_t cfg = {
        .scroll_x = 64, .scroll_y = 32,
        .screen_stride = 168,
        .buffer_tiles_x = 21,
        .buffer_pixel_rows = 0,
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram;
    
    /* Sprite at world (164, 82), scroll (64, 32) -> screen (100, 50) */
    vram = calc_sprite_vram_world(&cfg, 164, 82, &x_offset);
    
    /* crtc_byte_x = (64 % 336) >> 2 = 16 */
    /* sprite_byte = 16 + (100 >> 2) = 16 + 25 = 41 */
    /* buf_y = 82 (no wrap) */
    /* vram = 82 * 168 + 41 = 13816 + 41 = 13857 */
    TEST_ASSERT_EQ(82 * 168 + 41, vram, "VRAM at world(164,82) scroll(64,32)");
    TEST_ASSERT_EQ(0, x_offset, "x_offset at screen x=100");
    
    TEST_PASS();
}

void test_world_x_offset(void)
{
    tilemap_config_t cfg = {
        .scroll_x = 0, .scroll_y = 0,
        .screen_stride = 168,
        .buffer_tiles_x = 21,
        .buffer_pixel_rows = 0,
        .tile_size = 16
    };
    uint8_t x_offset;
    
    /* Test x_offset for various positions */
    calc_sprite_vram_world(&cfg, 0, 0, &x_offset);
    TEST_ASSERT_EQ(0, x_offset, "x_offset at x=0");
    
    calc_sprite_vram_world(&cfg, 1, 0, &x_offset);
    TEST_ASSERT_EQ(1, x_offset, "x_offset at x=1");
    
    calc_sprite_vram_world(&cfg, 2, 0, &x_offset);
    TEST_ASSERT_EQ(2, x_offset, "x_offset at x=2");
    
    calc_sprite_vram_world(&cfg, 3, 0, &x_offset);
    TEST_ASSERT_EQ(3, x_offset, "x_offset at x=3");
    
    calc_sprite_vram_world(&cfg, 4, 0, &x_offset);
    TEST_ASSERT_EQ(0, x_offset, "x_offset at x=4");
    
    TEST_PASS();
}

/*============================================================================
 * TEST CASES - SCREEN COORDINATES (shmup style, vertical scroller)
 *============================================================================*/

void test_screen_no_scroll(void)
{
    vscroll_config_t cfg = {
        .scroll_x = 0, .scroll_y = 0,
        .screen_stride = 256,
        .buffer_tiles_x = 24,      /* 384 pixels */
        .buffer_pixel_rows = 256,  /* Circular buffer */
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram;
    
    /* Sprite at screen (100, 50), no scroll */
    /* buf_origin = (0, 0) */
    /* sprite_buf = (100, 50) */
    /* vram = 50 * 256 + 25 = 12825 */
    vram = calc_sprite_vram_screen(&cfg, 100, 50, &x_offset);
    
    TEST_ASSERT_EQ(50 * 256 + 25, vram, "VRAM at screen(100,50) no scroll");
    TEST_ASSERT_EQ(0, x_offset, "x_offset at 100");
    
    TEST_PASS();
}

void test_screen_vertical_scroll(void)
{
    vscroll_config_t cfg = {
        .scroll_x = 0, .scroll_y = 100,
        .screen_stride = 256,
        .buffer_tiles_x = 24,
        .buffer_pixel_rows = 256,
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram;
    
    /* Sprite at screen (100, 50), scroll_y = 100 */
    /* buf_origin_y = 100 % 256 = 100 */
    /* sprite_buf_y = (100 + 50) % 256 = 150 */
    /* vram = 150 * 256 + 25 */
    vram = calc_sprite_vram_screen(&cfg, 100, 50, &x_offset);
    
    TEST_ASSERT_EQ(150 * 256 + 25, vram, "VRAM at screen(100,50) scroll_y=100");
    
    TEST_PASS();
}

void test_screen_vertical_scroll_wrap(void)
{
    vscroll_config_t cfg = {
        .scroll_x = 0, .scroll_y = 220,
        .screen_stride = 256,
        .buffer_tiles_x = 24,
        .buffer_pixel_rows = 256,
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram;
    
    /* Sprite at screen (100, 50), scroll_y = 220 */
    /* buf_origin_y = 220 % 256 = 220 */
    /* sprite_buf_y = (220 + 50) % 256 = 270 % 256 = 14 (WRAP!) */
    /* vram = 14 * 256 + 25 */
    vram = calc_sprite_vram_screen(&cfg, 100, 50, &x_offset);
    
    TEST_ASSERT_EQ(14 * 256 + 25, vram, "VRAM wraps at buffer boundary");
    
    TEST_PASS();
}

void test_screen_large_scroll(void)
{
    vscroll_config_t cfg = {
        .scroll_x = 0, .scroll_y = 1000,
        .screen_stride = 256,
        .buffer_tiles_x = 24,
        .buffer_pixel_rows = 256,
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram;
    
    /* Sprite at screen (100, 100), scroll_y = 1000 */
    /* buf_origin_y = 1000 % 256 = 232 */
    /* sprite_buf_y = (232 + 100) % 256 = 332 % 256 = 76 */
    /* vram = 76 * 256 + 25 */
    vram = calc_sprite_vram_screen(&cfg, 100, 100, &x_offset);
    
    TEST_ASSERT_EQ(76 * 256 + 25, vram, "VRAM with large scroll_y");
    
    TEST_PASS();
}

void test_screen_consecutive_frames(void)
{
    vscroll_config_t cfg = {
        .scroll_x = 0, .scroll_y = 0,
        .screen_stride = 256,
        .buffer_tiles_x = 24,
        .buffer_pixel_rows = 256,
        .tile_size = 16
    };
    uint8_t x_offset;
    uint16_t vram_prev, vram_curr;
    int16_t screen_y = 100;  /* Player at screen Y = 100 */
    
    /* Frame 0: scroll_y = 0 */
    cfg.scroll_y = 0;
    vram_prev = calc_sprite_vram_screen(&cfg, 100, screen_y, &x_offset);
    TEST_ASSERT_EQ(100 * 256 + 25, vram_prev, "Frame 0 VRAM");
    
    /* Frame 1: scroll_y = 1 (scrolled 1 pixel up) */
    cfg.scroll_y = 1;
    vram_curr = calc_sprite_vram_screen(&cfg, 100, screen_y, &x_offset);
    TEST_ASSERT_EQ(101 * 256 + 25, vram_curr, "Frame 1 VRAM (1 row down)");
    
    /* The OLD vram (row 100) now displays at screen Y = 100 - 1 = 99 */
    /* The NEW vram (row 101) displays at screen Y = 100 */
    /* We must restore row 100 to erase old sprite! */
    TEST_ASSERT(vram_curr != vram_prev, "VRAM changes each frame during scroll");
    
    /* Frame 2: scroll_y = 2 */
    cfg.scroll_y = 2;
    vram_prev = vram_curr;
    vram_curr = calc_sprite_vram_screen(&cfg, 100, screen_y, &x_offset);
    TEST_ASSERT_EQ(102 * 256 + 25, vram_curr, "Frame 2 VRAM");
    
    TEST_PASS();
}

void test_screen_sprite_stays_at_same_screen_pos(void)
{
    /* This test verifies that a sprite at screen coordinates 
     * stays at the SAME screen position even as scroll changes. */
    vscroll_config_t cfg = {
        .scroll_x = 0, .scroll_y = 0,
        .screen_stride = 256,
        .buffer_tiles_x = 24,
        .buffer_pixel_rows = 256,
        .tile_size = 16
    };
    uint8_t x_offset;
    int16_t screen_x = 160, screen_y = 100;
    
    /* For multiple scroll values, verify the math is consistent:
     * buf_origin + screen_pos = VRAM position
     * VGA displays VRAM at: screen_row = (vram_row - buf_origin) % buffer
     * So screen_row should always equal screen_y! */
    
    int scroll_values[] = {0, 1, 50, 100, 200, 255, 256, 500, 1000};
    int i;
    
    for (i = 0; i < sizeof(scroll_values)/sizeof(scroll_values[0]); i++) {
        int16_t scroll_y = scroll_values[i];
        cfg.scroll_y = scroll_y;
        
        uint16_t vram = calc_sprite_vram_screen(&cfg, screen_x, screen_y, &x_offset);
        
        /* Calculate which screen row this VRAM address displays at */
        int16_t buf_origin_y = scroll_y % 256;
        int16_t vram_row = vram / 256;  /* Which buffer row */
        int16_t displayed_screen_row = (vram_row - buf_origin_y + 256) % 256;
        
        /* Should always display at screen_y! */
        TEST_ASSERT_EQ(screen_y, displayed_screen_row, 
                      "Sprite should display at same screen Y regardless of scroll");
    }
    
    TEST_PASS();
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("=== Sprite VRAM Calculation Tests ===\n\n");
    
    printf("--- WORLD Coordinate Tests ---\n");
    test_world_no_scroll();
    test_world_with_scroll();
    test_world_x_offset();
    
    printf("\n--- SCREEN Coordinate Tests ---\n");
    test_screen_no_scroll();
    test_screen_vertical_scroll();
    test_screen_vertical_scroll_wrap();
    test_screen_large_scroll();
    test_screen_consecutive_frames();
    test_screen_sprite_stays_at_same_screen_pos();
    
    printf("\n=== Results: %d passed, %d failed ===\n", 
           g_tests_passed, g_tests_failed);
    
    return g_tests_failed > 0 ? 1 : 0;
}
