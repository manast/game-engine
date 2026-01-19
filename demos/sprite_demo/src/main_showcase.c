/*
 * Sprite Showcase Demo
 * 
 * Demonstrates:
 * - Fast tile rendering with Write Mode 1
 * - Masked sprite blitting with transparency
 * - Background save/restore (race the beam)
 * - Batch sprite update for maximum performance
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

#define SCREEN_WIDTH    320
#define SCREEN_HEIGHT   200
#define SCREEN_STRIDE   40  /* 320/8 */

#define TILE_SIZE       16
#define TILES_X         (SCREEN_WIDTH / TILE_SIZE)   /* 20 */
#define TILES_Y         (SCREEN_HEIGHT / TILE_SIZE)  /* 12 + partial */

#define MAX_BALLS       32
#define INITIAL_BALLS   6
#define NUM_COLORS      4

/*
 * VRAM Layout:
 * 0x0000 - 0x1F3F: Visible screen (320x200 = 8000 bytes per plane)
 * 0x2000 - 0x27FF: Tile cache (32 tiles × 32 bytes = 1KB)
 * 0x2800 - 0x37FF: Per-sprite background save slots
 * 0x3800 - 0x47FF: Sprite cache (4 colors × 256 bytes = 1KB)
 */
#define TILE_CACHE_BASE   0x2000
#define BG_SCRATCH_BASE   0x2800
#define BG_SLOT_SIZE      48      /* 3 bytes × 16 rows for shifted sprites */
#define SPRITE_CACHE_BASE 0x3800
#define SPRITE_DATA_SIZE  256

/* Tile indices */
#define TILE_DARK_BLUE    0
#define TILE_LIGHT_BLUE   1
#define TILE_CHECKER_A    2
#define TILE_CHECKER_B    3
#define TILE_BRICK        4
#define TILE_GRASS        5
#define NUM_TILES         6

/* Packed tile data (32 bytes each - 2 bytes × 16 rows, for Write Mode 1) */
static uint8_t g_tile_cache[NUM_TILES][32];

/* Sprite interleaved data */
static uint8_t g_sprite_data[NUM_COLORS][SPRITE_DATA_SIZE];
static uint16_t g_sprite_cache_offsets[NUM_COLORS];

/*
 * 16x16 ball mask - circle shape with transparency around edges
 * 1 = opaque (draw sprite pixel), 0 = transparent (show background)
 */
static const uint8_t __far g_ball_mask[32] = {
    0x03, 0xC0,  /* Row 0:  ......####...... */
    0x0F, 0xF0,  /* Row 1:  ....########.... */
    0x1F, 0xF8,  /* Row 2:  ...##########... */
    0x3F, 0xFC,  /* Row 3:  ..############.. */
    0x7F, 0xFE,  /* Row 4:  .##############. */
    0x7F, 0xFE,  /* Row 5:  .##############. */
    0xFF, 0xFF,  /* Row 6:  ################ */
    0xFF, 0xFF,  /* Row 7:  ################ */
    0xFF, 0xFF,  /* Row 8:  ################ */
    0xFF, 0xFF,  /* Row 9:  ################ */
    0x7F, 0xFE,  /* Row 10: .##############. */
    0x7F, 0xFE,  /* Row 11: .##############. */
    0x3F, 0xFC,  /* Row 12: ..############.. */
    0x1F, 0xF8,  /* Row 13: ...##########... */
    0x0F, 0xF0,  /* Row 14: ....########.... */
    0x03, 0xC0   /* Row 15: ......####...... */
};

/*
 * Ball shape with highlight - gives 3D appearance
 * Bit = 1 where color should be drawn
 */
static const uint8_t __far g_ball_shape[32] = {
    0x03, 0xC0,  /* Row 0 */
    0x0F, 0xF0,  /* Row 1 */
    0x1F, 0xF8,  /* Row 2 */
    0x3F, 0xFC,  /* Row 3 */
    0x7F, 0xFE,  /* Row 4 */
    0x7F, 0xFE,  /* Row 5 */
    0xFF, 0xFF,  /* Row 6 */
    0xFF, 0xFF,  /* Row 7 */
    0xFF, 0xFF,  /* Row 8 */
    0xFF, 0xFF,  /* Row 9 */
    0x7F, 0xFE,  /* Row 10 */
    0x7F, 0xFE,  /* Row 11 */
    0x3F, 0xFC,  /* Row 12 */
    0x1F, 0xF8,  /* Row 13 */
    0x0F, 0xF0,  /* Row 14 */
    0x03, 0xC0   /* Row 15 */
};

