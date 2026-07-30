/*
 * test_composite_actor.c - Unit tests for composite actor system
 *
 * Tests the multi-part sprite actor system including:
 * - Initialization and part setup
 * - Position and movement
 * - Flip/mirror handling
 * - Part enable/disable
 * - Visibility and render order
 *
 * Build: cc -o test_composite tests/test_composite_actor.c \
 *           engine/src/composite/composite_actor.c \
 *           engine/src/viewport/viewport.c \
 *           -Iengine/include -DTEST_HOST
 * Run: ./test_composite
 */

#include <stdio.h>
#include <string.h>
#include "retro/composite_types.h"
#include "retro/composite_actor.h"
#include "retro/viewport.h"

/*============================================================================
 * STUB IMPLEMENTATIONS FOR HOST TESTING
 *============================================================================*/

/* Stub for tilemap VRAM calculation - returns mock VRAM offset */
uint16_t retro_modex_tilemap_calc_sprite_vram_screen(
    const retro_modex_tilemap_t *tm, int16_t x, int16_t y, uint8_t *xoff) {
    (void)tm;
    if (xoff) *xoff = 0;
    /* Simple mock: return a VRAM offset based on screen position */
    return (uint16_t)(y * 256 + x / 4);
}

/* Sprite batch stubs are provided by composite_actor.c under TEST_HOST */
#include "retro/sprite_batch.h"

/*============================================================================
 * TEST FRAMEWORK
 *============================================================================*/

/* Test counters */
static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    printf("  [TEST] %s... ", name); \
    tests_run++; \
} while(0)

#define PASS() do { \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define FAIL(msg) do { \
    printf("FAIL: %s\n", msg); \
} while(0)

#define ASSERT_EQ(expected, actual, msg) do { \
    if ((expected) != (actual)) { \
        FAIL(msg); \
        printf("      Expected: %d, Got: %d\n", (int)(expected), (int)(actual)); \
        return; \
    } \
} while(0)

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        FAIL(msg); \
        return; \
    } \
} while(0)

/*============================================================================
 * MOCK DATA - Simple 2-part actor (body + head)
 *============================================================================*/

static const retro_part_def_t g_test_parts_2[] = {
    /* Part 0: Body - bottom */
    {
        .offset_x = 0, .offset_y = 16,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .anim_speed = 0,
        .flags = 0,
        .z_order = 10
    },
    /* Part 1: Head - top */
    {
        .offset_x = 0, .offset_y = 0,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .anim_speed = 0,
        .flags = 0,
        .z_order = 20
    }
};

static const retro_composite_def_t g_test_def_2part = {
    .name = "test_2part",
    .parts = g_test_parts_2,
    .part_count = 2,
    .bounding_width = 16,
    .bounding_height = 32,
    .origin_x = 8,
    .origin_y = 16
};

/*============================================================================
 * MOCK DATA - 4-part actor with mirrored arm (like boss)
 *============================================================================*/

static const retro_part_def_t g_test_parts_4[] = {
    /* Part 0: Head */
    { .offset_x = 16, .offset_y = 0, .size = VRAM_SIZE_16x16, .z_order = 20 },
    /* Part 1: Body */
    { .offset_x = 16, .offset_y = 16, .size = VRAM_SIZE_16x16, .z_order = 10 },
    /* Part 2: Left arm */
    { .offset_x = 0, .offset_y = 12, .size = VRAM_SIZE_16x16, .flags = PART_FLAG_OPTIONAL, .z_order = 15 },
    /* Part 3: Right arm (mirrored) */
    { .offset_x = 32, .offset_y = 12, .size = VRAM_SIZE_16x16, .flags = PART_FLAG_OPTIONAL | PART_FLAG_FLIP_H, .z_order = 15 }
};

static const retro_composite_def_t g_test_def_4part = {
    .name = "test_4part",
    .parts = g_test_parts_4,
    .part_count = 4,
    .bounding_width = 48,
    .bounding_height = 32,
    .origin_x = 24,
    .origin_y = 16
};

static const retro_part_def_t g_test_opaque_part = {
    .offset_x = 0,
    .offset_y = 0,
    .size = VRAM_SIZE_16x16,
    .frame_count = 1,
    .draw_mode = PART_DRAW_OPAQUE
};

