/*
 * test_modex_tile_animation.c - Animated Mode X tile scheduler tests
 */

#include <stdio.h>
#include <string.h>
#include "retro/modex_tilemap.h"

static int tests_passed;
static int tests_failed;

#define ASSERT_EQ(actual, expected) do { \
    if ((actual) != (expected)) { \
        printf(" [FAIL]\n    Expected %u, got %u (line %d)\n", \
               (unsigned)(expected), (unsigned)(actual), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while (0)

#define ASSERT_TRUE(condition) do { \
    if (!(condition)) { \
        printf(" [FAIL]\n    Assertion failed: %s (line %d)\n", \
               #condition, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while (0)

#define RUN_TEST(name) do { \
    int failures_before = tests_failed; \
    printf("  %-55s", #name); \
    test_##name(); \
    if (tests_failed == failures_before) { \
        printf(" [PASS]\n"); \
        tests_passed++; \
    } \
} while (0)

static void init_tilemap(retro_modex_tilemap_t *tilemap)
{
    memset(tilemap, 0, sizeof(*tilemap));
    tilemap->tile_size = 16;
    tilemap->screen_stride = 256;
}

static void test_registration_initializes_slot(void)
{
    retro_modex_tilemap_t tilemap;
    int16_t slot;

    init_tilemap(&tilemap);
    slot = retro_modex_tilemap_add_tile_animation(
        &tilemap, 23, 0x4000, 16, 5, 19, -1);

    ASSERT_EQ(slot, 0);
    ASSERT_EQ(tilemap.tile_animation_count, 1);
    ASSERT_EQ(tilemap.tile_animation_lookup[23], 1);
    ASSERT_EQ(tilemap.tile_animations[0].strip_base, 0x4000);
    ASSERT_EQ(tilemap.tile_animations[0].frame_stride, 256);
    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 3);
    ASSERT_EQ(tilemap.tile_animations[0].ticks_per_frame, 5);
    ASSERT_EQ(tilemap.tile_animations[0].frame_step, -1);
    ASSERT_EQ(tilemap.animation_dirty_page[0], 1);
    ASSERT_EQ(tilemap.animation_dirty_page[1], 1);
    ASSERT_EQ(tilemap.animation_generation, 1);
}

static void test_registration_rejects_invalid_definitions(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    ASSERT_TRUE(retro_modex_tilemap_add_tile_animation(
        &tilemap, 1, 0x1000, 1, 1, 0, 1) < 0);
    ASSERT_TRUE(retro_modex_tilemap_add_tile_animation(
        &tilemap, 1, 0x1000, 17, 1, 0, 1) < 0);
    ASSERT_EQ(tilemap.tile_animation_count, 0);

    ASSERT_EQ(retro_modex_tilemap_add_tile_animation(
        &tilemap, 1, 0x1000, 16, 1, 0, 1), 0);
    ASSERT_TRUE(retro_modex_tilemap_add_tile_animation(
        &tilemap, 1, 0x2000, 16, 1, 0, 1) < 0);
    ASSERT_EQ(tilemap.tile_animation_count, 1);
}

static void test_ground_enemy_full_tile_frames(void)
{
    retro_modex_tilemap_t tilemap;
    uint16_t frame_stride = 16 * 256;

    init_tilemap(&tilemap);
    ASSERT_EQ(retro_modex_tilemap_add_tile_animation_strided(
        &tilemap, 40, 0x1000, 4, frame_stride, 2, 3, 1), 0);

    ASSERT_EQ(tilemap.tile_animations[0].frame_stride, frame_stride);
    ASSERT_EQ(retro_modex_tilemap_get_tile_animation_source(&tilemap, 40),
              0x4000);

    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(retro_modex_tilemap_get_tile_animation_source(&tilemap, 40),
              0x4000);
    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(retro_modex_tilemap_get_tile_animation_source(&tilemap, 40),
              0x1000);
}

static void test_side_by_side_full_tile_frames(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    ASSERT_EQ(retro_modex_tilemap_add_tile_animation_strided(
        &tilemap, 41, 0x2000, 4, 4, 1, 2, -1), 0);
    ASSERT_EQ(retro_modex_tilemap_get_tile_animation_source(&tilemap, 41),
              0x2008);

    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(retro_modex_tilemap_get_tile_animation_source(&tilemap, 41),
              0x2004);
    ASSERT_EQ(retro_modex_tilemap_get_tile_animation_source(&tilemap, 99),
              RETRO_MODEX_TILE_SOURCE_INVALID);
}

static void test_strided_registration_rejects_invalid_ranges(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    ASSERT_TRUE(retro_modex_tilemap_add_tile_animation_strided(
        &tilemap, 2, 0x1000, 4, 0, 1, 0, 1) < 0);
    ASSERT_TRUE(retro_modex_tilemap_add_tile_animation_strided(
        &tilemap, 2, 0xF000, 4, 16 * 256, 1, 0, 1) < 0);
    ASSERT_EQ(tilemap.tile_animation_count, 0);
}

static void test_registration_enforces_capacity(void)
{
    retro_modex_tilemap_t tilemap;
    uint8_t index;

    init_tilemap(&tilemap);
    for (index = 0; index < RETRO_MODEX_MAX_TILE_ANIMATIONS; index++) {
        ASSERT_EQ(retro_modex_tilemap_add_tile_animation(
            &tilemap, index, (uint16_t)(index * 4), 16, 1, 0, 1), index);
    }

    ASSERT_EQ(tilemap.animation_dirty_page[0], 0xFFFF);
    ASSERT_EQ(tilemap.animation_dirty_page[1], 0xFFFF);
    ASSERT_TRUE(retro_modex_tilemap_add_tile_animation(
        &tilemap, 200, 0x8000, 16, 1, 0, 1) < 0);
    ASSERT_EQ(tilemap.tile_animation_count, RETRO_MODEX_MAX_TILE_ANIMATIONS);
}

static void test_update_honors_cadence(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    retro_modex_tilemap_add_tile_animation(
        &tilemap, 7, 0x2000, 16, 3, 0, 1);
    tilemap.animation_dirty_page[0] = 0;
    tilemap.animation_dirty_page[1] = 0;

    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 0);
    ASSERT_EQ(tilemap.tile_animations[0].tick, 1);
    ASSERT_EQ(tilemap.animation_dirty_page[0], 0);

    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 0);
    ASSERT_EQ(tilemap.tile_animations[0].tick, 2);

    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 1);
    ASSERT_EQ(tilemap.tile_animations[0].tick, 0);
    ASSERT_EQ(tilemap.animation_dirty_page[0], 1);
    ASSERT_EQ(tilemap.animation_dirty_page[1], 1);
    ASSERT_EQ(tilemap.animation_generation, 2);
}