/* Highlight overlay - top-left bright spot */
static const uint8_t __far g_highlight[32] = {
    0x01, 0x00,  /* Row 0:  .......#........ */
    0x07, 0x80,  /* Row 1:  .....####....... */
    0x0F, 0x80,  /* Row 2:  ....#####....... */
    0x0F, 0x00,  /* Row 3:  ....####........ */
    0x1E, 0x00,  /* Row 4:  ...####......... */
    0x0C, 0x00,  /* Row 5:  ....##.......... */
    0x00, 0x00,  /* Row 6 */
    0x00, 0x00,  /* Row 7 */
    0x00, 0x00,  /* Row 8 */
    0x00, 0x00,  /* Row 9 */
    0x00, 0x00,  /* Row 10 */
    0x00, 0x00,  /* Row 11 */
    0x00, 0x00,  /* Row 12 */
    0x00, 0x00,  /* Row 13 */
    0x00, 0x00,  /* Row 14 */
    0x00, 0x00   /* Row 15 */
};

static const uint8_t __far g_empty[32] = {0};

typedef struct {
    int16_t x, y;
    int16_t dx, dy;
    uint16_t last_screen_offset;
    uint16_t bg_scratch_offset;
    bool bg_valid;
    uint8_t color;
} Ball;

static Ball g_balls[MAX_BALLS];
static uint8_t g_render_order[MAX_BALLS];
static uint8_t g_ball_count = INITIAL_BALLS;
static retro_sprite_batch_entry_t g_batch_entries[MAX_BALLS];

/* ============================================================================
 * TILE GENERATION
 * ============================================================================ */

/*
 * Generate a solid color tile (packed format for Write Mode 1)
 */
static void gen_solid_tile(uint8_t *dest, uint8_t color)
{
    uint8_t row;
    uint8_t p0 = (color & 1) ? 0xFF : 0x00;
    uint8_t p1 = (color & 2) ? 0xFF : 0x00;
    uint8_t p2 = (color & 4) ? 0xFF : 0x00;
    uint8_t p3 = (color & 8) ? 0xFF : 0x00;
    
    /* For packed tile format, we need to store bytes that will be
     * copied with Write Mode 1. Each byte goes to all 4 planes.
     * For solid color, just fill with the color pattern. */
    for (row = 0; row < 16; row++) {
        /* Store 2 bytes per row */
        dest[row * 2 + 0] = 0xFF;  /* Will be overwritten by color fill */
        dest[row * 2 + 1] = 0xFF;
    }
    (void)p0; (void)p1; (void)p2; (void)p3;
}

/*
 * Generate a checkerboard tile
 */
static void gen_checker_tile(uint8_t *dest, uint8_t color1, uint8_t color2, bool offset)
{
    uint8_t row;
    for (row = 0; row < 16; row++) {
        bool even_row = ((row / 4) % 2) == 0;
        if (offset) even_row = !even_row;
        
        if (even_row) {
            dest[row * 2 + 0] = 0xF0;  /* Left half */
            dest[row * 2 + 1] = 0x0F;  /* Right half */
        } else {
            dest[row * 2 + 0] = 0x0F;
            dest[row * 2 + 1] = 0xF0;
        }
    }
    (void)color1; (void)color2;
}

/*
 * Generate a brick pattern tile
 */
static void gen_brick_tile(uint8_t *dest)
{
    uint8_t row;
    for (row = 0; row < 16; row++) {
        if (row == 0 || row == 8) {
            /* Mortar line */
            dest[row * 2 + 0] = 0x00;
            dest[row * 2 + 1] = 0x00;
        } else if (row < 8) {
            /* Top brick row - vertical mortar at byte boundary */
            dest[row * 2 + 0] = 0xFE;
            dest[row * 2 + 1] = 0xFF;
        } else {
            /* Bottom brick row - offset mortar */
            dest[row * 2 + 0] = 0xFF;
            dest[row * 2 + 1] = 0x7F;
        }
    }
}

/*
 * Generate a grass-like pattern
 */
static void gen_grass_tile(uint8_t *dest)
{
    uint8_t row;
    /* Simple vertical stripe pattern */
    for (row = 0; row < 16; row++) {
        dest[row * 2 + 0] = 0xAA;  /* Alternating pixels */
        dest[row * 2 + 1] = 0x55;
    }
}

/*
 * Upload tile to VRAM cache using proper planar writes
 */
