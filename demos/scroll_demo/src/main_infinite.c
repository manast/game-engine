/*
 * Infinite Scrolling Demo with Bouncing Balls
 *
 * Demonstrates:
 *  - VGA Mode 0Dh (320x200x16) with hardware scrolling
 *  - Virtual screen with scroll slack buffer
 *  - Infinite scrolling in all 4 directions
 *  - Tile-based background that wraps
 *  - Sprites bouncing relative to scroll position
 *  - VRAM-cached sprites (no far pointer overhead)
 *
 * Memory Layout (Mode 0Dh):
 *   Screen stride: VIRTUAL_STRIDE bytes (not 40!)
 *   0x0000 - visible + scroll buffer
 *   SPRITE_CACHE_BASE - cached sprite data
 *   BG_SCRATCH_BASE - per-sprite background saves
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* Visible screen dimensions */
#define VISIBLE_WIDTH   320
#define VISIBLE_HEIGHT  200
#define VISIBLE_STRIDE  40  /* 320/8 bytes */

/*
 * Virtual screen for hardware scrolling.
 * We need extra pixels beyond visible to scroll into:
 *   - 16 extra pixels horizontally (2 bytes) = 1 tile column
 *   - 16 extra pixels vertically = 1 tile row
 * 
 * Virtual: 336x216 pixels = 42 bytes x 216 rows = 9072 bytes per plane
 */
#define VIRTUAL_WIDTH   336
#define VIRTUAL_HEIGHT  216
#define VIRTUAL_STRIDE  42  /* 336/8 bytes */

/* Scroll limits in pixels */
#define MAX_SCROLL_X    (VIRTUAL_WIDTH - VISIBLE_WIDTH)    /* 16 pixels */
#define MAX_SCROLL_Y    (VIRTUAL_HEIGHT - VISIBLE_HEIGHT)  /* 16 rows */

/* VRAM layout */
#define VIRTUAL_SIZE        (VIRTUAL_STRIDE * VIRTUAL_HEIGHT)  /* 9072 bytes */
#define SPRITE_CACHE_BASE   0x3000  /* After virtual screen + safety margin */
#define BG_SCRATCH_BASE     0x5000  /* Per-sprite background saves */
#define BG_SLOT_SIZE        32      /* 2 bytes * 16 rows per sprite */

/* Sprite constants */
#define MAX_BALLS       8
#define INITIAL_BALLS   4
#define NUM_COLORS      4
#define SPRITE_SIZE     16
#define SPRITE_DATA_SIZE 256  /* 4 planes x 64 bytes interleaved */

/* World coordinates (infinite scrolling simulation) */
static int32_t g_world_x = 0;  /* World scroll position in pixels */
static int32_t g_world_y = 0;
static int16_t g_scroll_dx = 1;
static int16_t g_scroll_dy = 1;

/* Cached sprite offsets in VRAM */
static uint16_t g_sprite_cache_offsets[NUM_COLORS];

/* Temporary buffer for uploading sprites to VRAM */
static uint8_t g_sprite_upload_buf[SPRITE_DATA_SIZE];