static void test_update_wraps_both_directions(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    retro_modex_tilemap_add_tile_animation(
        &tilemap, 3, 0x3000, 16, 1, 0, -1);
    retro_modex_tilemap_add_tile_animation(
        &tilemap, 4, 0x4000, 16, 1, 15, 1);
    tilemap.animation_dirty_page[0] = 0;
    tilemap.animation_dirty_page[1] = 0;

    retro_modex_tilemap_update_animations(&tilemap);

    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 15);
    ASSERT_EQ(tilemap.tile_animations[1].current_frame, 0);
    ASSERT_EQ(tilemap.animation_dirty_page[0], 3);
    ASSERT_EQ(tilemap.animation_dirty_page[1], 3);
}

static void test_update_marks_only_changed_slots(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    retro_modex_tilemap_add_tile_animation(
        &tilemap, 8, 0x5000, 16, 1, 0, 1);
    retro_modex_tilemap_add_tile_animation(
        &tilemap, 9, 0x6000, 16, 2, 0, 1);
    tilemap.animation_dirty_page[0] = 0;
    tilemap.animation_dirty_page[1] = 0;

    retro_modex_tilemap_update_animations(&tilemap);

    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 1);
    ASSERT_EQ(tilemap.tile_animations[1].current_frame, 0);
    ASSERT_EQ(tilemap.animation_dirty_page[0], 1);
    ASSERT_EQ(tilemap.animation_dirty_page[1], 1);
}

static void test_zero_timing_and_step_use_forward_defaults(void)
{
    retro_modex_tilemap_t tilemap;

    init_tilemap(&tilemap);
    retro_modex_tilemap_add_tile_animation(
        &tilemap, 12, 0x7000, 16, 0, 0, 0);
    tilemap.animation_dirty_page[0] = 0;
    tilemap.animation_dirty_page[1] = 0;

    ASSERT_EQ(tilemap.tile_animations[0].ticks_per_frame, 1);
    ASSERT_EQ(tilemap.tile_animations[0].frame_step, 1);
    retro_modex_tilemap_update_animations(&tilemap);
    ASSERT_EQ(tilemap.tile_animations[0].current_frame, 1);
}

int main(void)
{
    printf("Mode X Animated Tile Scheduler Tests\n");
    printf("====================================\n");

    RUN_TEST(registration_initializes_slot);
    RUN_TEST(registration_rejects_invalid_definitions);
    RUN_TEST(ground_enemy_full_tile_frames);
    RUN_TEST(side_by_side_full_tile_frames);
    RUN_TEST(strided_registration_rejects_invalid_ranges);
    RUN_TEST(registration_enforces_capacity);
    RUN_TEST(update_honors_cadence);
    RUN_TEST(update_wraps_both_directions);
    RUN_TEST(update_marks_only_changed_slots);
    RUN_TEST(zero_timing_and_step_use_forward_defaults);

    printf("\nTests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);
    return tests_failed ? 1 : 0;
}