static void upload_tile_to_vram(uint8_t tile_idx, uint8_t color)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t offset = TILE_CACHE_BASE + tile_idx * 32;
    uint8_t *src = g_tile_cache[tile_idx];
    uint8_t row;
    uint8_t p0 = (color & 1) ? 0xFF : 0x00;
    uint8_t p1 = (color & 2) ? 0xFF : 0x00;
    uint8_t p2 = (color & 4) ? 0xFF : 0x00;
    uint8_t p3 = (color & 8) ? 0xFF : 0x00;
    
    outp(0x3C4, 0x02);  /* Map Mask */
    
    /* Write pattern to each plane with color */
    for (row = 0; row < 16; row++) {
        uint8_t b0 = src[row * 2 + 0];
        uint8_t b1 = src[row * 2 + 1];
        
        outp(0x3C5, 0x01);  /* Plane 0 */
        vram[offset + row * 2 + 0] = b0 & p0;
        vram[offset + row * 2 + 1] = b1 & p0;
        
        outp(0x3C5, 0x02);  /* Plane 1 */
        vram[offset + row * 2 + 0] = b0 & p1;
        vram[offset + row * 2 + 1] = b1 & p1;
        
        outp(0x3C5, 0x04);  /* Plane 2 */
        vram[offset + row * 2 + 0] = b0 & p2;
        vram[offset + row * 2 + 1] = b1 & p2;
        
        outp(0x3C5, 0x08);  /* Plane 3 */
        vram[offset + row * 2 + 0] = b0 & p3;
        vram[offset + row * 2 + 1] = b1 & p3;
    }
    
    outp(0x3C5, 0x0F);  /* All planes */
}

/*
 * Draw a tile to screen using fast Write Mode 1 copy
 */
static void draw_tile(uint8_t tx, uint8_t ty, uint8_t tile_idx)
{
    uint16_t dest = (uint16_t)(ty * TILE_SIZE * SCREEN_STRIDE + tx * 2);
    uint16_t src = TILE_CACHE_BASE + tile_idx * 32;
    
    retro_vram_tile_copy_packed(dest, src, SCREEN_STRIDE);
}

/*
 * Fill screen with a nice tiled pattern
 */
static void draw_background(void)
{
    uint8_t tx, ty;
    
    for (ty = 0; ty < 13; ty++) {  /* 13 rows to cover 200 pixels */
        for (tx = 0; tx < TILES_X; tx++) {
            uint8_t tile;
            
            if (ty < 2) {
                /* Sky - gradient blue */
                tile = (ty == 0) ? TILE_DARK_BLUE : TILE_LIGHT_BLUE;
            } else if (ty < 10) {
                /* Main area - checkerboard */
                tile = ((tx + ty) % 2) ? TILE_CHECKER_A : TILE_CHECKER_B;
            } else if (ty == 10) {
                /* Grass line */
                tile = TILE_GRASS;
            } else {
                /* Ground - bricks */
                tile = TILE_BRICK;
            }
            
            draw_tile(tx, ty, tile);
        }
    }
}

/* ============================================================================
 * SPRITE GENERATION
 * ============================================================================ */

/*
 * Interleave sprite data for fast blitting
 */
static void sprite_interleave(const uint8_t __far *mask,
                               const uint8_t __far *planes[4],
                               uint8_t *dest)
{
    uint8_t plane, row;
    uint8_t *p = dest;
    
    for (plane = 0; plane < 4; plane++) {
        for (row = 0; row < 16; row++) {
            *p++ = mask[row * 2 + 0];
            *p++ = planes[plane][row * 2 + 0];
            *p++ = mask[row * 2 + 1];
            *p++ = planes[plane][row * 2 + 1];
        }
    }
}

/*
 * Create sprite with base color and white highlight
 */
static void create_sprite_variant(uint8_t color_idx)
{
    const uint8_t __far *planes[4];
    
    /* Color mapping for different ball colors:
     * 0 = Red (planes 2)      = color 4
     * 1 = Cyan (planes 1+2)   = color 6  
     * 2 = Yellow (planes 0+2) = color 14 (with intensity)
     * 3 = Green (planes 1)    = color 2
     */
    switch (color_idx) {
        case 0:  /* Red ball with white highlight */
            planes[0] = g_highlight;  /* Add white to highlight area */
            planes[1] = g_highlight;
            planes[2] = g_ball_shape; /* Red base */
            planes[3] = g_highlight;  /* Intensity for highlight */
            break;
        case 1:  /* Cyan ball */
            planes[0] = g_highlight;
            planes[1] = g_ball_shape;
            planes[2] = g_ball_shape;
            planes[3] = g_highlight;
            break;
        case 2:  /* Yellow ball */
            planes[0] = g_ball_shape;
            planes[1] = g_ball_shape;
            planes[2] = g_ball_shape;
            planes[3] = g_empty;
            break;
        case 3:  /* Green ball */
            planes[0] = g_highlight;
            planes[1] = g_ball_shape;
            planes[2] = g_highlight;
            planes[3] = g_highlight;
            break;
        default:
            planes[0] = g_ball_shape;
            planes[1] = g_empty;
            planes[2] = g_ball_shape;
            planes[3] = g_empty;
            break;
    }
    
    sprite_interleave(g_ball_mask, planes, g_sprite_data[color_idx]);
}

