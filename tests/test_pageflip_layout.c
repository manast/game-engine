/* Host tests for dual-page vertical room VRAM planning. */

#include <stdio.h>
#include <string.h>
#include "retro/pageflip.h"

static int tests_passed;
static int tests_failed;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-44s", #name); \
    test_##name(); \
    if (!tests_failed) printf("PASS\n"); \
    tests_passed++; \
} while (0)
#define ASSERT_EQ(actual, expected) do { \
    if ((actual) != (expected)) { \
        printf("FAIL\n    expected %lu, got %lu at line %d\n", \
               (unsigned long)(expected), (unsigned long)(actual), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while (0)

static retro_pageflip_vertical_room_config_t room_config(
    uint16_t width_pixels)
{
    retro_pageflip_vertical_room_config_t config;

    memset(&config, 0, sizeof(config));
    config.room_width_pixels = width_pixels;
    config.viewport_width_pixels = 320;
    config.hud_width_pixels = 320;
    config.hud_height_rows = 32;
    config.tile_count = 9;
    config.scratch_slots = 17;
    config.tile_width_bytes = 4;
    config.tile_height_rows = 16;
    config.scratch_width_bytes = 5;
    config.scratch_height_rows = 16;
    return config;
}

TEST(eighteen_tile_room_reclaims_cache)
{
    retro_pageflip_vertical_room_config_t config = room_config(18 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_OK);
    ASSERT_EQ(layout.page_width, 80);
    ASSERT_EQ(layout.page_col[0], 96);
    ASSERT_EQ(layout.page_col[1], 176);
    ASSERT_EQ(layout.cache_columns, 96);
    ASSERT_EQ(layout.cache_start_row, 32);
    ASSERT_EQ(layout.cache_end_row, 80);
    ASSERT_EQ(layout.cache_bytes, 21504UL);
    ASSERT_EQ(layout.hud_hidden_bytes, 512UL);
    ASSERT_EQ(layout.tile_bytes, 576UL);
    ASSERT_EQ(layout.scratch_bytes, 2720UL);
    ASSERT_EQ(layout.required_bytes, 3296UL);
    ASSERT_EQ(layout.free_bytes, 18208UL);
}

TEST(twenty_one_tile_room_budget)
{
    retro_pageflip_vertical_room_config_t config = room_config(21 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_OK);
    ASSERT_EQ(layout.page_width, 84);
    ASSERT_EQ(layout.cache_columns, 88);
    ASSERT_EQ(layout.cache_bytes, 19712UL);
    ASSERT_EQ(layout.hud_hidden_bytes, 256UL);
    ASSERT_EQ(layout.free_bytes, 16416UL);
}

TEST(twenty_two_tiles_is_geometry_limit)
{
    retro_pageflip_vertical_room_config_t config = room_config(22 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_OK);
    ASSERT_EQ(layout.page_width, 88);
    ASSERT_EQ(layout.cache_columns, 80);
    ASSERT_EQ(layout.max_room_width_pixels, 352);
    ASSERT_EQ(layout.cache_bytes, 17920UL);
    ASSERT_EQ(layout.hud_hidden_bytes, 0UL);
    ASSERT_EQ(layout.free_bytes, 14624UL);
}

TEST(twenty_three_tiles_does_not_fit)
{
    retro_pageflip_vertical_room_config_t config = room_config(23 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_ROOM_TOO_WIDE);
    ASSERT_EQ(layout.max_room_width_pixels, 352);
}

TEST(tile_strip_width_is_validated)
{
    retro_pageflip_vertical_room_config_t config = room_config(22 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    config.tile_count = 21;
    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_ASSET_TOO_WIDE);
    ASSERT_EQ(layout.tile_bytes, 1344UL);
}

TEST(scratch_demand_is_validated)
{
    retro_pageflip_vertical_room_config_t config = room_config(22 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    config.scratch_slots = 110;
    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_OUT_OF_VRAM);
    ASSERT_EQ(layout.required_bytes, 18176UL);
    ASSERT_EQ(layout.free_bytes, 0UL);
}

TEST(cache_shelf_extent_is_reported)
{
    retro_pageflip_vertical_room_config_t config = room_config(22 * 16);
    retro_pageflip_vertical_room_layout_t layout;

    config.scratch_slots = 53;
    ASSERT_EQ(retro_pageflip_plan_vertical_room(&config, &layout),
              RETRO_PAGEFLIP_LAYOUT_OK);
    ASSERT_EQ(layout.cache_start_row, 32);
    ASSERT_EQ(layout.cache_end_row, 160);
}

int main(void)
{
    printf("Vertical page-flip room layout tests\n");
    RUN_TEST(eighteen_tile_room_reclaims_cache);
    RUN_TEST(twenty_one_tile_room_budget);
    RUN_TEST(twenty_two_tiles_is_geometry_limit);
    RUN_TEST(twenty_three_tiles_does_not_fit);
    RUN_TEST(tile_strip_width_is_validated);
    RUN_TEST(scratch_demand_is_validated);
    RUN_TEST(cache_shelf_extent_is_reported);
    printf("RESULT: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed ? 1 : 0;
}