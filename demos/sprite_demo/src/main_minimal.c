/*
 * Minimal sprite demo - racing the beam with background save/restore
 * Uses VGA Write Mode 1 for fast VRAM-to-VRAM copies.
 * Multiple bouncing balls.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

#define SCREEN_WIDTH    320
#define SCREEN_HEIGHT   200
#define SCREEN_STRIDE   40  /* 320/8 */

#define MAX_BALLS       4
#define BG_SCRATCH_BASE 0x2000  /* 8KB into VRAM, past visible area */
#define BG_SLOT_SIZE    32      /* 2 bytes * 16 rows per ball */

/* 16x16 ball mask */
static const uint8_t __far g_mask[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

/* Ball shape data */
static const uint8_t __far g_shape[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

static const uint8_t __far g_empty[32] = {0};

typedef struct {
    int16_t x, y;
    int16_t dx, dy;
    uint16_t last_screen_offset;
    uint16_t bg_scratch_offset;
    bool bg_valid;
    uint8_t color;  /* 0=magenta, 1=cyan, 2=green, 3=white */
} Ball;

static Ball g_balls[MAX_BALLS];
static uint8_t g_render_order[MAX_BALLS];

/* Sort balls by Y coordinate (simple insertion sort) */
static void sort_by_y(void)
{
    uint8_t i, j, key;
    int16_t key_y;
    
    for (i = 0; i < MAX_BALLS; i++) {
        g_render_order[i] = i;
    }
    for (i = 1; i < MAX_BALLS; i++) {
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

/* VGA Write Mode helpers */
static void vga_set_write_mode_1(void)
{
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x01);
}

static void vga_set_write_mode_0(void)
{
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x00);
}

static void init_balls(void)
{
    /* Ball 0: magenta - diagonal */
    g_balls[0].x = 32;
    g_balls[0].y = 20;
    g_balls[0].dx = 8;
    g_balls[0].dy = 2;
    
    /* Ball 1: cyan - diagonal opposite */
    g_balls[1].x = 200;
    g_balls[1].y = 100;
    g_balls[1].dx = -8;
    g_balls[1].dy = 3;
    
    /* Ball 2: green - steeper diagonal */
    g_balls[2].x = 120;
    g_balls[2].y = 50;
    g_balls[2].dx = 8;
    g_balls[2].dy = -1;
    
    /* Ball 3: white - another pattern */
    g_balls[3].x = 80;
    g_balls[3].y = 150;
    g_balls[3].dx = -8;
    g_balls[3].dy = -2;
    
    {
        uint8_t i;
        for (i = 0; i < MAX_BALLS; i++) {
            g_balls[i].x = g_balls[i].x & ~7;
            g_balls[i].bg_scratch_offset = BG_SCRATCH_BASE + i * BG_SLOT_SIZE;
            g_balls[i].bg_valid = false;
            g_balls[i].color = i;
        }
    }
}

static void restore_background(Ball *b)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row;
    uint16_t src, dst;
    volatile uint8_t dummy;
    
    if (!b->bg_valid) return;
    
    src = b->bg_scratch_offset;
    dst = b->last_screen_offset;
    
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
    
    vga_set_write_mode_1();
    
    for (row = 0; row < 16; row++) {
        dummy = vram[src];
        vram[dst] = dummy;
        dummy = vram[src + 1];
        vram[dst + 1] = dummy;
        src += 2;
        dst += SCREEN_STRIDE;
    }
    
    vga_set_write_mode_0();
}

static void save_background(Ball *b, uint16_t screen_offset)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row;
    uint16_t src, dst;
    volatile uint8_t dummy;
    
    src = screen_offset;
    dst = b->bg_scratch_offset;
    
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
    
    vga_set_write_mode_1();
    
    for (row = 0; row < 16; row++) {
        dummy = vram[src];
        vram[dst] = dummy;
        dummy = vram[src + 1];
        vram[dst + 1] = dummy;
        src += SCREEN_STRIDE;
        dst += 2;
    }
    
    vga_set_write_mode_0();
    
    b->last_screen_offset = screen_offset;
    b->bg_valid = true;
}

static void draw_ball(Ball *b, uint16_t screen_offset)
{
    RetroSpriteBlitCommand cmd;
    
    memset(&cmd, 0, sizeof(cmd));
    cmd.width_bytes = 2;
    cmd.height_lines = 16;
    cmd.dest_stride_bytes = SCREEN_STRIDE;
    cmd.dest_segment = 0xA000;
    cmd.dest_offset = screen_offset;
    cmd.mask = g_mask;
    
    /* Color 0=magenta(5), 1=cyan(6), 2=green(3), 3=white(7) */
    switch (b->color) {
        case 0:  /* magenta: planes 0+2 */
            cmd.planes[0] = g_shape;
            cmd.planes[1] = g_empty;
            cmd.planes[2] = g_shape;
            cmd.planes[3] = g_empty;
            break;
        case 1:  /* cyan: planes 1+2 */
            cmd.planes[0] = g_empty;
            cmd.planes[1] = g_shape;
            cmd.planes[2] = g_shape;
            cmd.planes[3] = g_empty;
            break;
        case 2:  /* green: planes 0+1 */
            cmd.planes[0] = g_shape;
            cmd.planes[1] = g_shape;
            cmd.planes[2] = g_empty;
            cmd.planes[3] = g_empty;
            break;
        default: /* white: planes 0+1+2 */
            cmd.planes[0] = g_shape;
            cmd.planes[1] = g_shape;
            cmd.planes[2] = g_shape;
            cmd.planes[3] = g_empty;
            break;
    }
    
    retro_sprite_masked_blit_planar(&cmd);
}

static void update_ball(Ball *b)
{
    b->x += b->dx;
    b->y += b->dy;
    
    if (b->x < 0) {
        b->x = 0;
        b->dx = -b->dx;
    } else if (b->x > SCREEN_WIDTH - 16) {
        b->x = (SCREEN_WIDTH - 16) & ~7;
        b->dx = -b->dx;
    }
    b->x = b->x & ~7;
    
    if (b->y < 0) {
        b->y = 0;
        b->dy = -b->dy;
    } else if (b->y > SCREEN_HEIGHT - 16) {
        b->y = SCREEN_HEIGHT - 16;
        b->dy = -b->dy;
    }
}

int main(void)
{
    uint8_t i;
    uint16_t offset;
    
    init_balls();
    
    retro_vga_set_mode(VGA_MODE_0DH);
    retro_vga_clear_screen(0x01);  /* blue */
    
    while (!kbhit()) {
        retro_vga_wait_vsync();
        
        /* Sort by Y to race the beam (top-to-bottom) */
        sort_by_y();
        
        /* Restore all backgrounds (top to bottom) */
        for (i = 0; i < MAX_BALLS; i++) {
            restore_background(&g_balls[g_render_order[i]]);
        }
        
        /* Update all positions */
        for (i = 0; i < MAX_BALLS; i++) {
            update_ball(&g_balls[i]);
        }
        
        /* Save backgrounds and draw (top to bottom) */
        for (i = 0; i < MAX_BALLS; i++) {
            offset = (uint16_t)(g_balls[g_render_order[i]].y * SCREEN_STRIDE + (g_balls[g_render_order[i]].x / 8));
            save_background(&g_balls[g_render_order[i]], offset);
            draw_ball(&g_balls[g_render_order[i]], offset);
        }
    }
    getch();
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}

