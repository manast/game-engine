/*
 * Sprite Animation & Movement Demo
 *
 * Demonstrates:
 *  - Animated sprites using sprite sheets
 *  - Multiple sprites moving independently
 *  - Simple keyboard input (ESC to quit)
 *  - Frame timing via vertical retrace sync
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>

#include "retro/sprite_engine.h"
#include "retro/sprite_cache.h"
#include "retro/sprite_sheet.h"
#include "retro/vga.h"
#include "retro/debug.h"
#include "test_sprites.h"

#define MAX_ACTORS      8
#define SCREEN_WIDTH    320
#define SCREEN_HEIGHT   200
#define SCREEN_STRIDE   (SCREEN_WIDTH / 8)
#define ANIM_SPEED      8   /* Frames between animation updates */
#define INITIAL_ACTIVE_ACTORS 1

#define BG_SCRATCH_BASE  0x9000
#define BG_SLOT_SIZE     (TEST_SPRITE_STRIDE * TEST_SPRITE_HEIGHT)
#define SPRITE_COLOR_VARIANTS 4

#define SPRITE_FRAME_BYTES (TEST_SPRITE_FRAME_COUNT * TEST_SPRITE_FRAME_BYTES)
#define FRAMEBUFFER_PAGE_COUNT 2
#define FRAMEBUFFER_PAGE_SIZE  (SCREEN_STRIDE * SCREEN_HEIGHT)
#define BG_LAYER_SIZE          (BG_SLOT_SIZE * MAX_ACTORS)

typedef struct Actor {
    int16_t x;
    int16_t y;
    int16_t dx;
    int16_t dy;
    uint16_t current_frame;
    uint16_t anim_timer;
    bool active;
    uint16_t bg_offset[FRAMEBUFFER_PAGE_COUNT];
    uint16_t last_screen_offset[FRAMEBUFFER_PAGE_COUNT];
    bool bg_valid[FRAMEBUFFER_PAGE_COUNT];
    uint8_t color_variant;
} Actor;

static Actor g_actors[MAX_ACTORS];
static RetroSpriteHandle g_sprite_handles[SPRITE_COLOR_VARIANTS][TEST_SPRITE_FRAME_COUNT];
static RetroSpriteSheetSource g_variant_sheets[SPRITE_COLOR_VARIANTS];
static uint8_t __far g_variant_plane_data[SPRITE_COLOR_VARIANTS][RETRO_SPRITE_MAX_PLANES][SPRITE_FRAME_BYTES];
static uint16_t g_active_actor_count = INITIAL_ACTIVE_ACTORS;
static uint8_t g_render_order[MAX_ACTORS];
static const uint16_t g_framebuffer_page_offsets[FRAMEBUFFER_PAGE_COUNT] = {
    0,
    FRAMEBUFFER_PAGE_SIZE
};
static uint8_t g_display_page_index = 0;

static void debug_log_line(const char *msg)
{
    retro_debug_serial_write(msg);
    retro_debug_serial_write("\n");
}

static void debug_log_actor_count(void)
{
    retro_debug_serial_write("actors=");
    retro_debug_serial_write_hex16(g_active_actor_count);
    retro_debug_serial_write("\n");
}

static void randomize_actor(uint16_t index)
{
    Actor *actor = &g_actors[index];
    uint8_t page;
    actor->x = (int16_t)((rand() % (SCREEN_WIDTH - TEST_SPRITE_WIDTH)) & ~7);
    actor->y = (int16_t)(rand() % (SCREEN_HEIGHT - TEST_SPRITE_HEIGHT));
    actor->dx = (int16_t)((rand() % 3) - 1) * 8;
    actor->dy = (int16_t)((rand() % 3) - 1);
    if (actor->dx == 0 && actor->dy == 0) {
        actor->dx = 8;
    }
    actor->current_frame = (uint16_t)(rand() % TEST_SPRITE_FRAME_COUNT);
    actor->anim_timer = 0;
    for (page = 0; page < FRAMEBUFFER_PAGE_COUNT; ++page) {
        actor->bg_offset[page] = (uint16_t)(BG_SCRATCH_BASE +
                                            page * BG_LAYER_SIZE +
                                            index * BG_SLOT_SIZE);
        actor->last_screen_offset[page] = 0;
        actor->bg_valid[page] = false;
    }
    actor->color_variant = (uint8_t)(rand() % SPRITE_COLOR_VARIANTS);
}

