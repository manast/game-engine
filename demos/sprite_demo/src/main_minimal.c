/*
 * Minimal sprite demo - racing the beam with background save/restore
 * Uses VGA Write Mode 1 for fast VRAM-to-VRAM copies.
 * Multiple bouncing balls with FAST interleaved blitter.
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

#define MAX_BALLS       16
#define INITIAL_BALLS   4
#define NUM_COLORS      4   /* magenta, cyan, green, white */

/*
 * VRAM Layout:
 * 0x0000 - 0x1F3F: Visible screen (320x200 = 8000 bytes per plane)
 * 0x2000 - 0x3F3F: Clean background copy (for restore source)
 * 0x4000+        : Per-sprite background save slots
 */
#define CLEAN_BG_BASE   0x2000  /* Clean background copy */
#define BG_SCRATCH_BASE 0x4000  /* Per-sprite saved backgrounds */
#define BG_SLOT_SIZE    32      /* 2 bytes * 16 rows per sprite */

/*
 * Interleaved sprite data storage.
 * Each color variant is 256 bytes: 4 planes x 64 bytes each.
 * Format per plane: [mask0, pix0, mask1, pix1] x 16 rows
 */
#define SPRITE_DATA_SIZE 256
static uint8_t g_sprite_data[NUM_COLORS][SPRITE_DATA_SIZE];

/* 16x16 ball mask */
static const uint8_t __far g_mask[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

/* Ball shape data (same as mask for solid ball) */
static const uint8_t __far g_shape[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

/* Empty plane data */
static const uint8_t __far g_empty[32] = {0};

typedef struct {
    int16_t x, y;
    int16_t dx, dy;
    uint16_t last_screen_offset;
    uint16_t bg_scratch_offset;  /* Where this sprite's background is saved */
    bool bg_valid;
    uint8_t color;  /* 0=magenta, 1=cyan, 2=green, 3=white */
} Ball;

static Ball g_balls[MAX_BALLS];
static uint8_t g_render_order[MAX_BALLS];
static uint8_t g_ball_count = INITIAL_BALLS;

#define SPRITE_HEIGHT 16

/*
 * Check if two sprites overlap vertically (their Y ranges intersect).
 * Sprite bounding box: [y, y + SPRITE_HEIGHT)
 */
static bool sprites_overlap_y(const Ball *a, const Ball *b)
{
    /* a overlaps b if: a.y < b.y + height AND b.y < a.y + height */
    return (a->y < b->y + SPRITE_HEIGHT) && (b->y < a->y + SPRITE_HEIGHT);
}

/*
 * Sort balls for rendering. Primary sort by Y (top-to-bottom for beam racing).
 * When sprites overlap, use ball index as priority tiebreaker:
 *   - Lower index = lower priority = drawn first = appears behind
 *   - Higher index = higher priority = drawn last = appears on top
 */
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
        while (j > 0) {
            uint8_t prev = g_render_order[j-1];
            int16_t prev_y = g_balls[prev].y;
            bool should_swap = false;
            
            if (sprites_overlap_y(&g_balls[prev], &g_balls[key])) {
                /* Sprites overlap: use priority (index) - lower index drawn first */
                should_swap = (prev > key);
            } else {
                /* No overlap: strict Y order for beam racing */
                should_swap = (prev_y > key_y);
            }
            
            if (should_swap) {
                g_render_order[j] = prev;
                j--;
            } else {
                break;
            }
        }
        g_render_order[j] = key;
    }
}

/* Initialize a single ball with random position/velocity */
static void init_ball(uint8_t idx)
{
    Ball *b = &g_balls[idx];
    b->x = (int16_t)((rand() % (SCREEN_WIDTH - 16)) & ~7);
    b->y = (int16_t)(rand() % (SCREEN_HEIGHT - 16));
    b->dx = ((rand() % 2) == 0) ? 8 : -8;
    b->dy = (int16_t)((rand() % 5) - 2);  /* -2 to +2 */
    if (b->dy == 0) b->dy = 1;
    b->bg_scratch_offset = BG_SCRATCH_BASE + idx * BG_SLOT_SIZE;
    b->bg_valid = false;
    b->color = idx % NUM_COLORS;
}