static const retro_composite_def_t g_test_opaque_def = {
    .name = "test_opaque",
    .parts = &g_test_opaque_part,
    .part_count = 1,
    .bounding_width = 16,
    .bounding_height = 16
};

/*============================================================================
 * INITIALIZATION TESTS
 *============================================================================*/

void test_init_basic(void)
{
    retro_composite_actor_t actor;
    
    TEST("init_basic");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    ASSERT_EQ(2, actor.def->part_count, "part_count mismatch");
    ASSERT_EQ(0, actor.world_x, "world_x should be 0");
    ASSERT_EQ(0, actor.world_y, "world_y should be 0");
    ASSERT_EQ(ACTOR_COORD_WORLD, actor.coord_mode,
              "coordinate mode should default to world");
    ASSERT_EQ(COMPOSITE_STATE_HIDDEN, actor.state, "initial state should be HIDDEN");
    ASSERT_EQ(0, actor.was_visible, "was_visible should be 0");
    
    PASS();
}

void test_init_4part(void)
{
    retro_composite_actor_t actor;
    
    TEST("init_4part");
    
    retro_composite_init(&actor, &g_test_def_4part, NULL);
    
    ASSERT_EQ(4, actor.def->part_count, "part_count mismatch");
    ASSERT_EQ(48, actor.def->bounding_width, "bounding_width mismatch");
    ASSERT_EQ(32, actor.def->bounding_height, "bounding_height mismatch");
    
    PASS();
}

void test_set_part_cache(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_part_cache");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    /* New API: sprite_cache, scratch_addr page0, scratch_addr page1 */
    retro_composite_set_part_cache(&actor, 0, 0x1000, 0x2000, 0x2080);
    retro_composite_set_part_cache(&actor, 1, 0x1100, 0x2100, 0x2180);
    
    ASSERT_EQ(0x1000, actor.parts[0].sprite_cache, "part 0 sprite_cache");
    ASSERT_EQ(0x2000, actor.parts[0].scratch_addr[0], "part 0 scratch_addr[0]");
    ASSERT_EQ(0x2080, actor.parts[0].scratch_addr[1], "part 0 scratch_addr[1]");
    ASSERT_EQ(0x1100, actor.parts[1].sprite_cache, "part 1 sprite_cache");
    ASSERT_EQ(0x2100, actor.parts[1].scratch_addr[0], "part 1 scratch_addr[0]");
    ASSERT_EQ(0x2180, actor.parts[1].scratch_addr[1], "part 1 scratch_addr[1]");
    
    PASS();
}

void test_set_stride(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_stride");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_stride(&actor, 256);
    
    ASSERT_EQ(256, actor.screen_stride, "screen_stride mismatch");
    
    PASS();
}

/*============================================================================
 * POSITION TESTS
 *============================================================================*/

void test_set_position(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_position");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_position(&actor, 100, 50);
    
    ASSERT_EQ(100, actor.world_x, "world_x mismatch");
    ASSERT_EQ(50, actor.world_y, "world_y mismatch");
    
    PASS();
}

void test_move(void)
{
    retro_composite_actor_t actor;
    
    TEST("move");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_position(&actor, 100, 50);
    retro_composite_move(&actor, 10, -5);
    
    ASSERT_EQ(110, actor.world_x, "world_x after move");
    ASSERT_EQ(45, actor.world_y, "world_y after move");
    
    PASS();
}

void test_velocity(void)
{
    retro_composite_actor_t actor;
    
    TEST("velocity");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_position(&actor, 100, 50);
    retro_composite_set_velocity(&actor, 3, -2);
    retro_composite_apply_velocity(&actor);
    
    ASSERT_EQ(103, actor.world_x, "world_x after velocity");
    ASSERT_EQ(48, actor.world_y, "world_y after velocity");
    
    /* Apply again */
    retro_composite_apply_velocity(&actor);
    ASSERT_EQ(106, actor.world_x, "world_x after 2nd velocity");
    ASSERT_EQ(46, actor.world_y, "world_y after 2nd velocity");
    
    PASS();
}

/*============================================================================
 * FLIP TESTS
 *============================================================================*/

