/*
 * Hardware Scrolling Demo
 *
 * Demonstrates:
 *  - VGA hardware scrolling via CRTC start address
 *  - Pixel-level panning (0-7 pixels)
 *  - Virtual screen larger than visible area
 *  - Sprites moving on a scrolling background
 */

#include <stdio.h>
#include <stdlib.h>
#include <conio.h>

#include "retro/sprite_engine.h"
#include "retro/sprite_cache.h"
#include "retro/sprite_sheet.h"
#include "retro/vga.h"

/* Screen dimensions */
#define VISIBLE_WIDTH   640
#define VISIBLE_HEIGHT  480
#define BYTES_PER_LINE  80      /* 640 / 8 */

/* Virtual screen: larger than visible for scrolling room */
#define VIRTUAL_WIDTH   800     /* Extra columns for horizontal scroll */
#define VIRTUAL_HEIGHT  600     /* Extra rows for vertical scroll */
#define VIRTUAL_BYTES_PER_LINE  100  /* 800 / 8 */

/* Scroll limits (in bytes/pixels) */
#define MAX_SCROLL_X    (VIRTUAL_WIDTH - VISIBLE_WIDTH)
#define MAX_SCROLL_Y    (VIRTUAL_HEIGHT - VISIBLE_HEIGHT)

/* Simple test sprite (8x8 arrow) */
#define ARROW_WIDTH     8
#define ARROW_HEIGHT    8
#define ARROW_STRIDE    1

static const uint8_t g_arrow_mask[8] = {
    0x80, 0xC0, 0xE0, 0xF0, 0xF0, 0xE0, 0xC0, 0x80
};

static const uint8_t g_arrow_plane0[8] = {
    0x80, 0xC0, 0xE0, 0xF0, 0xF0, 0xE0, 0xC0, 0x80
};

static const uint8_t g_arrow_plane1[8] = {
    0x00, 0x40, 0x60, 0x70, 0x70, 0x60, 0x40, 0x00
};

static const uint8_t g_arrow_plane2[8] = { 0 };
static const uint8_t g_arrow_plane3[8] = { 0 };

static const RetroSpriteSheetSource g_arrow_sheet = {
    g_arrow_mask,
    { g_arrow_plane0, g_arrow_plane1, g_arrow_plane2, g_arrow_plane3 },
    ARROW_WIDTH,
    ARROW_HEIGHT,
    ARROW_STRIDE,
    ARROW_STRIDE,
    1,
    0
};

/* Scrolling state */
static int16_t g_scroll_x = 0;  /* In pixels */
static int16_t g_scroll_y = 0;  /* In pixels */
static int16_t g_scroll_dx = 1;
static int16_t g_scroll_dy = 1;

static RetroSpriteHandle g_arrow_handle;

static void draw_test_pattern(void)
{
    /*
     * Draw a simple grid pattern to make scrolling visible.
     * This writes directly to VRAM for demonstration purposes.
     */
    uint8_t RETRO_FAR *vram = (uint8_t RETRO_FAR *)0xA0000000UL;
    uint16_t y, x;

    /* Enable all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);

    /* Draw horizontal lines every 32 pixels */
    outp(VGA_GRAPH_INDEX, 0x00);  /* Set/Reset */
    outp(VGA_GRAPH_DATA, 0x02);   /* Green */
    outp(VGA_GRAPH_INDEX, 0x01);  /* Enable Set/Reset */
    outp(VGA_GRAPH_DATA, 0x0F);
    outp(VGA_GRAPH_INDEX, 0x08);  /* Bit Mask */
    outp(VGA_GRAPH_DATA, 0xFF);

    for (y = 0; y < VISIBLE_HEIGHT; y += 32) {
        uint32_t row_offset = (uint32_t)y * BYTES_PER_LINE;
        for (x = 0; x < BYTES_PER_LINE; ++x) {
            vram[row_offset + x] = 0xFF;
        }
    }

    /* Draw vertical lines every 32 pixels (every 4 bytes) */
    outp(VGA_GRAPH_INDEX, 0x00);
    outp(VGA_GRAPH_DATA, 0x04);   /* Red */

    for (y = 0; y < VISIBLE_HEIGHT; ++y) {
        uint32_t row_offset = (uint32_t)y * BYTES_PER_LINE;
        for (x = 0; x < BYTES_PER_LINE; x += 4) {
            vram[row_offset + x] = 0x80;  /* Single pixel at byte boundary */
        }
    }

    /* Disable Set/Reset */
    outp(VGA_GRAPH_INDEX, 0x01);
    outp(VGA_GRAPH_DATA, 0x00);
}