static void init_balls(void)
{
    uint8_t i;
    
    /* Initialize the first 4 balls with specific positions */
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

/* Add a new ball if we haven't reached max */
static void add_ball(void)
{
    if (g_ball_count >= MAX_BALLS) return;
    init_ball(g_ball_count);
    g_ball_count++;
}

/*
 * Restore background using ASM Write Mode 1 routine.
 */
static void restore_background(Ball *b)
{
    if (!b->bg_valid) return;
    retro_vram_restore_16x16(b->bg_scratch_offset, b->last_screen_offset);
}

/*
 * Save background using ASM Write Mode 1 routine.
 * Saves from CLEAN_BG_BASE to avoid capturing other sprites.
 */
static void save_background(Ball *b, uint16_t screen_offset)
{
    uint16_t clean_src = CLEAN_BG_BASE + screen_offset;
    retro_vram_save_16x16(clean_src, b->bg_scratch_offset);
    b->last_screen_offset = screen_offset;
    b->bg_valid = true;
}

/*
 * Draw ball using fast interleaved blitter.
 */
static void draw_ball(Ball *b, uint16_t screen_offset)
{
    retro_fast_masked_blit(screen_offset, g_sprite_data[b->color]);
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

/*
 * Copy visible screen to clean background buffer using Write Mode 1.
 * Call this once after drawing the static background.
 */
static void init_clean_background(void)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t i;
    volatile uint8_t dummy;
    
    /* Enable all planes */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
    
    /* Set Write Mode 1 */
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x01);
    
    /* Copy entire visible screen to clean background area */
    for (i = 0; i < SCREEN_HEIGHT * SCREEN_STRIDE; i++) {
        dummy = vram[i];
        vram[CLEAN_BG_BASE + i] = dummy;
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x00);
}

/*
 * Initialize interleaved sprite data for all color variants.
 * This preprocesses the sprites into the fast format.
 */
static void init_sprites(void)
{
    const uint8_t RETRO_FAR *planes[4];
    
    /* Color 0: Magenta (planes 0+2) */
    planes[0] = g_shape;
    planes[1] = g_empty;
    planes[2] = g_shape;
    planes[3] = g_empty;
    retro_sprite_interleave(g_mask, planes, g_sprite_data[0]);
    
    /* Color 1: Cyan (planes 1+2) */
    planes[0] = g_empty;
    planes[1] = g_shape;
    planes[2] = g_shape;
    planes[3] = g_empty;
    retro_sprite_interleave(g_mask, planes, g_sprite_data[1]);
    
    /* Color 2: Green (planes 0+1) */
    planes[0] = g_shape;
    planes[1] = g_shape;
    planes[2] = g_empty;
    planes[3] = g_empty;
    retro_sprite_interleave(g_mask, planes, g_sprite_data[2]);
    
    /* Color 3: White (planes 0+1+2) */
    planes[0] = g_shape;
    planes[1] = g_shape;
    planes[2] = g_shape;
    planes[3] = g_empty;
    retro_sprite_interleave(g_mask, planes, g_sprite_data[3]);
}

int main(void)
{
    uint8_t i;
    uint16_t offset;
    
    init_balls();
    init_sprites();  /* Preprocess sprite data into interleaved format */
    
    retro_vga_set_mode(VGA_MODE_0DH);
    retro_vga_clear_screen(0x01);  /* blue background */
    
    /* TODO: Draw your complex background here (tiles, etc.) */
    
    /* Save a clean copy of the background for sprite restore */
    init_clean_background();
    
    while (1) {
        /* Check for keyboard input */
        if (kbhit()) {
            int key = getch();
            if (key == 27) break;  /* ESC to quit */
            if (key == '+' || key == '=') add_ball();
        }
        
        retro_vga_wait_vsync();
        
        /* DEBUG: Set overscan/border to red while we work */
        outp(0x3C0, 0x11 | 0x20);  /* Overscan color index */
        outp(0x3C0, 0x04);         /* Red */
        
        /* UPDATE phase: Move all balls first */
        for (i = 0; i < g_ball_count; i++) {
            update_ball(&g_balls[i]);
        }
        
        /* SORT phase: Determine draw order (top-to-bottom by Y, priority tiebreaker) */
        sort_by_y();
        
        /*
         * TWO-PHASE APPROACH:
         * Phase 1: Restore ALL backgrounds (reverse order to peel layers)
         * Phase 2: Save ALL new backgrounds (screen is now clean)
         * Phase 3: Draw ALL sprites (in Y order for correct overlap)
         *
         * This ensures saves capture clean background, not other sprites.
         * We must complete restores before beam reaches topmost sprite.
         */
        
        /* Phase 1: Restore all backgrounds in reverse draw order */
        for (i = g_ball_count; i > 0; i--) {
            restore_background(&g_balls[g_render_order[i-1]]);
        }
        
        /* Phase 2: Save all new backgrounds (screen is clean now) */
        for (i = 0; i < g_ball_count; i++) {
            Ball *b = &g_balls[g_render_order[i]];
            offset = (uint16_t)(b->y * SCREEN_STRIDE + (b->x / 8));
            save_background(b, offset);
        }
        
        /* Phase 3: Draw all sprites (in Y order for correct overlap) */
        for (i = 0; i < g_ball_count; i++) {
            Ball *b = &g_balls[g_render_order[i]];
            offset = (uint16_t)(b->y * SCREEN_STRIDE + (b->x / 8));
            draw_ball(b, offset);
        }
        
        /* DEBUG: Set overscan back to black - work complete */
        outp(0x3C0, 0x11 | 0x20);
        outp(0x3C0, 0x00);  /* Black */
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}