void test_set_flip_h(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_flip_h");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    ASSERT_EQ(0, actor.actor_flags & ACTOR_FLAG_FLIP_H, "should not be flipped initially");
    
    retro_composite_set_flip(&actor, 1, 0);
    ASSERT_TRUE(actor.actor_flags & ACTOR_FLAG_FLIP_H, "should be flipped H");
    ASSERT_EQ(0, actor.actor_flags & ACTOR_FLAG_FLIP_V, "should not be flipped V");
    
    retro_composite_set_flip(&actor, 0, 0);
    ASSERT_EQ(0, actor.actor_flags & ACTOR_FLAG_FLIP_H, "should not be flipped H after clear");
    
    PASS();
}

void test_set_flip_v(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_flip_v");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_flip(&actor, 0, 1);
    
    ASSERT_EQ(0, actor.actor_flags & ACTOR_FLAG_FLIP_H, "should not be flipped H");
    ASSERT_TRUE(actor.actor_flags & ACTOR_FLAG_FLIP_V, "should be flipped V");
    
    PASS();
}

void test_part_flip_flag(void)
{
    retro_composite_actor_t actor;
    
    TEST("part_flip_flag (mirrored part)");
    
    retro_composite_init(&actor, &g_test_def_4part, NULL);
    
    /* Part 3 has PART_FLAG_FLIP_H set in definition */
    ASSERT_TRUE(g_test_def_4part.parts[3].flags & PART_FLAG_FLIP_H, "part 3 should have FLIP_H flag");
    
    PASS();
}

void test_set_part_flip(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_part_flip");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    /* Initially no flip */
    ASSERT_EQ(0, actor.parts[0].flip_flags, "part 0 should have no flip");
    
    /* Set flip on part 0 */
    retro_composite_set_part_flip(&actor, 0, PART_FLAG_FLIP_H);
    ASSERT_TRUE(actor.parts[0].flip_flags & PART_FLAG_FLIP_H, "part 0 should have flip H");
    
    /* Clear flip */
    retro_composite_set_part_flip(&actor, 0, 0);
    ASSERT_EQ(0, actor.parts[0].flip_flags, "part 0 should have no flip after clear");
    
    PASS();
}

/*============================================================================
 * PART ENABLE/DISABLE TESTS
 *============================================================================*/

void test_part_enabled_default(void)
{
    retro_composite_actor_t actor;
    
    TEST("part_enabled (default)");
    
    retro_composite_init(&actor, &g_test_def_4part, NULL);
    
    /* All parts should be enabled by default */
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 0), "part 0 should be enabled");
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 1), "part 1 should be enabled");
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 2), "part 2 should be enabled");
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 3), "part 3 should be enabled");
    
    PASS();
}

void test_part_disable(void)
{
    retro_composite_actor_t actor;
    
    TEST("part_disable");
    
    retro_composite_init(&actor, &g_test_def_4part, NULL);
    
    /* Disable left arm (part 2) - simulating destruction */
    retro_composite_set_part_enabled(&actor, 2, 0);
    
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 0), "part 0 still enabled");
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 1), "part 1 still enabled");
    ASSERT_EQ(0, retro_composite_is_part_enabled(&actor, 2), "part 2 should be disabled");
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 3), "part 3 still enabled");
    
    PASS();
}

void test_part_reenable(void)
{
    retro_composite_actor_t actor;
    
    TEST("part_reenable");
    
    retro_composite_init(&actor, &g_test_def_4part, NULL);
    
    retro_composite_set_part_enabled(&actor, 2, 0);
    ASSERT_EQ(0, retro_composite_is_part_enabled(&actor, 2), "part 2 disabled");
    
    retro_composite_set_part_enabled(&actor, 2, 1);
    ASSERT_TRUE(retro_composite_is_part_enabled(&actor, 2), "part 2 re-enabled");
    
    PASS();
}

/*============================================================================
 * VISIBILITY TESTS (without tilemap - tests state machine only)
 *============================================================================*/