static uint16_t sprite_compute_offset(uint16_t x, uint16_t y)
{
    return (uint16_t)(y * SCREEN_STRIDE + (x >> 3));
}

static void init_sprite_variants(void)
{
    static const uint8_t fill_planes[SPRITE_COLOR_VARIANTS] = { 0, 2, 0, 2 };
    static const uint8_t outline_planes[SPRITE_COLOR_VARIANTS] = { 1, 1, 3, 3 };
    uint16_t variant;
    uint16_t plane;

    (void)g_test_sprite_sheet; /* reference old sheet to avoid W202 (unused) warning */

    for (variant = 0; variant < SPRITE_COLOR_VARIANTS; ++variant) {
        for (plane = 0; plane < RETRO_SPRITE_MAX_PLANES; ++plane) {
            memset(g_variant_plane_data[variant][plane], 0, SPRITE_FRAME_BYTES);
        }

        memcpy(g_variant_plane_data[variant][fill_planes[variant]],
               g_test_sprite_plane0,
               SPRITE_FRAME_BYTES);
        memcpy(g_variant_plane_data[variant][outline_planes[variant]],
               g_test_sprite_plane1,
               SPRITE_FRAME_BYTES);

        g_variant_sheets[variant].mask = g_test_sprite_mask;
        for (plane = 0; plane < RETRO_SPRITE_MAX_PLANES; ++plane) {
            g_variant_sheets[variant].planes[plane] = g_variant_plane_data[variant][plane];
        }
        g_variant_sheets[variant].frame_width_pixels = TEST_SPRITE_WIDTH;
        g_variant_sheets[variant].frame_height_pixels = TEST_SPRITE_HEIGHT;
        g_variant_sheets[variant].plane_row_stride_bytes = TEST_SPRITE_STRIDE;
        g_variant_sheets[variant].mask_row_stride_bytes = TEST_SPRITE_STRIDE;
        g_variant_sheets[variant].frame_count = TEST_SPRITE_FRAME_COUNT;
        g_variant_sheets[variant].preshift = 0;
    }
}

static void init_actors(void)
{
    uint16_t i;
    g_active_actor_count = INITIAL_ACTIVE_ACTORS;
    for (i = 0; i < MAX_ACTORS; ++i) {
        randomize_actor(i);
        g_actors[i].active = (i < g_active_actor_count);
    }
}

static void update_actors(void)
{
    uint16_t i;
    for (i = 0; i < MAX_ACTORS; ++i) {
        if (!g_actors[i].active) continue;

        /* Update position */
        g_actors[i].x += g_actors[i].dx;
        g_actors[i].y += g_actors[i].dy;

        /* Bounce off edges (keep x byte-aligned) */
        if (g_actors[i].x < 0) {
            g_actors[i].x = 0;
            g_actors[i].dx = -g_actors[i].dx;
        } else if (g_actors[i].x > (int16_t)(SCREEN_WIDTH - TEST_SPRITE_WIDTH)) {
            g_actors[i].x = (int16_t)((SCREEN_WIDTH - TEST_SPRITE_WIDTH) & ~7);
            g_actors[i].dx = -g_actors[i].dx;
        }
        /* Keep x byte-aligned */
        g_actors[i].x = (int16_t)(g_actors[i].x & ~7);

        if (g_actors[i].y < 0) {
            g_actors[i].y = 0;
            g_actors[i].dy = -g_actors[i].dy;
        } else if (g_actors[i].y > (int16_t)(SCREEN_HEIGHT - TEST_SPRITE_HEIGHT)) {
            g_actors[i].y = (int16_t)(SCREEN_HEIGHT - TEST_SPRITE_HEIGHT);
            g_actors[i].dy = -g_actors[i].dy;
        }

        /* Animate */
        g_actors[i].anim_timer++;
        if (g_actors[i].anim_timer >= ANIM_SPEED) {
            g_actors[i].anim_timer = 0;
            g_actors[i].current_frame++;
            if (g_actors[i].current_frame >= TEST_SPRITE_FRAME_COUNT) {
                g_actors[i].current_frame = 0;
            }
        }
    }
}

