/*
 * Mode X Demo
 * 
 * Demonstrates:
 * - Mode X initialization (320x200x256)
 * - Double buffering with page flip
 * - Pixel-perfect sprite positioning
 * - Smooth 1-pixel movement in any direction
 */
#include <conio.h>
#include <dos.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "retro/modex.h"

#define MAX_BALLS       32
#define INITIAL_BALLS   8

/* 16x16 ball sprite - linear format (256 bytes) */
static uint8_t g_ball_linear[256];

/* Ball state */
typedef struct {
    int16_t x, y;
    int16_t dx, dy;
    uint8_t color;
} Ball;

static Ball g_balls[MAX_BALLS];
static uint8_t g_ball_count = INITIAL_BALLS;
static retro_modex_sprite_t g_sprite_list[MAX_BALLS];

/* ============================================================================
 * SPRITE GENERATION
 * ============================================================================ */

/*
 * Generate a circular ball sprite with gradient
 */
static void generate_ball_sprite(uint8_t base_color)
{
    int cx = 7, cy = 7;  /* Center */
    int r = 7;           /* Radius */
    int x, y;
    
    memset(g_ball_linear, 0, 256);  /* Color 0 = transparent */
    
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int dx = x - cx;
            int dy = y - cy;
            int dist_sq = dx * dx + dy * dy;
            
            if (dist_sq <= r * r) {
                /* Inside circle - gradient based on distance */
                int shade = (dist_sq * 4) / (r * r);
                g_ball_linear[y * 16 + x] = base_color + shade;
            }
        }
    }
    
    /* Add highlight in top-left */
    g_ball_linear[3 * 16 + 4] = base_color + 8;
    g_ball_linear[3 * 16 + 5] = base_color + 8;
    g_ball_linear[4 * 16 + 3] = base_color + 8;
    g_ball_linear[4 * 16 + 4] = base_color + 12;
    g_ball_linear[4 * 16 + 5] = base_color + 8;
    g_ball_linear[5 * 16 + 4] = base_color + 8;
}

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

static void init_palette(void)
{
    int i;
    
    /* Color 0 = transparent (black) */
    retro_modex_palette_set(0, 0, 0, 0);
    
    /* Background gradient (colors 1-15) */
    for (i = 1; i < 16; i++) {
        retro_modex_palette_set(i, 0, 0, i * 4);  /* Dark blue gradient */
    }
    
    /* Ball colors (groups of 16 colors each for gradient) */
    /* Red balls: 16-31 */
    for (i = 0; i < 16; i++) {
        retro_modex_palette_set(16 + i, 63 - i * 2, i, i);
    }
    
    /* Green balls: 32-47 */
    for (i = 0; i < 16; i++) {
        retro_modex_palette_set(32 + i, i, 63 - i * 2, i);
    }
    
    /* Cyan balls: 48-63 */
    for (i = 0; i < 16; i++) {
        retro_modex_palette_set(48 + i, i, 63 - i, 63 - i);
    }
    
    /* Yellow balls: 64-79 */
    for (i = 0; i < 16; i++) {
        retro_modex_palette_set(64 + i, 63 - i, 63 - i, i);
    }
    
    /* White text: 255 */
    retro_modex_palette_set(255, 63, 63, 63);
}

static void init_sprites(void)
{
    /* Upload ball sprites with different colors */
    generate_ball_sprite(16);  /* Red */
    retro_modex_sprite_upload(0, g_ball_linear, 16, 16);
    
    generate_ball_sprite(32);  /* Green */
    retro_modex_sprite_upload(1, g_ball_linear, 16, 16);
    
    generate_ball_sprite(48);  /* Cyan */
    retro_modex_sprite_upload(2, g_ball_linear, 16, 16);
    
    generate_ball_sprite(64);  /* Yellow */
    retro_modex_sprite_upload(3, g_ball_linear, 16, 16);
}

static void init_balls(void)
{
    uint8_t i;
    
    for (i = 0; i < INITIAL_BALLS; i++) {
        g_balls[i].x = 20 + (rand() % 280);
        g_balls[i].y = 20 + (rand() % 160);
        
        /* Random velocity: -2 to +2 pixels per frame */
        g_balls[i].dx = (rand() % 5) - 2;
        g_balls[i].dy = (rand() % 5) - 2;
        if (g_balls[i].dx == 0 && g_balls[i].dy == 0) {
            g_balls[i].dx = 1;
        }
        
        g_balls[i].color = i % 4;  /* Cycle through 4 colors */
    }
}