/* 16x16 ball mask */
static const uint8_t g_mask[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

/* Ball shape data */
static const uint8_t g_shape[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

static const uint8_t g_empty[32] = {0};

typedef struct {
    int16_t x, y;          /* Position in world coordinates */
    int16_t dx, dy;        /* Velocity */
    uint16_t last_screen_offset;
    uint16_t bg_scratch_offset;
    bool bg_valid;
    uint8_t color;
} Ball;

static Ball g_balls[MAX_BALLS];
static uint8_t g_render_order[MAX_BALLS];
static uint8_t g_ball_count = INITIAL_BALLS;

/*
 * Convert separate mask+planes to interleaved format.
 */
static void interleave_sprite(const uint8_t *mask, const uint8_t *planes[4], uint8_t *out)
{
    uint8_t plane, row;
    uint8_t *p = out;
    
    for (plane = 0; plane < 4; plane++) {
        for (row = 0; row < 16; row++) {
            *p++ = mask[row * 2];
            *p++ = planes[plane][row * 2];
            *p++ = mask[row * 2 + 1];
            *p++ = planes[plane][row * 2 + 1];
        }
    }
}

/*
 * Upload interleaved sprite data to VRAM cache.
 * Sprite data goes to all 4 planes at the same offset.
 */
static void upload_sprite_to_vram(uint16_t vram_offset, const uint8_t *data)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint8_t plane;
    uint16_t i;
    
    /* Write each plane's 64 bytes to the same offset in different planes */
    for (plane = 0; plane < 4; plane++) {
        /* Select plane */
        outp(0x3C4, 0x02);
        outp(0x3C5, 1 << plane);
        
        /* Copy 64 bytes for this plane */
        for (i = 0; i < 64; i++) {
            vram[vram_offset + i] = data[plane * 64 + i];
        }
    }
    
    /* Restore all planes enabled */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
}

/*
 * Initialize all color variants of the ball sprite into VRAM cache.
 */
static void init_sprite_cache(void)
{
    const uint8_t *planes[4];
    uint16_t offset = SPRITE_CACHE_BASE;
    
    /* Color 0: Magenta (planes 0+2) */
    planes[0] = g_shape;
    planes[1] = g_empty;
    planes[2] = g_shape;
    planes[3] = g_empty;
    interleave_sprite(g_mask, planes, g_sprite_upload_buf);
    upload_sprite_to_vram(offset, g_sprite_upload_buf);
    g_sprite_cache_offsets[0] = offset;
    offset += 64;  /* Only 64 bytes of offset space used per sprite! */
    
    /* Color 1: Cyan (planes 1+2) */
    planes[0] = g_empty;
    planes[1] = g_shape;
    planes[2] = g_shape;
    planes[3] = g_empty;
    interleave_sprite(g_mask, planes, g_sprite_upload_buf);
    upload_sprite_to_vram(offset, g_sprite_upload_buf);
    g_sprite_cache_offsets[1] = offset;
    offset += 64;
    
    /* Color 2: Green (planes 0+1) */
    planes[0] = g_shape;
    planes[1] = g_shape;
    planes[2] = g_empty;
    planes[3] = g_empty;
    interleave_sprite(g_mask, planes, g_sprite_upload_buf);
    upload_sprite_to_vram(offset, g_sprite_upload_buf);
    g_sprite_cache_offsets[2] = offset;
    offset += 64;
    
    /* Color 3: White (planes 0+1+2) */
    planes[0] = g_shape;
    planes[1] = g_shape;
    planes[2] = g_shape;
    planes[3] = g_empty;
    interleave_sprite(g_mask, planes, g_sprite_upload_buf);
    upload_sprite_to_vram(offset, g_sprite_upload_buf);
    g_sprite_cache_offsets[3] = offset;
}

/*
 * Set up CRTC for virtual screen stride (42 bytes instead of 40).
 */
static void setup_virtual_screen(void)
{
    /* CRTC Offset Register (index 0x13) = logical line width / 2 */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, VIRTUAL_STRIDE / 2);  /* 21 for 42-byte stride */
}

/*
 * Draw a tile-based checkerboard pattern to the virtual screen.
 * Uses alternating colors based on tile position.
 */
static void draw_background(void)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row, col;
    uint8_t tile_y, tile_x;
    uint8_t color;
    
    /* Use Set/Reset for fast color fills */
    outp(0x3CE, 0x01);  /* Enable Set/Reset */
    outp(0x3CF, 0x0F);  /* All planes */
    outp(0x3CE, 0x08);  /* Bit Mask */
    outp(0x3CF, 0xFF);  /* All bits */
    
    /* Draw checkerboard with 16x16 tiles */
    for (row = 0; row < VIRTUAL_HEIGHT; row++) {
        tile_y = row / 16;
        for (col = 0; col < VIRTUAL_STRIDE; col++) {
            tile_x = col / 2;  /* 2 bytes = 16 pixels = 1 tile */
            
            /* Checkerboard: alternate colors based on tile position */
            color = ((tile_x + tile_y) & 1) ? 0x01 : 0x09;  /* Blue or Light blue */
            
            outp(0x3CE, 0x00);  /* Set/Reset Value */
            outp(0x3CF, color);
            
            vram[row * VIRTUAL_STRIDE + col] = 0xFF;
        }
    }
    
    /* Disable Set/Reset */
    outp(0x3CE, 0x01);
    outp(0x3CF, 0x00);
}

/*
 * Apply hardware scroll based on world position.
 * World position wraps within the virtual buffer.
 */