/*
 * Upload sprite to VRAM cache (store in plane 0 for blitter to read)
 */
static void upload_sprite_to_vram(uint8_t color_idx)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t offset = SPRITE_CACHE_BASE + color_idx * SPRITE_DATA_SIZE;
    uint16_t i;
    
    g_sprite_cache_offsets[color_idx] = offset;
    
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x01);  /* Write to plane 0 only */
    
    for (i = 0; i < SPRITE_DATA_SIZE; i++) {
        vram[offset + i] = g_sprite_data[color_idx][i];
    }
    
    outp(0x3C5, 0x0F);
}

static void init_sprites(void)
{
    uint8_t i;
    
    for (i = 0; i < NUM_COLORS; i++) {
        create_sprite_variant(i);
        upload_sprite_to_vram(i);
    }
}

/* ============================================================================
 * BALL PHYSICS
 * ============================================================================ */

#define SPRITE_HEIGHT 16

static bool sprites_overlap_y(const Ball *a, const Ball *b)
{
    return (a->y < b->y + SPRITE_HEIGHT) && (b->y < a->y + SPRITE_HEIGHT);
}

static void sort_by_y(void)
{
    uint8_t i, j, key;
    int16_t key_y, prev_y;
    uint8_t prev;
    bool should_swap;
    
    for (i = 0; i < g_ball_count; i++) {
        g_render_order[i] = i;
    }
    
    for (i = 1; i < g_ball_count; i++) {
        key = g_render_order[i];
        key_y = g_balls[key].y;
        j = i;
        
        while (j > 0) {
            prev = g_render_order[j - 1];
            prev_y = g_balls[prev].y;
            
            if (sprites_overlap_y(&g_balls[prev], &g_balls[key])) {
                should_swap = (prev > key);
            } else {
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

/* Flag to skip restore on first frame (scratch buffer not yet valid) */
#define BATCH_FLAG_SKIP_RESTORE  0x0001

static void init_ball(uint8_t idx)
{
    Ball *b = &g_balls[idx];
    b->x = (int16_t)(rand() % (SCREEN_WIDTH - 16));
    b->y = (int16_t)(16 + rand() % (SCREEN_HEIGHT - 48));
    /* Smooth 1-2 pixel per frame movement */
    b->dx = (int16_t)((rand() % 3) - 1);  /* -1, 0, or 1 */
    b->dy = (int16_t)((rand() % 3) - 1);
    if (b->dx == 0 && b->dy == 0) b->dx = 1;
    b->bg_scratch_offset = BG_SCRATCH_BASE + idx * BG_SLOT_SIZE;
    b->bg_valid = false;
    b->color = idx % NUM_COLORS;
    b->last_screen_offset = 0;
}

static void init_balls(void)
{
    uint8_t i;
    
    /* Preset positions for initial balls - smooth 1 pixel/frame movement */
    g_balls[0].x = 32;  g_balls[0].y = 40;
    g_balls[0].dx = 1;  g_balls[0].dy = 1;
    
    g_balls[1].x = 200; g_balls[1].y = 80;
    g_balls[1].dx = -1; g_balls[1].dy = 1;
    
    g_balls[2].x = 120; g_balls[2].y = 60;
    g_balls[2].dx = 2;  g_balls[2].dy = -1;
    
    g_balls[3].x = 80;  g_balls[3].y = 100;
    g_balls[3].dx = -1; g_balls[3].dy = -1;
    
    g_balls[4].x = 160; g_balls[4].y = 120;
    g_balls[4].dx = 1;  g_balls[4].dy = 1;
    
    g_balls[5].x = 240; g_balls[5].y = 50;
    g_balls[5].dx = -2; g_balls[5].dy = 1;
    
    for (i = 0; i < INITIAL_BALLS; i++) {
        /* No byte alignment needed - supports pixel-perfect positioning */
        g_balls[i].bg_scratch_offset = BG_SCRATCH_BASE + i * BG_SLOT_SIZE;
        g_balls[i].bg_valid = false;
        g_balls[i].last_screen_offset = 0;
        g_balls[i].color = i % NUM_COLORS;
    }
    
    g_ball_count = INITIAL_BALLS;
}

static void add_ball(void)
{
    if (g_ball_count >= MAX_BALLS) return;
    init_ball(g_ball_count);
    g_ball_count++;
}

static void update_ball(Ball *b)
{
    b->x += b->dx;
    b->y += b->dy;
    
    /* Pixel-perfect horizontal movement - no byte alignment! */
    if (b->x < 0) {
        b->x = 0;
        b->dx = -b->dx;
    } else if (b->x > SCREEN_WIDTH - 16) {
        b->x = SCREEN_WIDTH - 16;
        b->dx = -b->dx;
    }
    
    /* Constrain to play area (below sky, above ground) */
    if (b->y < 16) {
        b->y = 16;
        b->dy = -b->dy;
    } else if (b->y > SCREEN_HEIGHT - 48) {
        b->y = SCREEN_HEIGHT - 48;
        b->dy = -b->dy;
    }
}

static void build_batch_entries(void)
{
    uint8_t i;
    
    for (i = 0; i < g_ball_count; i++) {
        Ball *b = &g_balls[g_render_order[i]];
        retro_sprite_batch_entry_t *e = &g_batch_entries[i];
        uint16_t new_offset = (uint16_t)(b->y * SCREEN_STRIDE + (b->x / 8));
        
        e->old_screen_offset = b->bg_valid ? b->last_screen_offset : new_offset;
        e->new_screen_offset = new_offset;
        e->sprite_offset = g_sprite_cache_offsets[b->color];
        e->scratch_offset = b->bg_scratch_offset;
        e->shift = (uint8_t)(b->x & 7);  /* Pixel offset within byte */
        /* Skip restore on first frame - scratch buffer has garbage */
        e->flags = b->bg_valid ? 0 : BATCH_FLAG_SKIP_RESTORE;
        
        b->last_screen_offset = new_offset;
        b->bg_valid = true;
    }
}

/* ============================================================================
 * MAIN
 * ============================================================================ */

int main(void)
{
    uint8_t i;
    
    init_balls();
    
    retro_vga_set_mode(VGA_MODE_0DH);
    
    /* Generate tile patterns */
    gen_solid_tile(g_tile_cache[TILE_DARK_BLUE], 0);
    gen_solid_tile(g_tile_cache[TILE_LIGHT_BLUE], 0);
    gen_checker_tile(g_tile_cache[TILE_CHECKER_A], 1, 9, false);
    gen_checker_tile(g_tile_cache[TILE_CHECKER_B], 1, 9, true);
    gen_brick_tile(g_tile_cache[TILE_BRICK]);
    gen_grass_tile(g_tile_cache[TILE_GRASS]);
    
    /* Upload tiles with colors */
    upload_tile_to_vram(TILE_DARK_BLUE, 1);    /* Dark blue */
    upload_tile_to_vram(TILE_LIGHT_BLUE, 9);   /* Light blue */
    upload_tile_to_vram(TILE_CHECKER_A, 3);    /* Cyan pattern */
    upload_tile_to_vram(TILE_CHECKER_B, 11);   /* Bright cyan */
    upload_tile_to_vram(TILE_BRICK, 4);        /* Red bricks */
    upload_tile_to_vram(TILE_GRASS, 2);        /* Green grass */
    
    /* Draw initial background */
    draw_background();
    
    /* Initialize sprites */
    init_sprites();
    
    while (1) {
        if (kbhit()) {
            int key = getch();
            if (key == 27) break;
            if (key == '+' || key == '=') add_ball();
            if (key == '-' || key == '_') {
                if (g_ball_count > 1) g_ball_count--;
            }
        }
        
        retro_vga_wait_vsync();
        
        /* DEBUG: Red overscan while working */
        outp(0x3C0, 0x11 | 0x20);
        outp(0x3C0, 0x04);
        
        /* Update ball positions every frame (1 pixel vertical, 8 pixel horizontal) */
        for (i = 0; i < g_ball_count; i++) {
            update_ball(&g_balls[i]);
        }
        
        /* Sort for correct overlap */
        sort_by_y();
        
        /* Build batch and render */
        build_batch_entries();
        retro_sprite_batch_update(
            (const retro_sprite_batch_entry_t __far *)g_batch_entries,
            g_ball_count,
            SCREEN_STRIDE
        );
        
        /* Reset overscan */
        outp(0x3C0, 0x11 | 0x20);
        outp(0x3C0, 0x00);
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    printf("Sprite Showcase Demo\n");
    printf("Final sprite count: %u\n", g_ball_count);
    return 0;
}