/* ============================================================================
 * DRAWING
 * ============================================================================ */

static void draw_background(void)
{
    int y;
    
    /* Gradient background */
    for (y = 0; y < 200; y++) {
        uint8_t color = 1 + (y / 14);  /* Colors 1-14 based on Y */
        if (color > 14) color = 14;
        retro_modex_hline(0, 319, y, color);
    }
}

static void draw_info(uint32_t frame_count)
{
    /* Simple pixel-based indicators */
    int i;
    
    /* Frame counter as dots in top-left */
    for (i = 0; i < 8; i++) {
        if (frame_count & (1 << i)) {
            retro_modex_pixel(4 + i * 3, 4, 255);
            retro_modex_pixel(5 + i * 3, 4, 255);
            retro_modex_pixel(4 + i * 3, 5, 255);
            retro_modex_pixel(5 + i * 3, 5, 255);
        }
    }
    
    /* Ball count indicator */
    for (i = 0; i < g_ball_count; i++) {
        retro_modex_pixel(4 + i * 2, 10, 255);
    }
}

/* ============================================================================
 * GAME LOOP
 * ============================================================================ */

static void update_balls(void)
{
    uint8_t i;
    
    for (i = 0; i < g_ball_count; i++) {
        Ball *b = &g_balls[i];
        
        /* Move */
        b->x += b->dx;
        b->y += b->dy;
        
        /* Bounce off edges */
        if (b->x < 0) {
            b->x = 0;
            b->dx = -b->dx;
        } else if (b->x > 320 - 16) {
            b->x = 320 - 16;
            b->dx = -b->dx;
        }
        
        if (b->y < 0) {
            b->y = 0;
            b->dy = -b->dy;
        } else if (b->y > 200 - 16) {
            b->y = 200 - 16;
            b->dy = -b->dy;
        }
    }
}

static void build_sprite_list(void)
{
    uint8_t i;
    
    for (i = 0; i < g_ball_count; i++) {
        g_sprite_list[i].x = g_balls[i].x;
        g_sprite_list[i].y = g_balls[i].y;
        g_sprite_list[i].sprite_id = g_balls[i].color;
        g_sprite_list[i].flags = MODEX_TRANSPARENT;
    }
}

static void add_ball(void)
{
    if (g_ball_count >= MAX_BALLS) return;
    
    g_balls[g_ball_count].x = 160;
    g_balls[g_ball_count].y = 100;
    g_balls[g_ball_count].dx = (rand() % 5) - 2;
    g_balls[g_ball_count].dy = (rand() % 5) - 2;
    if (g_balls[g_ball_count].dx == 0 && g_balls[g_ball_count].dy == 0) {
        g_balls[g_ball_count].dx = 1;
    }
    g_balls[g_ball_count].color = g_ball_count % 4;
    g_ball_count++;
}

static void remove_ball(void)
{
    if (g_ball_count > 1) {
        g_ball_count--;
    }
}

/* ============================================================================
 * MAIN
 * ============================================================================ */

int main(void)
{
    retro_modex_state_t state;
    uint32_t frame_count = 0;
    char key;
    
    /* Initialize */
    if (retro_modex_init(200, &state) != RETRO_MODEX_OK) {
        printf("Failed to initialize Mode X!\n");
        return 1;
    }
    
    init_palette();
    init_sprites();
    init_balls();
    
    printf("Mode X Demo\n");
    printf("Cache: %u bytes free\n", state.cache_size - state.cache_used);
    delay(1000);
    
    /* Main loop */
    while (1) {
        /* Check input */
        if (kbhit()) {
            key = getch();
            if (key == 27) break;       /* ESC to quit */
            if (key == '+' || key == '=') add_ball();
            if (key == '-' || key == '_') remove_ball();
        }
        
        /* Update */
        update_balls();
        build_sprite_list();
        
        /* Draw to back buffer */
        draw_background();
        retro_modex_sprite_batch(g_sprite_list, g_ball_count);
        draw_info(frame_count);
        
        /* Flip pages */
        retro_modex_flip();
        
        frame_count++;
    }
    
    /* Cleanup */
    retro_modex_shutdown();
    
    printf("Mode X Demo - %lu frames\n", frame_count);
    printf("Final ball count: %d\n", g_ball_count);
    
    return 0;
}