static uint16_t build_render_order(void)
{
    uint16_t count = 0;
    uint16_t i;

    for (i = 0; i < MAX_ACTORS; ++i) {
        uint16_t insert_pos;
        if (!g_actors[i].active) continue;

        insert_pos = count;
        while (insert_pos > 0) {
            uint16_t prev_index = g_render_order[insert_pos - 1];
            if (g_actors[prev_index].y <= g_actors[i].y) {
                break;
            }
            g_render_order[insert_pos] = g_render_order[insert_pos - 1];
            --insert_pos;
        }
        g_render_order[insert_pos] = (uint8_t)i;
        ++count;
    }

    return count;
}

static void change_active_actor_count(int16_t delta)
{
    int16_t new_count = (int16_t)g_active_actor_count + delta;
    uint16_t i;

    if (new_count < 1) {
        new_count = 1;
    } else if (new_count > MAX_ACTORS) {
        new_count = MAX_ACTORS;
    }

    if ((uint16_t)new_count == g_active_actor_count) {
        return;
    }

    if (new_count > (int16_t)g_active_actor_count) {
        for (i = g_active_actor_count; i < (uint16_t)new_count; ++i) {
            randomize_actor(i);
            g_actors[i].active = true;
        }
    } else {
        for (i = (uint16_t)new_count; i < g_active_actor_count; ++i) {
            uint8_t page;
            if (g_actors[i].active) {
                for (page = 0; page < FRAMEBUFFER_PAGE_COUNT; ++page) {
                    if (!g_actors[i].bg_valid[page]) {
                        continue;
                    }
                    retro_vga_copy_rect_vram(g_actors[i].bg_offset[page],
                                             g_framebuffer_page_offsets[page] +
                                                 g_actors[i].last_screen_offset[page],
                                             TEST_SPRITE_STRIDE,
                                             TEST_SPRITE_HEIGHT,
                                             TEST_SPRITE_STRIDE,
                                             SCREEN_STRIDE);
                    g_actors[i].bg_valid[page] = false;
                }
            }
            g_actors[i].active = false;
        }
    }

    g_active_actor_count = (uint16_t)new_count;
    debug_log_actor_count();
}

static void render_actors(uint8_t page_index)
{
    uint16_t i;
    uint16_t ordered_count = build_render_order();
    RetroSpritePlacement placement;
    uint16_t page_offset = g_framebuffer_page_offsets[page_index];

    /* First restore the backgrounds that were saved last frame. */
    for (i = ordered_count; i > 0; --i) {
        Actor *actor = &g_actors[g_render_order[i - 1]];
        if (!actor->bg_valid[page_index]) continue;

        retro_vga_copy_rect_vram(actor->bg_offset[page_index],
                                 page_offset + actor->last_screen_offset[page_index],
                                 TEST_SPRITE_STRIDE,
                                 TEST_SPRITE_HEIGHT,
                                 TEST_SPRITE_STRIDE,
                                 SCREEN_STRIDE);
    }

    /* With the screen clean, capture fresh backgrounds for each sprite. */
    for (i = 0; i < ordered_count; ++i) {
        Actor *actor = &g_actors[g_render_order[i]];
        uint16_t dest_offset = sprite_compute_offset((uint16_t)actor->x,
                                                     (uint16_t)actor->y);
        retro_vga_copy_rect_vram(page_offset + dest_offset,
                                 actor->bg_offset[page_index],
                                 TEST_SPRITE_STRIDE,
                                 TEST_SPRITE_HEIGHT,
                                 SCREEN_STRIDE,
                                 TEST_SPRITE_STRIDE);
        actor->last_screen_offset[page_index] = dest_offset;
        actor->bg_valid[page_index] = true;
    }

    /* Finally draw sprites from top to bottom for steadier overlap. */
    for (i = 0; i < ordered_count; ++i) {
        Actor *actor = &g_actors[g_render_order[i]];
        placement.x = (uint16_t)actor->x;
        placement.y = (uint16_t)actor->y;

        retro_sprite_engine_draw_cached(
            &g_sprite_handles[actor->color_variant][actor->current_frame],
            &placement);
    }
}