static void apply_scroll(void)
{
    /* Wrap world position to virtual screen bounds */
    int16_t virt_x = (int16_t)(g_world_x % MAX_SCROLL_X);
    int16_t virt_y = (int16_t)(g_world_y % MAX_SCROLL_Y);
    
    if (virt_x < 0) virt_x += MAX_SCROLL_X;
    if (virt_y < 0) virt_y += MAX_SCROLL_Y;
    
    /* Convert to VRAM offset */
    uint16_t byte_x = (uint16_t)(virt_x >> 3);
    uint8_t pixel_pan = (uint8_t)(virt_x & 7);
    uint16_t start_offset = (uint16_t)(virt_y * VIRTUAL_STRIDE + byte_x);
    
    retro_vga_set_display_start(start_offset);
    retro_vga_set_pixel_pan(pixel_pan);
}

/*
 * Update world scroll position - bounces within a bounded area for demo.
 */
static void update_scroll(void)
{
    g_world_x += g_scroll_dx;
    g_world_y += g_scroll_dy;
    
    /* Bounce at demo bounds (not truly infinite, but demonstrates the concept) */
    if (g_world_x <= 0 || g_world_x >= MAX_SCROLL_X) {
        g_scroll_dx = -g_scroll_dx;
        g_world_x += g_scroll_dx;
    }
    if (g_world_y <= 0 || g_world_y >= MAX_SCROLL_Y) {
        g_scroll_dy = -g_scroll_dy;
        g_world_y += g_scroll_dy;
    }
}

static void init_ball(uint8_t idx)
{
    Ball *b = &g_balls[idx];
    /* Position in screen coordinates (relative to current scroll) */
    b->x = (int16_t)((rand() % (VISIBLE_WIDTH - 16)) & ~7);
    b->y = (int16_t)(rand() % (VISIBLE_HEIGHT - 16));
    b->dx = ((rand() % 2) == 0) ? 8 : -8;
    b->dy = (int16_t)((rand() % 5) - 2);
    if (b->dy == 0) b->dy = 1;
    b->bg_scratch_offset = BG_SCRATCH_BASE + idx * BG_SLOT_SIZE;
    b->bg_valid = false;
    b->color = idx % NUM_COLORS;
}

static void init_balls(void)
{
    uint8_t i;
    
    g_balls[0].x = 32;  g_balls[0].y = 20;
    g_balls[0].dx = 8;  g_balls[0].dy = 2;
    
    g_balls[1].x = 200; g_balls[1].y = 100;
    g_balls[1].dx = -8; g_balls[1].dy = 3;
    
    g_balls[2].x = 120; g_balls[2].y = 50;
    g_balls[2].dx = 8;  g_balls[2].dy = -1;
    
    g_balls[3].x = 80;  g_balls[3].y = 150;
    g_balls[3].dx = -8; g_balls[3].dy = -2;
    
    for (i = 0; i < INITIAL_BALLS; i++) {
        g_balls[i].x = g_balls[i].x & ~7;
        g_balls[i].bg_scratch_offset = BG_SCRATCH_BASE + i * BG_SLOT_SIZE;
        g_balls[i].bg_valid = false;
        g_balls[i].color = i % NUM_COLORS;
    }
    
    g_ball_count = INITIAL_BALLS;
}

static void update_ball(Ball *b)
{
    b->x += b->dx;
    b->y += b->dy;
    
    if (b->x < 0) {
        b->x = 0;
        b->dx = -b->dx;
    } else if (b->x > VISIBLE_WIDTH - 16) {
        b->x = (VISIBLE_WIDTH - 16) & ~7;
        b->dx = -b->dx;
    }
    b->x = b->x & ~7;
    
    if (b->y < 0) {
        b->y = 0;
        b->dy = -b->dy;
    } else if (b->y > VISIBLE_HEIGHT - 16) {
        b->y = VISIBLE_HEIGHT - 16;
        b->dy = -b->dy;
    }
}

/* Sort balls by Y for proper overlap */
static void sort_by_y(void)
{
    uint8_t i, j, key;
    int16_t key_y;
    
    for (i = 0; i < g_ball_count; i++) {
        g_render_order[i] = i;
    }
    for (i = 1; i < g_ball_count; i++) {
        key = g_render_order[i];
        key_y = g_balls[key].y;
        j = i;
        while (j > 0 && g_balls[g_render_order[j-1]].y > key_y) {
            g_render_order[j] = g_render_order[j-1];
            j--;
        }
        g_render_order[j] = key;
    }
}

/*
 * Convert screen position to VRAM offset accounting for virtual stride
 * and current scroll position.
 */