void test_is_visible_on_screen(void)
{
    retro_composite_actor_t actor;
    retro_viewport_t vp;
    
    TEST("is_visible (on screen)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_composite_set_position(&actor, 100, 50);
    
    ASSERT_TRUE(retro_composite_is_visible(&actor, &vp), "should be visible");
    
    PASS();
}

void test_is_visible_off_left(void)
{
    retro_composite_actor_t actor;
    retro_viewport_t vp;
    
    TEST("is_visible (off left)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_viewport_init(&vp, 100, 0, 320, 200);
    retro_composite_set_position(&actor, 50, 50);  /* 50 + 16 < 100 -> off screen */
    
    ASSERT_EQ(0, retro_composite_is_visible(&actor, &vp), "should not be visible");
    
    PASS();
}

void test_is_visible_off_right(void)
{
    retro_composite_actor_t actor;
    retro_viewport_t vp;
    
    TEST("is_visible (off right)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_composite_set_position(&actor, 350, 50);  /* 350 >= 320 -> off screen */
    
    ASSERT_EQ(0, retro_composite_is_visible(&actor, &vp), "should not be visible");
    
    PASS();
}

void test_is_visible_off_top(void)
{
    retro_composite_actor_t actor;
    retro_viewport_t vp;
    
    TEST("is_visible (off top)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_viewport_init(&vp, 0, 100, 320, 200);
    retro_composite_set_position(&actor, 100, 50);  /* 50 + 32 < 100 -> off screen */
    
    ASSERT_EQ(0, retro_composite_is_visible(&actor, &vp), "should not be visible");
    
    PASS();
}

void test_is_visible_off_bottom(void)
{
    retro_composite_actor_t actor;
    retro_viewport_t vp;
    
    TEST("is_visible (off bottom)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_composite_set_position(&actor, 100, 250);  /* 250 >= 200 -> off screen */
    
    ASSERT_EQ(0, retro_composite_is_visible(&actor, &vp), "should not be visible");
    
    PASS();
}

void test_is_visible_partial_overlap(void)
{
    retro_composite_actor_t actor;
    retro_viewport_t vp;
    
    TEST("is_visible (partial overlap)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_composite_set_position(&actor, 310, 50);  /* 310 + 16 > 320, but starts at 310 < 320 */
    
    ASSERT_TRUE(retro_composite_is_visible(&actor, &vp), "should be visible (partial)");
    
    PASS();
}

/*============================================================================
 * ANIMATION STATE TESTS
 *============================================================================*/

void test_get_state_default(void)
{
    retro_composite_actor_t actor;
    
    TEST("get_state (default)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    ASSERT_EQ(0, retro_composite_get_state(&actor), "default state should be 0");
    
    PASS();
}

void test_set_state_no_anims(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_state (no anims - returns early)");
    
    /* Without animation data, set_state is a no-op */
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_state(&actor, 2);
    
    /* State should remain 0 since there's no animation system */
    ASSERT_EQ(0, retro_composite_get_state(&actor), "state unchanged without anims");
    
    PASS();
}

void test_set_part_frame(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_part_frame (within bounds)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    /* Initially frame 0 */
    ASSERT_EQ(0, actor.parts[0].current_frame, "part 0 initial frame");
    
    /* frame_count=1, so only frame 0 is valid. Frame 3 would be out of range. */
    /* Test with frame 0 (the only valid frame) */
    retro_composite_set_part_frame(&actor, 0, 0);
    ASSERT_EQ(0, actor.parts[0].current_frame, "part 0 frame 0 valid");
    
    /* Part 1 should be unaffected */
    ASSERT_EQ(0, actor.parts[1].current_frame, "part 1 frame unchanged");
    
    PASS();
}

void test_set_part_frame_out_of_range(void)
{
    retro_composite_actor_t actor;
    
    TEST("set_part_frame (out of range - ignored)");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    /* Set to out-of-range frame - should be ignored */
    retro_composite_set_part_frame(&actor, 0, 99);
    ASSERT_EQ(0, actor.parts[0].current_frame, "out-of-range frame ignored");
    
    PASS();
}

/*============================================================================
 * SCREEN BOUNDS TEST
 *============================================================================*/

void test_get_screen_bounds(void)
{
    retro_composite_actor_t actor;
    int16_t out_x, out_y, out_w, out_h;
    
    TEST("get_screen_bounds");
    
    retro_composite_init(&actor, &g_test_def_4part, NULL);
    retro_composite_set_position(&actor, 200, 100);
    
    retro_composite_get_screen_bounds(&actor, 50, 25, &out_x, &out_y, &out_w, &out_h);
    
    /* Screen pos = world - camera: 200-50=150, 100-25=75 */
    ASSERT_EQ(150, out_x, "screen x");
    ASSERT_EQ(75, out_y, "screen y");
    ASSERT_EQ(48, out_w, "width");
    ASSERT_EQ(32, out_h, "height");
    
    PASS();
}

void test_screen_coordinate_mode(void)
{
    retro_composite_actor_t actor;
    int16_t out_x, out_y, out_w, out_h;

    TEST("screen coordinate mode ignores camera");

    retro_composite_init(&actor, &g_test_def_4part, NULL);
    retro_composite_set_coord_mode(&actor, ACTOR_COORD_SCREEN);
    retro_composite_set_position(&actor, 200, 100);

    retro_composite_get_screen_bounds(&actor, 50, 25,
                                      &out_x, &out_y, &out_w, &out_h);

    ASSERT_EQ(200, out_x, "screen x should ignore camera");
    ASSERT_EQ(100, out_y, "screen y should ignore camera");
    ASSERT_EQ(48, out_w, "width");
    ASSERT_EQ(32, out_h, "height");

    PASS();
}

void test_screen_coordinate_update_ignores_camera(void)
{
    retro_composite_actor_t actor;
    retro_modex_tilemap_t tilemap;
    retro_viewport_t viewport;
    uint16_t initial_vram;

    TEST("screen coordinate update ignores camera");

    memset(&tilemap, 0, sizeof(tilemap));
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_coord_mode(&actor, ACTOR_COORD_SCREEN);
    retro_composite_set_position(&actor, 100, 80);
    retro_viewport_init(&viewport, 0, 0, 320, 200);

    retro_composite_update(&actor, 0, &viewport, &tilemap);
    initial_vram = actor.parts[0].vram_addr[0];

    retro_viewport_set_position(&viewport, 48, 24);
    retro_composite_update(&actor, 0, &viewport, &tilemap);

    ASSERT_EQ(initial_vram, actor.parts[0].vram_addr[0],
              "screen-space part VRAM should ignore camera");

    PASS();
}

/*============================================================================
 * BATCH DISPATCH TESTS
 *============================================================================*/

void test_batch_dispatch_default_masked(void)
{
    retro_composite_actor_t actor;
    retro_sprite_batch_entry_t entries[1];
    retro_sprite_batch_t batch;

    TEST("batch dispatch defaults to masked");

    memset(&batch, 0, sizeof(batch));
    batch.entries = entries;
    batch.capacity = 1;
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    retro_composite_set_part_cache(&actor, 0, 0x4000, 0x5000, 0x5100);
    actor.parts[0].runtime_flags |= PART_RT_VISIBLE;
    actor.parts[0].vram_addr[0] = 0x1234;

    ASSERT_EQ(1, retro_composite_add_to_batch(&actor, 0, &batch),
              "one visible part should be added");
    ASSERT_EQ(1, batch.count, "batch entry count");
    ASSERT_EQ(SPRITE_TYPE_NORMAL, entries[0].sprite_type,
              "default draw mode should use masked sprite");
    ASSERT_EQ(0x4000, entries[0].sprite_cache, "masked sprite cache");

    PASS();
}

void test_batch_dispatch_opaque(void)
{
    retro_composite_actor_t actor;
    retro_sprite_batch_entry_t entries[1];
    retro_sprite_batch_t batch;

    TEST("batch dispatches explicit opaque part");

    memset(&batch, 0, sizeof(batch));
    batch.entries = entries;
    batch.capacity = 1;
    retro_composite_init(&actor, &g_test_opaque_def, NULL);
    retro_composite_set_part_cache(&actor, 0, 0x4200, 0x5200, 0x5300);
    actor.parts[0].runtime_flags |= PART_RT_VISIBLE;
    actor.parts[0].vram_addr[0] = 0x2345;
    actor.parts[0].x_offset = 2;

    ASSERT_EQ(1, retro_composite_add_to_batch(&actor, 0, &batch),
              "opaque part should be added");
    ASSERT_EQ(1, batch.count, "batch entry count");
    ASSERT_EQ(SPRITE_TYPE_OPAQUE, entries[0].sprite_type,
              "opaque draw mode should use opaque sprite");
    ASSERT_EQ(0x2345, entries[0].new_vram, "opaque destination");
    ASSERT_EQ(0x5200, entries[0].scratch, "opaque page scratch");
    ASSERT_EQ(0x4200, entries[0].sprite_cache, "opaque sprite cache");
    ASSERT_EQ(2, entries[0].x_offset, "opaque x offset");
    ASSERT_EQ(BATCH_ENTER, entries[0].flags, "opaque enter flags");

    PASS();
}

void test_part_batch_dispatch_opaque_ram(void)
{
    static uint8_t sprite_pixels[256];
    retro_composite_actor_t actor;
    retro_sprite_batch_entry_ram_t entries[1];
    retro_sprite_batch_t batch;

    TEST("per-part batch dispatches opaque RAM draw");

    memset(&batch, 0, sizeof(batch));
    batch.ram_entries = entries;
    batch.ram_capacity = 1;
    retro_composite_init(&actor, &g_test_opaque_def, NULL);
    retro_composite_set_part_ram_vram_bg(
        &actor, 0, sprite_pixels, 0x6000, 0x6100);

    retro_composite_part_add_to_batch(
        &actor, 0, &batch, 0, 0x3456, 3, 2, 1);

    ASSERT_EQ(1, batch.ram_count, "opaque RAM batch entry count");
    ASSERT_EQ(0x3456, entries[0].new_vram, "opaque RAM destination");
    ASSERT_EQ(0x6000, entries[0].background_vram,
              "opaque RAM page scratch");
    ASSERT_EQ(3, entries[0].x_offset, "opaque RAM x offset");
    ASSERT_EQ(2, entries[0].clip_top, "opaque RAM top clip");
    ASSERT_EQ(1, entries[0].clip_bottom, "opaque RAM bottom clip");
    ASSERT_EQ(BATCH_SAVE | BATCH_DRAW | BATCH_OPAQUE,
              entries[0].flags, "opaque RAM draw flags");

    PASS();
}

/*============================================================================
 * COMMIT TEST
 *============================================================================*/

void test_commit_updates_was_visible(void)
{
    retro_composite_actor_t actor;
    
    TEST("commit updates was_visible");
    
    retro_composite_init(&actor, &g_test_def_2part, NULL);
    
    /* Initially hidden */
    ASSERT_EQ(0, actor.was_visible, "initially not was_visible");
    
    /* Simulate becoming visible */
    actor.state = COMPOSITE_STATE_VISIBLE;
    retro_composite_commit(&actor, 0);  /* Page 0 - doesn't affect was_visible test */
    
    ASSERT_EQ(1, actor.was_visible, "was_visible after commit when visible");
    
    /* Simulate becoming hidden */
    actor.state = COMPOSITE_STATE_HIDDEN;
    retro_composite_commit(&actor, 0);  /* Page 0 */
    
    ASSERT_EQ(0, actor.was_visible, "was_visible after commit when hidden");
    
    PASS();
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║     Composite Actor System - Unit Tests                  ║\n");
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
    
    printf("Initialization Tests:\n");
    test_init_basic();
    test_init_4part();
    test_set_part_cache();
    test_set_stride();
    
    printf("\nPosition Tests:\n");
    test_set_position();
    test_move();
    test_velocity();
    
    printf("\nFlip Tests:\n");
    test_set_flip_h();
    test_set_flip_v();
    test_part_flip_flag();
    test_set_part_flip();
    
    printf("\nPart Enable/Disable Tests:\n");
    test_part_enabled_default();
    test_part_disable();
    test_part_reenable();
    
    printf("\nVisibility Tests:\n");
    test_is_visible_on_screen();
    test_is_visible_off_left();
    test_is_visible_off_right();
    test_is_visible_off_top();
    test_is_visible_off_bottom();
    test_is_visible_partial_overlap();
    
    printf("\nAnimation State Tests:\n");
    test_get_state_default();
    test_set_state_no_anims();
    test_set_part_frame();
    test_set_part_frame_out_of_range();
    
    printf("\nMiscellaneous Tests:\n");
    test_get_screen_bounds();
    test_screen_coordinate_mode();
    test_screen_coordinate_update_ignores_camera();
    test_batch_dispatch_default_masked();
    test_batch_dispatch_opaque();
    test_part_batch_dispatch_opaque_ram();
    test_commit_updates_was_visible();
    
    printf("\n");
    printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");
    printf("\n");
    
    return (tests_passed == tests_run) ? 0 : 1;
}