static void update_scroll(void)
{
    g_scroll_x += g_scroll_dx;
    g_scroll_y += g_scroll_dy;

    /* Bounce at edges */
    if (g_scroll_x <= 0 || g_scroll_x >= MAX_SCROLL_X) {
        g_scroll_dx = -g_scroll_dx;
        g_scroll_x += g_scroll_dx;
    }
    if (g_scroll_y <= 0 || g_scroll_y >= MAX_SCROLL_Y) {
        g_scroll_dy = -g_scroll_dy;
        g_scroll_y += g_scroll_dy;
    }
}

static void apply_scroll(void)
{
    uint16_t byte_x = (uint16_t)(g_scroll_x >> 3);  /* Convert pixels to bytes */
    uint8_t pixel_pan = (uint8_t)(g_scroll_x & 7);  /* Remaining 0-7 pixels */
    uint16_t start_offset = (uint16_t)(g_scroll_y * BYTES_PER_LINE + byte_x);

    retro_vga_set_display_start(start_offset);
    retro_vga_set_pixel_pan(pixel_pan);
}

int main(void)
{
    RetroSpriteEngineConfig engine_cfg;
    RetroSpriteCacheConfig cache_cfg;
    RetroSpritePlacement arrow_pos;
    bool running = true;

    printf("Hardware Scrolling Demo\n");
    printf("Watch the screen scroll automatically.\n");
    printf("Press ESC to quit...\n");
    getch();

    /* Initialize engine */
    engine_cfg.screen_width = VISIBLE_WIDTH;
    engine_cfg.screen_height = VISIBLE_HEIGHT;
    engine_cfg.bytes_per_scanline = BYTES_PER_LINE;
    engine_cfg.vram_bytes = 256UL * 1024UL;
    engine_cfg.invisible_margin_pixels = 16;
    engine_cfg.frontbuffer_segment = 0xA000;
    engine_cfg.backbuffer_segment = 0x0000;

    cache_cfg.max_entries = 8;
    cache_cfg.vram_budget_bytes = 200UL * 1024UL;
    cache_cfg.staging_buffer_bytes = 16UL * 1024UL;

    if (!retro_sprite_engine_init(&engine_cfg, &cache_cfg)) {
        printf("Failed to init sprite engine\n");
        return 1;
    }

    /* Stage arrow sprite */
    if (!retro_sprite_cache_stage_sheet_frame(&g_arrow_sheet, 0, &g_arrow_handle)) {
        printf("Failed to stage arrow sprite\n");
        retro_sprite_engine_shutdown();
        return 1;
    }

    /* Set graphics mode */
    retro_vga_set_mode(VGA_MODE_12H);

    /* Draw test pattern */
    draw_test_pattern();

    /* Fixed sprite position (center of visible area) */
    arrow_pos.x = (VISIBLE_WIDTH / 2) & ~7;  /* Byte-aligned */
    arrow_pos.y = VISIBLE_HEIGHT / 2;

    /* Main loop */
    while (running) {
        if (kbhit()) {
            int key = getch();
            if (key == 27) {
                running = false;
            }
        }

        retro_vga_wait_vsync();

        /* Update scroll position */
        update_scroll();
        apply_scroll();

        /* Draw sprite at fixed screen position */
        retro_sprite_engine_begin_frame(0);
        retro_sprite_engine_draw_cached(&g_arrow_handle, &arrow_pos);
        retro_sprite_engine_end_frame();
    }

    /* Restore text mode */
    retro_vga_set_mode(VGA_MODE_TEXT);

    retro_sprite_engine_shutdown();
    printf("Demo finished.\n");
    return 0;
}