static uint16_t screen_to_vram_offset(int16_t screen_x, int16_t screen_y)
{
    /* Add scroll offset to get position in virtual buffer */
    int16_t virt_x = (int16_t)(g_world_x % MAX_SCROLL_X);
    int16_t virt_y = (int16_t)(g_world_y % MAX_SCROLL_Y);
    
    if (virt_x < 0) virt_x += MAX_SCROLL_X;
    if (virt_y < 0) virt_y += MAX_SCROLL_Y;
    
    int16_t abs_x = screen_x + virt_x;
    int16_t abs_y = screen_y + virt_y;
    
    /* Wrap within virtual buffer */
    if (abs_x >= VIRTUAL_WIDTH) abs_x -= VIRTUAL_WIDTH;
    if (abs_y >= VIRTUAL_HEIGHT) abs_y -= VIRTUAL_HEIGHT;
    
    return (uint16_t)(abs_y * VIRTUAL_STRIDE + (abs_x / 8));
}

/*
 * Restore background for a sprite.
 */
static void restore_background(Ball *b)
{
    if (!b->bg_valid) return;
    
    /* For now, redraw the checkerboard tile at this position */
    /* TODO: Use Write Mode 1 restore from saved background */
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t offset = b->last_screen_offset;
    uint16_t row;
    uint8_t tile_y, tile_x;
    uint8_t color;
    
    outp(0x3CE, 0x01);  /* Enable Set/Reset */
    outp(0x3CF, 0x0F);
    outp(0x3CE, 0x08);
    outp(0x3CF, 0xFF);
    
    for (row = 0; row < 16; row++) {
        /* Determine which tile we're in */
        uint16_t y_pos = (offset + row * VIRTUAL_STRIDE) / VIRTUAL_STRIDE;
        uint16_t x_pos = offset % VIRTUAL_STRIDE;
        
        tile_y = y_pos / 16;
        tile_x = x_pos / 2;
        color = ((tile_x + tile_y) & 1) ? 0x01 : 0x09;
        
        outp(0x3CE, 0x00);
        outp(0x3CF, color);
        
        vram[offset + row * VIRTUAL_STRIDE] = 0xFF;
        vram[offset + row * VIRTUAL_STRIDE + 1] = 0xFF;
    }
    
    outp(0x3CE, 0x01);
    outp(0x3CF, 0x00);
}

/*
 * Draw a sprite using the VRAM-cached blitter.
 */
static void draw_ball(Ball *b, uint16_t screen_offset)
{
    uint16_t cache_offset = g_sprite_cache_offsets[b->color];
    retro_vram_masked_blit_16x16(screen_offset, cache_offset);
    b->last_screen_offset = screen_offset;
    b->bg_valid = true;
}

static void add_ball(void)
{
    if (g_ball_count >= MAX_BALLS) return;
    init_ball(g_ball_count);
    g_ball_count++;
}

int main(void)
{
    uint8_t i;
    uint16_t offset;
    
    init_balls();
    
    retro_vga_set_mode(VGA_MODE_0DH);
    setup_virtual_screen();  /* Set 42-byte stride */
    
    draw_background();       /* Draw checkerboard */
    init_sprite_cache();     /* Upload sprites to VRAM */
    
    while (1) {
        if (kbhit()) {
            int key = getch();
            if (key == 27) break;
            if (key == '+' || key == '=') add_ball();
            /* Manual scroll control */
            if (key == 'w' || key == 'W') g_scroll_dy = -abs(g_scroll_dy);
            if (key == 's' || key == 'S') g_scroll_dy = abs(g_scroll_dy);
            if (key == 'a' || key == 'A') g_scroll_dx = -abs(g_scroll_dx);
            if (key == 'd' || key == 'D') g_scroll_dx = abs(g_scroll_dx);
            if (key == ' ') { g_scroll_dx = 0; g_scroll_dy = 0; }  /* Stop */
        }
        
        retro_vga_wait_vsync();
        
        /* Update scroll position */
        update_scroll();
        apply_scroll();
        
        /* Update ball positions */
        for (i = 0; i < g_ball_count; i++) {
            update_ball(&g_balls[i]);
        }
        
        sort_by_y();
        
        /* Restore all backgrounds (reverse order) */
        for (i = g_ball_count; i > 0; i--) {
            restore_background(&g_balls[g_render_order[i-1]]);
        }
        
        /* Draw all sprites */
        for (i = 0; i < g_ball_count; i++) {
            Ball *b = &g_balls[g_render_order[i]];
            offset = screen_to_vram_offset(b->x, b->y);
            draw_ball(b, offset);
        }
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}