int main(void)
{
    RetroSpriteEngineConfig engine_cfg;
    RetroSpriteCacheConfig cache_cfg;
    uint16_t i;
    bool running = true;
    bool paused = false;

    retro_debug_serial_init(RETRO_DEBUG_SERIAL_DIV_9600);
    debug_log_line("sprite_demo boot");

    printf("Sprite Animation Demo\n");
    printf("Press any key to start. ESC=quit, SPACE=pause, +/- adjusts actor count.\n");
    getch();

    /* Initialize engine */
    engine_cfg.screen_width = SCREEN_WIDTH;
    engine_cfg.screen_height = SCREEN_HEIGHT;
    engine_cfg.bytes_per_scanline = SCREEN_WIDTH / 8;
    engine_cfg.vram_bytes = 256UL * 1024UL;
    engine_cfg.invisible_margin_pixels = 16;
    engine_cfg.frontbuffer_segment = 0xA000;
    engine_cfg.backbuffer_segment = 0x0000;

    cache_cfg.max_entries = 32;
    cache_cfg.vram_budget_bytes = 200UL * 1024UL;
    cache_cfg.staging_buffer_bytes = 32UL * 1024UL;

    if (!retro_sprite_engine_init(&engine_cfg, &cache_cfg)) {
        printf("Failed to init sprite engine\n");
        return 1;
    }

    init_sprite_variants();

    {
        uint16_t variant;
        for (variant = 0; variant < SPRITE_COLOR_VARIANTS; ++variant) {
            for (i = 0; i < TEST_SPRITE_FRAME_COUNT; ++i) {
                if (!retro_sprite_cache_stage_sheet_frame(&g_variant_sheets[variant], i,
                                                         &g_sprite_handles[variant][i])) {
                    printf("Failed to stage variant %u frame %u\n",
                           (unsigned)variant, (unsigned)i);
                    retro_sprite_engine_shutdown();
                    return 1;
                }
            }
        }
    }

    /* Initialize actors */
    init_actors();
    debug_log_actor_count();

    /* Set graphics mode and clear screen */
    retro_vga_set_mode(VGA_MODE_0DH);  /* 320x200x16 */
    retro_vga_clear_screen(0x01);  /* Dark blue background */

    /* Main loop */
    while (running) {
        /* Check for ESC/SPACE */
        if (kbhit()) {
            int key = getch();
            if (key == 27) {  /* ESC */
                running = false;
            } else if (key == ' ') {
                paused = !paused;
                debug_log_line(paused ? "paused" : "resumed");
            } else if (key == '+' || key == '=') {
                change_active_actor_count(1);
            } else if (key == '-' || key == '_') {
                change_active_actor_count(-1);
            }
        }

        /* Wait for vsync to avoid tearing */
        retro_vga_wait_vsync();

        /* Update game state */
        if (!paused) {
            update_actors();
        }

        /* Render frame into the back page and flip when done */
        {
            uint8_t render_page = (uint8_t)(g_display_page_index ^ 1u);
            uint16_t render_offset = g_framebuffer_page_offsets[render_page];
            retro_sprite_engine_begin_frame(render_offset);
            render_actors(render_page);
            retro_sprite_engine_end_frame();
            retro_vga_set_display_start(render_offset);
            g_display_page_index = render_page;
        }
    }

    /* Restore text mode */
    retro_vga_set_mode(VGA_MODE_TEXT);

    retro_sprite_engine_shutdown();
    printf("Demo finished.\n");
    return 0;
}
